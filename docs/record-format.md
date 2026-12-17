# The record format: game state in work RAM

A RECORD is a fixed-stride struct in work RAM holding one animated
thing's state - where it is, how fast, what mode, which animation
frame. The game keeps several kinds, each as its own array, and the
routines that tick them are the bulk of what this port has ported.

**It is the other half of `docs/level-format.md`.** That document
describes static data in ROM: heights, strips, spawn points, start
tiles, none of which changes. This one describes the mutable state
that moves through it. The link between the two is thin and specific -
a level's `+$14` start tiles are scaled into a record's `+$0C`/`+$10`
at setup, and `$262B2` picks a spawn point to write back there on a
respawn. Otherwise ROM is read-only input and the records are the
working set.

That is also why every context struct in this port is a list of
ADDRESSES rather than a pointer to a struct: these live at fixed
places in 8KB of work RAM that the genuine ROM reads and writes in the
same frame. A substituted routine has to write `$400996` and not
`$40098C` because Atari's code is reading the same bytes.

## TWO NAMES IN THE SOURCE ARE WRONG

Said first, because both are the porter's inventions and both read
like established facts:

- **there are no ghosts in this game.** `sis_1725a`, `sis_ghostall`,
  `struct sis_ghostmove` and some 470 references across src/ and
  tests/ carry a name that persisted from an early guess. What the
  array IS has not been established. This document calls it
  `$17230`'s records, which is the convention it already uses for
  `$401890`'s and `$19BAA`'s.
- **"foe" asserts hostility that nothing checks.** `$401302`'s four
  records demonstrably hold the Marble Munchers - a collision
  regression displaced exactly these - but whether all four entries
  are hostile is unestablished. `src/records.h` calls the layout an
  ACTOR record: a non-player animated thing the game ticks, which is
  all that is known. The player is definitely elsewhere, on its own
  stride.

Renaming the code is its own commit and has not happened, so the
source still says ghost and foe everywhere. **Where this document and
the source disagree, this document is the one that checked.**

## "record" and "slot" mean the same thing

`sis_foetick(uint32_t slot, ...)` and `sis_1725a(uint32_t rec, ...)`
operate on the same sort of thing. The parameter name is whatever the
porter reached for, not a type distinction. Where this document needs
to be specific it says which KIND.

## The shared prefix

The kinds are not independent layouts. Comparing routines that tick
different kinds - different strides, different arrays, different
code - the same six fields appear at the same offsets:

| off | width | what |
|---|---|---|
| `+$00` | long | velocity, x |
| `+$04` | long | velocity, y |
| `+$0C` | long | position, x |
| `+$10` | long | position, y |
| `+$18` | byte | STATUS. Zero is dead |
| `+$1A` | byte | MODE, which drives dispatch |
| `+$1C` | long | animation script pointer |
| `+$24` | byte | frame counter |
| `+$25` | byte | the counter's limit |

Confirmed in three kinds that share no code:

- **foes**, `sis_foetick`: returns on `+$18` of 0, bumps `+$24`,
  compares it against `+$25`, dispatches on `+$1A`, folds `+$00`
  into `+$0C` and `+$04` into `+$10`
- **`$17230`'s records**, `sis_1725a`: the same five, with its own
  stride and its own walker
- **player slots**, `sis_setup`: writes `+$0C`, `+$10`, `+$14` and
  `+$18`

`+$18` is the one to know. **Every tick routine tests it first and
returns on zero**, which is why a table of dead records costs nothing
and why an A/B row over such a table witnesses nothing - the whole of
`$14966`'s near-vacuous row came down to this byte.

## The kinds

| kind | base | stride | count | walked by |
|---|---|---|---|---|
| player slots | `$400018` | `$E2` | 2, count at `$400396` | many |
| marbles | `$4009A4` | `$7C` | 2 | `$158CC` |
| actors (hold the Munchers) | `$401302` | `$60` | 4 | `$1493C` |
| `$401890`'s records | `$401890` | `$28` | 9 | `$18FFA` and others |
| `$17230`'s records | UNKNOWN | `$42` | 7 | `$17230` |
| `$19BAA`'s records | `$4019F8` | `$38` | 10 | `$19BAA` |
| wave records | `$401650` | `$10` | 36, in 3 groups of 12 | `$1844A` |
| spawn records | `$4001DC` | `$0E` | UNKNOWN | `$18E6C` |
| HUD records | `$40098C` | `$0C` | 2 | the type `$2A` path |

The strides come from the port's own headers, each of which cites the
instruction that establishes it - `src/slots.h` and `src/dchain.h`
carry them. `$17230`'s base has no board instance: `struct sis_17346`
is declared and nothing in `board.c` or `board_rsp.c` wires one, so
the array's address is not established here.

**The stride is the sanity check.** A walk whose step does not match
its array's stride is a bug, the same way a seventh entry means a
table is not per-level. `$1493C` holds `$60` as an immediate and adds
it four times; `$158CC` holds `$7C`; the wave driver `$10`. When a
port and a ROM disagree about a count or a step, this table is where
to look first.

## Where the kinds diverge

Past the prefix, each kind adds its own. The clearest example is the
animation sequence pointer, which exists in both `$401302`'s records
and `$17230`'s at DIFFERENT offsets:

| kind | sequence cursor | rewind target |
|---|---|---|
| foes | `+$58` | `+$5C` |
| `$17230`'s | `+$3A` | `+$3E` |

Both walk a list of longs and rewind on `$FFFFFFFF`; only the offsets
move. Fields known to be foe-specific:

| off | what |
|---|---|
| `+$26` | the signed step the sequence advances by, scaled by 4 |
| `+$27` | the chase gate - the chase runs only on 6 through `$25` |
| `+$56` | the target index, into `$1EFF6`'s four pointers |
| `+$57` | a request byte: `$64`, `$65` and `$66` reseed rather than count |

And on player slots, `+$14` holds the ground the record is standing
on, packed with a hop height in its high word.

## `+$3E` IS A POINTER IN ONE KIND

The one trap worth its own heading, because it has cost real bugs
twice. On one of `$17230`'s records `+$3E` is the rewind target - a
POINTER - and `$13344` tests the long it points AT against -1, not
the pointer itself. A port that compared the pointer never took the
early exit. `test_slots` had the same misreading and passed either
way, because its fixture staged a bare value there.

The general shape: an offset that holds an ordinary long in one kind
can hold a pointer in another, and nothing about the byte at that
address says which. Ghidra's notation separates them -
`_DAT_0040065a + idx` is the VALUE at that address used as a base,
`&DAT_0040076e + idx` is the table AT it - and it is easy to skim
past. Check the spelling whenever a record field is an address.

## Method, and what is not here

Same discipline as the level format: a field is derived from the
instruction that reads it, and the strides from the instruction that
establishes them. What a record MEANS is often only legible from the
routine that ticks it, so the citations point at routines rather than
at single reads where that is the honest answer.

Not established:

- `$17230`'s array base, and what its seven records are
- whether `$E2` player slots are a superset of `$7C` marbles, or two
  layouts that happen to share a prefix
- why the strides are the sizes they are - whether each is the exact
  extent of its fields or carries slack
- the spawn record count at `$4001DC`
- every field past the prefix in the kinds other than foes
- what `$401890`'s nine records are for; `src/board.c` spells the base
  `B_FOERECS` while `src/dchain.h` calls them seed records, which is
  two names for one array and exactly the disagreement
  `tools/memmap.py`'s header describes
