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

- **there were no ghosts in this game, and the name is gone now.**
  Some 470 references across src/ and tests/ carried a name that
  persisted from an early guess. They are TYPE `$0E`, **the MOVING
  ACID POOLS** - seen on levels 3 and 6, identified from play and
  corroborated by their extent constants, which describe something
  flat and sunken rather than a creature. `sis_ghostall` and the
  rest are `sis_acidall` and the rest; see the type table below.
- **"foe" was a guess that happened to land.** It is kept out of the
  names anyway, and the distinction is worth keeping straight. The
  ROM calls `$401302`'s four records TYPE 4, and every live one
  measured in attract IS hostile - two Marble Munchers and the enemy
  marble - so hostility is now established for this type rather than
  assumed. But the TYPE SYSTEM is not about enemies: the player slots
  and the marbles are types in it too, and type 4 shares its layout
  with type `$0E`, the acid pools, which are a hazard rather than a
  creature. `src/records.h` therefore calls the layout an ACTOR
  record, naming what the array provably is - non-player things the
  game ticks - rather than what three of its four entries happened
  to be in one demo.

**BOTH ARE SETTLED NOW, and differently.** The ghost rename
happened: no reference remains. The foe rename did NOT, on purpose -
every live type 4 record measured in attract turned out to be
hostile, so that name is accurate for the array it names, and
renaming 1100 references to a more abstract word would have cost
tooling that keys on the symbols for nothing. What WAS wrong there
was two arrays sharing the word, and that is fixed: `$401890` is
`B_T789RECS`, not a second `B_FOERECS`.

The same defect was hiding in the ghost family. Four differentials
declared `const GHOSTS = 0x401890` - which is types 7, 8 and 9, not
the acid pools at `$401482`. They say `T789RECS` now.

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

Confirmed in three kinds whose TICK routines share no code - they do
meet later, in `sis_extents`:

- **type 4**, `sis_foetick`: returns on `+$18` of 0, bumps `+$24`,
  compares it against `+$25`, dispatches on `+$1A`, folds `+$00`
  into `+$0C` and `+$04` into `+$10`
- **type `$0E`**, `sis_1725a`: the same five, with its own stride
  and its own walker
- **type 1**, the player slots, `sis_setup`: writes `+$0C`, `+$10`,
  `+$14` and `+$18`

`+$18` is the one to know. **Every tick routine tests it first and
returns on zero**, which is why a table of dead records costs nothing
and why an A/B row over such a table witnesses nothing - the whole of
`$14966`'s near-vacuous row came down to this byte.

## THE ROM CLASSIFIES BY TYPE NUMBER

This is the organizing fact, and it was reached late. A record carries
a TYPE, and `$1B12A` (`sis_extents`) dispatches on it to find that
record's bounding box. Every type's record pointers live in a table in
ROM, and **the tables are adjacent in ROM while the record arrays they
point at are adjacent in work RAM**, so each one's end is the next
one's start - two chains that corroborate each other, which is how
`tools/memmap.py` measured them.

| type | pointer table | record base | stride | count |
|---|---|---|---|---|
| 1 | `$1EFF6` | `$400018` | `$E2` | 2 |
| 2 | `$1EFFE` | `$4009A4` | `$7C` | 2, FIXED |
| 4 | `$1F006` | `$401302` | `$60` | 4 |
| `$0E` | `$1F07A` | `$401482` | `$42` | 7 |
| 7, 8, 9 | `$1F096` | `$401890` | `$28` | 9 |
| `$0F` | `$1F0BA` | `$4019F8` | `$38` | 10 |

### They hold DATA pointers, and `(type, index)` is a handle

Said explicitly because "a table of pointers per type" invites the
reading that these are function pointers. **They are not, and none of
these addresses is code.** Read straight out of the ROM, `$1EFF6`
begins

```
00400018 004000FA  004009A4 00400A20  00401302 00401362 ...
```

which is work RAM, and every stride matches the table above: `$E2`
between type 1's two, `$7C` between type 2's, `$60` between type 4's
four. `$1F07A` likewise reads seven addresses exactly `$42` apart.

Nor is the type dispatch a jump table. `$1B12A` opens with a chain of
byte compares, and each arm loads its own table as an immediate:

```c
/* $1B12A's front end, which is the whole of the mechanism */
uint32_t sis_resolve(const struct sis_extent_head *h)
{
    uint32_t tab;

    if (h->type == 0)         return 0;        /* the empty box */
    else if (h->type == 1)    tab = 0x1EFF6u;  /* player slots */
    else if (h->type == 2)    tab = 0x1EFFEu;  /* marbles */
    else if (h->type == 4)    tab = 0x1F006u;
    else if (h->type == 0x0E) tab = 0x1F07Au;
    /* ... and so on, one compare per type */

    return rd_be32(SIS_AT(tab + (uint32_t)h->index * 4u));
}
```

So resolution is two levels and both land on data: the TYPE picks a
table through the compare chain, the INDEX picks a record within it,
and the result is used as a record base - at `+$3A` or `+$58` for the
sequence cursor, depending on which type it was.

**`(type, index)` is therefore an OBJECT HANDLE**, and these tables are
what turn one into an address. That is what `struct sis_extent_head`
is - the two-byte pair `sis_spawnrec` builds on the stack and hands to
`sis_boxover` - and why a two-byte struct is the argument to a routine
about boxes.

Dispatch on MODE, the `+$1A` byte, is a different mechanism; `$1605C`
is the one that does it.

### What to take from the table

- **a type is not one-to-one with an array.** Types 7, 8 and 9 share
  one set of nine record pointers.
- **types 1 and 2 are the player slots and the marbles.** Whatever the
  system is for, it is not enemies.
- **type 2's count of 2 is HARDCODED, and type 1's is not.** Every
  walker over the player slots takes the count at `$400396`, while
  `sis_158cc` is a literal `for (i = 0; i < 2; i++)` whose context
  struct has no count field at all. So the two marbles exist whatever
  the player count is, and are NOT one per player. What type 2's two
  records are is still open - the game's ENEMY marble is not among
  them, being a type 4 in mode 1, as measured below.
- **`+$19` is the index WITHIN a type**, not a global object id, and
  the ROM says so rather than the observation: `$10392` assigns it.
  That is what makes `foe_target` correct - it stores a PLAYER's
  `+$19`, which is 0 or 1, and indexes type 1's two-pointer table.

`sis_extents` has further cases past this table - `$29` and `$2A`
among them - so the types above are the ones with pointer tables, not
the whole set.

### TYPE 4 IS BOTH THE MUNCHERS AND THE ENEMY MARBLE

Measured on the genuine ROM rather than reasoned out, which is why it
is stated flatly. Attract's LEVEL 2 demo puts both enemies on screen -
the banner says DANGER: MARBLE MUNCHER - and at frame 2700 three of
type 4's four records are live, `+$18` of 1 on records 1, 2 and 3,
while **every type `$0E` record is dead**.

So one array holds both, and `+$1A` is what separates them. Sampling
the same three records 30 frames apart:

| record | `+$1A` | velocity | what the position did |
|---|---|---|---|
| 1 | `0` | `$00080000` | exactly one cell, `$80000`, discrete |
| 2 | `0` | `$00080000` | exactly one cell, discrete |
| 3 | `1` | `$00007897` | `$24CEB`, smooth and sub-cell |

**Mode 0 is a Marble Muncher and mode 1 is the enemy marble**, which
is what the two motions look like: a marble rolls continuously, a
Muncher hops cell to cell. **THE NAMING HERE IS NOW IN DOUBT** - see
"This casts doubt on mode 1 is the enemy marble" at the end of this
document. The motions below are measured and stand; what mode 1 IS
does not, because type 4's spawner clears `+$1A` on every spawn and
the enemy marble appears to be type 2. The mechanism is already in `sis_foetick`.
Mode 0 folds velocity into position only on the sequence terminator,
so movement comes in whole-cell jumps at animation boundaries, while
modes 1, 5 and 6 run `foe_ground`, the chase, every tick. Record 3's
chase counter `+$27` ran `$08` to `$17` across those 30 frames;
records 1 and 2 held it at 0.

Note `+$1B` does NOT separate them - records 2 and 3 both carry 3 -
which is one reason that field is called `spawn_attr` rather than
anything suggesting a kind.

### `$10392` ENUMERATES THE ARRAYS, AND ASSIGNS `+$19`

The single best citation for this whole section, found late. `$10392`
is the reset that clears every object array, and each of its six
loops writes `+$18 = 0` and `+$19 = the loop counter`:

```c
/* $10392, one loop per array */
static void sis_armreset(void)
{
    clear(0x4019F8u, 0x38u, 10);  /* type $0F        */
    clear(0x401890u, 0x28u,  9);  /* types 7, 8, 9   */
    clear(0x401482u, 0x42u,  7);  /* type $0E        */
    clear(0x401302u, 0x60u,  4);  /* type 4          */
    clear(0x4009A4u, 0x7Cu,  2);  /* type 2          */
    clear(0x400A9Cu, 0x56u, 25);  /* see below       */
}
```

Three things fall out:

- **`+$19` is assigned, not inferred.** Every loop stores its counter
  there, so the field IS the index within its own array. The reading
  taken off the live machine and the ROM agree.
- **there is a SIXTH array**, `$400A9C` on a `$56` stride with 25
  records, and `$400A9C + 25 * $56` is exactly `$401302` - so the
  arrays are contiguous in work RAM, which is the chain
  `tools/memmap.py` measured from the other end.
- **that array is cleared differently**, zeroing `+$0C`, `+$10` and
  `+$1F` as well as the usual pair, so it carries state the others
  do not.

### TYPE 2 HAS NEVER BEEN SEEN ALIVE

Recorded so the next person does not re-run it. Both `$4009A4`
records are cleared by `$10392` at game start (measured: written to 0
at `$010412`), and watchpoints on both `+$18` bytes did not fire once
across:

- attract, through both its demo levels
- a complete one-player game on level 1, including the marble's
  death on the timer and the game over

`src/board_rsp.c` had already measured the same thing from the other
direction - "+$18 reads 0 after 2606 frames", with the deep fields
"transcribed and UNEXERCISED" and the `$121B8` shell declined.

The one hint about what they would be: `$158F6` treats a `+$18` of 2
as a RESPAWN path, taking `rsp`, `sst` and `sight`, where any other
live value takes the mover and the shell. So the state exists and is
reachable in principle.

**What this does NOT establish is that they are unused.** Type `$0E`
read dead everywhere until it was driven to level 6, and the acid
pools turned out to be on level 3 as well - objects spawn PART WAY
through a level, not only at setup. Levels 2 through 6 in real play
remain unchecked for type 2, and the level poke cannot settle it,
because a poked level gets attract's canned inputs and never
descends. That needs a recorded game with memory access, which is
the gap below.

### A TOOLING GAP WORTH CLOSING

`disasm replay --movie` renders any frame of a real played game but
emits only a PNG; `disasm trace --watch` reads memory and takes no
movie. So no current path watches a record array through an actual
playthrough. Either a `--watch` on `replay`, or loading a `.phmi`
into the phosphor MCP server the way a JSON history loads, would
answer the type 2 question in one run.

### Type `$0E` IS A LEVEL 6 OBJECT

It is dead throughout attract, which is why it stayed unidentified so
long. Driven to **level 6**, two of its seven records come alive -
records 5 and 6, `+$18` of 1, carrying ids 5 and 6. The pools are on
**level 3** as well, plainly visible as flat green patches lying
across the paths in a recorded game. Both are in MODE 0 with whole-cell velocities (`$FFF80000` and
`$00080000`), so they move in discrete cell steps exactly as a Muncher
does, not as the enemy marble does.

Teleporting record 5 next to the player confirms it draws: a GREEN
object appears beside the marble. It is not a recolored Muncher
though - the animation sequences differ:

| | sequence cursor | rewind target |
|---|---|---|
| type 4, a Muncher | `$20C90` | `$20C90` |
| type `$0E`, record 5 | `$20F00` | `$20EE4` |

Same region of the animation table, different sequences.

**TYPE `$0E` IS THE MOVING ACID POOL**, identified from play and
corroborated by every structural fact independently:

| what the code says | what an acid pool is |
|---|---|
| zero height, sits 8 BELOW the surface | a POOL, not a creature standing on one |
| renders green | green |
| mode 0, whole-cell velocity | slides cell to cell |
| seven records, live on levels 3 and 6 | where the pools are |

The geometry is the part worth keeping. Type 4 stands `$10` tall ON
the surface; type `$0E` has no vertical extent and sits below it.
Those two constants said "flat and sunken" before anything had been
seen on screen, which is why the identification is recorded here
rather than held open: the extent table and the screen agree.

The one honest caveat: no ROM text names it, so this is an
identification from observation, not a string in the dump.

### How to drive any level, which is how the above was measured

Worth writing down, because it turns "needs a played game" into a
three-step recipe and attract reaches only levels 1 and 2.

`$400394` IS THE ZERO-BASED LEVEL INDEX. Measured: it holds 0 during
attract's level 1 demo and 1 during level 2. Note the port spells this
cell four different ways - `SIS_TILT_STATE_ADDR` in `build/memmap.h`,
`B_TOGGLE` in `board.c`, `flag394` and `.lvl` in `board_rsp.c` - and
only the last is right.

The transition writes it and reads it back immediately, so:

1. watch `$400394` for a write and run until it hits. It fires at
   `$01151C`, with `$011524` the `MOVE.W $00400394.L,D1` that reads
   it straight back
2. poke the level you want at that stop
3. run on - setup builds that level

Attract then demos it, with no coin and no play.

**ITS LIMIT, which cost a wrong conclusion.** Attract's demo inputs
are canned for levels 1 and 2. Poke a different level and the
geometry changes but the inputs do not, so the marble barely moves
and never descends to where most objects spawn. A type `$0E` sweep
on a poked level 3 therefore read all-dead, and "live only on level
6" went into this document - wrong, and corrected above.

So the poke answers "does this level's setup build any of these",
and nothing about what appears later in a level. **For that, replay
a recorded movie**: `disasm replay --movie <file> --frames N -o
out.png` against the real ROM set renders any frame of an actual
played game. It emits a PNG rather than memory, so it settles what
is ON SCREEN; combine it with the poke when a record dump is what is
wanted.

### Types 4 and `$0E` are one branch

`sis_extents` handles them in a SHARED case that differs in exactly
three constants, which is the strongest evidence that they are two
flavors of one thing:

| | type 4 | type `$0E` |
|---|---|---|
| sequence cursor it reads | `+$58` | `+$3A` |
| z base | `0` | `-8` |
| z size | `$10` | `0` |

The sequence offsets are the same divergence this document records
below, arrived at independently. **The geometry says type 4 stands 16
tall at the surface and type `$0E` is FLAT and sits 8 below it** -
which is a physical description of each, and is as close as this port
has come to saying what they are.

## The kinds

| kind | base | stride | count | walked by |
|---|---|---|---|---|
| player slots | `$400018` | `$E2` | 2, count at `$400396` | many |
| marbles | `$4009A4` | `$7C` | 2 | `$158CC` |
| type 4, holds the Munchers | `$401302` | `$60` | 4 | `$1493C` |
| `$401890`'s records | `$401890` | `$28` | 9 | `$18FFA` and others |
| type `$0E` | `$401482` | `$42` | 7 | `$17230` |
| `$19BAA`'s records | `$4019F8` | `$38` | 10 | `$19BAA` |
| wave records | `$401650` | `$10` | 36, in 3 groups of 12 | `$1844A` |
| object-list slots | `$4001DC` | `$0E` | 31 | `$18E6C` |
| HUD records | `$40098C` | `$0C` | 2 | the type `$2A` path |

The strides come from the port's own headers, each of which cites the
instruction that establishes it - `src/slots.h` and `src/dchain.h`
carry them, and the type table above corroborates every one of them
from the ROM side.

**The stride is the sanity check.** A walk whose step does not match
its array's stride is a bug, the same way a seventh entry means a
table is not per-level. `$1493C` holds `$60` as an immediate and adds
it four times; `$158CC` holds `$7C`; the wave driver `$10`. When a
port and a ROM disagree about a count or a step, this table is where
to look first.

## Where the kinds diverge

Past the prefix, each kind adds its own. The clearest example is the
animation sequence pointer, which exists in both type 4 and type
`$0E` at DIFFERENT offsets:

| kind | sequence cursor | rewind target |
|---|---|---|
| foes | `+$58` | `+$5C` |
| type `$0E` | `+$3A` | `+$3E` |

Both walk a list of longs and rewind on `$FFFFFFFF`; only the offsets
move. Fields known to be foe-specific:

| off | what |
|---|---|
| `+$26` | the signed step the sequence advances by, scaled by 4 |
| `+$27` | the chase gate - the chase runs only on 6 through `$25` |
| `+$56` | the target index, into type 1's table - see below |
| `+$57` | a request byte: `$64`, `$65` and `$66` reseed rather than count |

And on player slots, `+$14` holds the ground the record is standing
on, packed with a hop height in its high word.

### WHICH KIND A ROUTINE WORKS ON IS SETTLED BY THE WALKER

Measured 2026-12-18, from the entry xrefs, after typing `$1815A`
wrong. **The fields a routine reaches tell you how wide the record is,
not which one it is.** `$1815A` writes `+$6E`, which only the marble
record had a name for, so it was typed as a marble's — and both its
callers turn out to walk the player array. The player record carries
that cell too; nobody had looked.

There are two walkers and everything hangs off one of them:

| walker | base | stride | count | body |
|---|---|---|---|---|
| `$251DE` | `$400018` | `$E2` | `sis_nslots` | `$253EC` |
| `$158CC` | `$4009A4` | `$7C` | 2, a literal | `$158F6` |

So `$17F66`, `$253BC`, `$1815A` and `$26196` are reached through
`$253EC` and see PLAYER records, while `$1605C`, `$160AE` and `$15C46`
come through `$158F6` and see marble records. Chase the xrefs up to one
of those two before choosing a type.

**Two routines are reached from both**, and they are not the same
case as each other:

- `$261BC` reaches the player-only cells at `+$BC` and `+$C4` ONLY
  inside the arm its `primary` flag opens, and that flag is the ROM's
  own identity test at `$261D4` against the two player bases. The test
  is what makes the player view sound, so the port takes the prefix and
  recovers the player record inside that arm.
- `$253BC` reaches `+$1D`, `+$2A`, `+$32`, `+$34` and `+$36`
  unconditionally on both, with no test to hang that on. It is the one
  routine the current types cannot express, which is the argument for a
  shared body wider than the prefix: comparing the two declarations
  field by field, they never CONFLICT below `+$74` — they only name
  different subsets, and several pairs are plainly one cell under two
  names. They part company at `+$74`, where the player's windrose
  starts and the marble's `+$7A` cannot fit.

### `+$56` TARGETS A PLAYER

An earlier draft of this document called `$1EFF6` "four pointers",
which was wrong twice over and is worth correcting in place because
the right answer is the interesting one. `$1EFF6` is TYPE 1's table
and holds TWO pointers, the two player slots, so:

```c
/* $14A1C, and foe_target() in src/slots.c */
static uint32_t foe_target(const uint8_t *mem, uint32_t slot,
                           const struct sis_foestep *t)
{
    uint32_t i = (uint32_t)(int32_t)(int16_t)setup_u16(mem,
                                                      slot + 0x56u);

    return setup_u32(mem, t->eff6 + (i << 2));
}
```

**an actor's target is a PLAYER**, which is what makes `+$56` worth
having a name for. It also explains `$1D242`, which scans the player
table to decide which one a given record chases.

### `+$56` HOLDS AN ID, NOT A POSITION

A refinement that matters, because it is what makes the resolution
safe. `$15794` does not store the slot's position in the table; it
stores the chosen record's `+$19` ID BYTE, sign extended:

```c
/* $15794: `pick` is the chosen target, `rec` the actor */
setup_put16(mem, rec + 0x56u,
            (uint16_t)(int16_t)(int8_t)mem[pick + 0x19u]);
```

`+$19` is an identity: the same byte `way_taken()` compares to decide
whether a candidate is already spoken for, and the same one
`$17346`'s header calls "the id byte, staged input". So `+$56` names
WHICH OBJECT, and `$1EFF6` is what turns an id back into an address.

**The candidates are players only.** `$15794` walks
`t->slots + i * $E2` for the player count, so only a type 1 record can
ever be picked, and the id stored is a player's. That is why indexing
type 1's two-pointer table is correct and why nothing here reaches
type 2.

The index is nonetheless a SIGNED word and unchecked, and type 2's
table is immediately adjacent, so an id of 2 or 3 WOULD resolve to a
marble. Nothing establishes that any object carries such an id - this
is a note about the shape of the lookup, not a claim about the game.

## `+$3E` IS A POINTER IN ONE KIND

The one trap worth its own heading, because it has cost real bugs
twice. On a type `$0E` record `+$3E` is the rewind target - a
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

- whether type 1's `$E2` slots are a superset of type 2's `$7C`, or
  two layouts that happen to share a prefix
- WHAT each type is in the game. The numbers are the ROM's and the
  geometry is measured. Type 4 is the Marble Munchers and type 2 is
  the steel marbles, both settled 2026-12-17 by matching per-level
  spawn-list entry counts against a played game; the rest are open
- WHAT CREATES `$0F`. Four arrays have a per-level spawner of one
  recognisable shape and this one does not, so it is made some other
  way entirely
- why the strides are the sizes they are - whether each is the exact
  extent of its fields or carries slack
- every field past the prefix in the kinds other than foes
- what `$401890`'s nine records are for; `src/board.c` spells the base
  `B_FOERECS` while `src/dchain.h` calls them seed records, which is
  two names for one array and exactly the disagreement
  `tools/memmap.py`'s header describes


## Type 2 is alive, and level 1 is why it never looked it

Measured 2026-12-17 by replaying `/tmp/marble_madness_high_score`, a
complete 13435-frame game reaching level 6, with
`disasm trace --movie --watch` on both `+$18` bytes. Eight writes in
the whole game:

| record | `+$18` at | born | died | level |
|---|---|---|---|---|
| 0 | `$4009BC` | 2100 | 2627 | 2 |
| 1 | `$400A38` | 1491 | 2115 | 2 |
| 1 | `$400A38` | 6832 | 8028 | 4 |

Set to **1** at `$15B08` and cleared at `$15BE4`. Never 2, so the
respawn path `$158F6` takes on a `+$18` of 2 is not what drives
these. The level index at `$400394` puts frames 1360..4148 in level
2 and 6158..9014 in level 4.

**THE REASON THEY WERE NEVER SEEN is that level 1 spawns none.** The
per-level spawn lists live in a table of longs at `$22706` indexed by
`$400394 * 4`, and level 1's list is empty - its first byte is the
`$FF` terminator. Levels 3 and 5 are empty too. So attract and every
level-1 game could only ever read 0, and did.

| level index | list | entries |
|---|---|---|
| 0 (level 1) | `$2271E` | none |
| 1 (level 2) | `$22726` | 2 |
| 2 (level 3) | `$2273E` | none |
| 3 (level 4) | `$22746` | 1 |
| 4 (level 5) | `$22756` | none |
| 5 (level 6) | `$2275E` | 1 |

Two entries in level 2 and one in level 4 is exactly the pattern the
watch saw, and the count of 2 is the most that can be live at once.

### How one is spawned

`$15A12` takes a coordinate pair, picks the level's list, and walks
it. `$1599A` hands back a free record or -1. Each entry is eight
bytes, seven used:

```c
struct sis_spawn_entry {
    uint8_t  lo;    /* +$0  trigger span, low  */
    uint8_t  hi;    /* +$1  trigger span, high */
    uint32_t def;   /* +$2  the node graph     */
    uint8_t  attr;  /* +$6  -> +$1B spawn_attr */
    uint8_t  pad;   /* +$7  always 0           */
};
```

**`src/records.h` IS THE AUTHORITY, NOT THIS BLOCK.** It carries the
same type with `SIS_CT_ASSERT`s on every offset and the size, so a
layout error fails the build rather than the reading. It spells `def`
as `uint8_t def[4]` and not a `uint32_t`, because this is ROM data
read big-endian and the host builds without `SIS_NATIVE_MEMBUS` - a
plain integer member would come back byte-swapped there. The block
above is the logical shape; the header is the one that compiles.

The entry's `lo`/`hi` become `+$76`/`+$78`, and `$15B72` is the
reverse query: it walks the live records asking whether a tile falls
inside that span. `def` is stored at BOTH `+$6E` and `+$72`, which
reads as a fixed base and a moving cursor. `attr` lands in `+$1B`,
the `spawn_attr` field `records.h` already names.

`$15B08` then sets `+$18` to 1, `+$1A` to `$20`, clears `+$36`,
`+$56`, `+$58` and `+$67`, zeroes **five slots of stride 6** at
`+$38`, and calls `$18E6C` with `(2, +$19)` - the type and index.

### The def is a navigation graph

`def[0]` and `def[1]` are the spawn tile. `$15AAC` turns each into a
position with `coord << $13` plus `$40000`, so positions are tile
coordinates in fixed point and the `$40000` centres them in the cell.

The block is a list of 6-byte nodes terminated by `$FF`:

```c
struct sis_spawn_node {
    uint8_t x;       /* +$0  node 0's is the spawn tile */
    uint8_t y;       /* +$1 */
    uint8_t exit[4]; /* +$2  indices back into this list */
};
```

`$2283A` has 3 nodes whose indices are all 0..2; `$2280A` has 7 with
indices 0..6. Four exits per node is a pursuit network, and the
stride of 6 is the same 6 the record's five `+$38` slots are cleared
at - `records.h` spells that tie as `SIS_NODE_STRIDE` in both
spawners rather than a bare 6.

### The records the spawners build

Both record layouts are in `src/records.h`, each composing the shared
`struct sis_rec_head`, and each is asserted field by field:

| type | struct | stride | the spawner's own fields |
|---|---|---|---|
| 2 | `sis_marble_rec` | `$7C` | `def_base` +$6E, `def_cur` +$72, `span_lo` +$76, `span_hi` +$78, `trail` +$38 |
| 4 | `sis_actor_rec` | `$60` | `way_head` +$4A, `way_cur` +$4E, `span_lo` +$52, `span_hi` +$54, `trail` +$2C |
| `$0E` | `sis_acid_rec` | `$42` | `def_cur` +$2C, `def_base` +$30, `span_lo` +$34, `span_hi` +$36, NO trail |

The acid record differs from the other two in two ways that matter.
It has no trail array, and its def points at a FOUR-byte
`struct sis_acid_node` - x, y, an index scaled by 4, and padding -
not the six-byte `sis_spawn_node` types 2 and 4 walk. And `$17346`
writes the position as `<< 19` with NO `+ $40000`, so an acid pool
sits on its cell's corner where a marble or a Muncher is centred.

The names differ because type 4's predate this work - `way_head` and
`way_cur` were already named for a waypoint walk before `$14C46` was
read, which is independent agreement rather than a tidy-up.

| level | entry | trigger span | def | spawn tile |
|---|---|---|---|---|
| 2 | first | `$00`..`$1F` | `$2276E` | (`$28`,`$23`) |
| 2 | second | `$0F`..`$28` | `$227C2` | (`$39`,`$45`) |
| 4 | only | `$0C`..`$23` | `$2280A` | (`$43`,`$35`) |
| 6 | only | `$10`..`$30` | `$2283A` | (`$4F`,`$53`) |

`$15A9A` special-cases `$2276E` alone, subtracting `$10` from `+$78`
after the fact - level 2's first entry, and the one born at 1491.

### Type 2 is the steel marbles and type 4 is the Munchers

Type 4 has a spawner of its own at `$14C46`, and it is the SAME CODE
with different constants: the same `$400394 * 4` index, the same
8-byte entries, the same `def[0]`/`def[1] << $13` plus `$40000` into
`+$C`/`+$10`, the same five slots of stride 6. Its table is at
`$2257A`, its span bytes land at `+$52`/`+$54` rather than
`+$76`/`+$78`, and `$14D1E` clears `+$1A` where type 2 sets `$20`.

Its per-level entry counts match what the movie shows, exactly:

| level index | type 4 entries | type 4 records live |
|---|---|---|
| 0 (level 1) | none | none |
| 1 (level 2) | 3 | 3, frames 1958..2506 |
| 2 (level 3) | 2 | 2, frames 4607..5379 |
| 3 (level 4) | none | none |
| 4 (level 5) | none | none |
| 5 (level 6) | 4 | not reached |

Three in level 2 and two in level 3 is the Marble Munchers, which
play-testing already tied to type 4. And type 2's own counts - two in
level 2, one in level 4 - match Patrick's report of the movie: a
steelie at 1491..2115 and another steel marble at 6832..8028, which
is record 1 in both. So **type 2 holds the steel marbles and type 4
holds the Munchers**, and level 3 is the proof they are independent:
two Munchers there, no type 2 record at all.

### This casts doubt on "mode 1 is the enemy marble" above

`$14D1E` clears `+$1A` on EVERY type 4 spawn. No type 4 record is
ever born in mode 1, so the mode-1 record measured in attract at
frame 2700 had its mode changed at runtime, and the smooth sub-cell
motion that reading rests on belongs to a Muncher in some other
state - not to the enemy marble, which is type 2.

What would settle it is finding the writer of `+$1A` for a type 4
record, which is project-sisyphus-i19p. Until then treat the mode
table above as measured motion correctly described and WRONGLY
NAMED.

### Where the spawn points are, since it comes up

Not in the level data. The level directory at `$2BE00` holds six
longs - `$2BEE2`, `$2C54C`, `$2CD9E`, `$2D648`, `$2DE1E`, `$2E790` -
so every level blob begins at `$2BEE2` or later, while all four
spawn tables - `$1DEC0`, `$2257A`, `$22706` and `$23D4A`, listed in
the next section - sit below all of them and are reached by a
hardcoded immediate rather than through the directory. So do
`$24A94` and `$24AAE`, which belong to the guard leaf rather than to
a spawner. All of them are per-level data, indexed by the level
number, but none is part of the level geometry.


## Every per-level spawner, and where each object starts

Found 2026-12-17 by searching the ROM for the shape both known
spawners share - `MOVE.W $400394,D0`, `ASL.W #2`, `MOVEA.L #imm,A0` -
which is five sites, not two - though one of the five turns out
not to be a spawner at all:

| entry | table | array | what | list entry |
|---|---|---|---|---|
| `$12DFA` | `$1DEC0` | `$400A9C` | the 25 drive records | 6 bytes |
| `$14C46` | `$2257A` | `$401302` | type 4, Munchers | 8 bytes |
| `$15A12` | `$22706` | `$4009A4` | type 2, steel marbles | 8 bytes |
| `$17346` | `$23D4A` | `$401482` | type `$0E`, acid pools | 8 bytes |

**FOUR SPAWNERS, NOT FIVE.** The search also matched `$1BBAA`, which
was listed here as the players' spawner and is NOT one: it indexes
two per-level tables the same way - `$24A94` thresholds and `$24AAE`
class lists - but it ALLOCATES NOTHING. It is the slot-loop guard
leaf, which disarms a flag and stamps `+$CB` on live player slots
when one of them matches that level's class list. Matching the
search's shape is not the same as being a spawner.

**THESE ARE ENTRIES, AND THE FIRST VERSION OF THIS TABLE WAS NOT.**
The search that found these matches `MOVE.W $400394,D0`, which sits
a few bytes INTO each routine, past the `movem.l` and the two
`move.b`s that take the class pair off the stack. Every row
originally named that instruction instead of the entry - `$12E06`
for `$12DFA`, `$14C52` for `$14C46`, `$15A1E` for `$15A12`,
`$17352` for `$17346`, `$1BBAE` for `$1BBAA`. A substitution
against one of those would redirect a JSR to the middle of a
prologue. If a later search finds a sixth spawner this way, walk
back to the `movem.l` before believing the address.

**Types 7, 8, 9 (`$401890`) and `$0F` (`$4019F8`) have NO spawner of
this shape.** For `$0F` that is still open. For types 7, 8 and 9 it is
not: `$18FFA` creates them, and it is a *seeder* rather than a spawner,
which is why the shape search missed it. It takes no spawn list at all -
it early-outs if any of the nine records is already live, then plants
all nine itself with random collide-checked positions.

### Every array in the table above now has a struct

`src/records.h` types all six: type 1 `sis_player_rec`, type 2
`sis_marble_rec`, type 4 `sis_actor_rec`, `$0E` `sis_acid_rec`,
7/8/9 `sis_t789_rec` and `$0F` `sis_f0f_rec`. The two that landed on
2026-12-19 were the last of them.

`$0F`'s geometry needed no new reading - `$10392`'s clear states it -
and its fields came free, because `$19A40`'s planter writes every one:
`+$04`, `+$0C`, `+$10`, `+$14`, `+$18`, `+$1A`, `+$1B`, `+$1C`, `+$24`
and `+$25` in order. `$19E42` fills the tail: the pack at `+$20` and
three six-byte entries from `+$26`, which reaches `+$38` exactly.

**`+$24`/`+$25` is the counter/limit pair, and types 7/8/9 are the
exception.** Three of the four records that reach those offsets use them
the same way - bump `+$24`, test `+$25 <= +$24`, clear - the actor, the
acid pool and `$0F`, whose walk at `$19BAA` also rewrites the limit to 1
or 4 as it runs. The planter's `8` is an initial limit.

Types 7, 8 and 9 are the ones that differ: `$1912C` takes its limit from
the **mode** (1 for mode 1, 3 otherwise) and reads `+$25` as the type
instead, which `$18FFA` wrote there and hands to `sis_spawnrec`. So
nothing about the offset says which it is - the writer does, and the
odd one out is the record whose seeder puts a type there.

### Types 7, 8 and 9: `+$25` holds the type, three records each

`$18FFA` assigns it directly - `k < 3 ? 7 : (k < 6 ? 8 : 9)` - so the
shared array is **three arrays of three laid end to end and partitioned
by index**, not a free list. Each record's own `+$25` says which kind it
is, which makes `$1912C`'s `!= 7` test a *type* test: types 8 and 9
advance their sequence and fold on its terminator, type 7 either
advances (mode 2) or folds every tick and turns every fourth.

This was readable in the port the whole time. It was **confirmed on a
live machine** on 2026-12-19 by reading the array during the all-levels
recording, which also fixed the frame window: `$1912C` is gated on the
level word at `$400394` holding 4, so it runs on **level 5 and nowhere
else** and attract never enters it. Before the level seeds them these
bytes are cell-block paint - the base is inside `sis_cells` - so a dump
taken in attract shows nine "live" records full of noise.

Patrick's reading is that they are the small squashable creatures of
level 5, one kind per type. That fits nine records, three kinds of
three, live only on that level, and coming up together then
disappearing one at a time - but it is **a hypothesis and is labelled
one** in `src/records.h`. The struct is named `sis_t789_rec`, for the
type numbers, until something settles it. See the note above on
"ghost" and "foe".

### Each array is sized to the max number of its type

An array holds exactly as many records as can be live at once, which is
a useful check on any future reading of these tables. The level column
says only where that maximum happens to fall; the dimension follows the
count, not the level.

| type | records | max live | where that peaks |
|---|---|---|---|
| 2 | 2 | 2 | level 2 |
| 4 | 4 | 4 | level 6 |
| `$0E` | 7 | 1 + 6 in one wave | level 3 |
| 7, 8, 9 | 9 | 9 | level 5 |
| `$0F` | 10 | 10 | level 5 |

Confirmed on 2026-12-22 by `make timeline` over the full playthrough,
which reaches every one of those maxima and never exceeds one.

### Steel marbles and Munchers, which are static

`def[0]`/`def[1]` is the spawn tile, and for these two the def comes
straight from the entry, so the positions are fixed.

| type | level | trigger span | def | spawn tile |
|---|---|---|---|---|
| 2 | 2 | `$00`..`$1F` | `$2276E` | (40,35) |
| 2 | 2 | `$0F`..`$28` | `$227C2` | (57,69) |
| 2 | 4 | `$0C`..`$23` | `$2280A` | (67,53) |
| 2 | 6 | `$10`..`$30` | `$2283A` | (79,83) |
| 4 | 2 | `$05`..`$1E` | `$2260A` | (51,45) |
| 4 | 2 | `$05`..`$1F` | `$22642` | (45,51) |
| 4 | 2 | `$06`..`$22` | `$2267A` | (61,51) |
| 4 | 3 | `$01`..`$18` | `$22696` | (44,33) |
| 4 | 3 | `$01`..`$18` | `$226AA` | (32,45) |
| 4 | 6 | `$00`..`$19` | `$226BE` | (40,48) |
| 4 | 6 | `$00`..`$19` | `$226DA` | (41,57) |
| 4 | 6 | `$06`..`$20` | `$226EE` | (58,52) |
| 4 | 6 | `$06`..`$20` | `$226FA` | (64,49) |

Levels 1 and 5 spawn neither, and level 4 spawns no Munchers.

### Acid pools spawn in WAVES, and level 3's are RANDOM

`$17346` is the odd one out twice over.

**One entry spawns several pools.** `$173A4` reads the entry's attr:
`$05` sets the loop bound to 1, anything else to 6. The body from
`$173F2` allocates a record per iteration and registers each with
`$18E6C` type `$000E`, so a single entry fills a whole wave. Level 3
has one `attr $05` entry and six `attr $06` ones; the first two fill
all seven records, and the remaining five are LATER WAVES that spawn
as earlier pools die and free a record - `$172C2` returning -1 is
what stops a wave short.

**Level 6's defs come from the entry**, at `+2`, through the second
path at `$174AC`, which stores the pointer at `+$2C` and `+$30`:

| level | trigger span | attr | spawn tile |
|---|---|---|---|
| 6 | `$00`..`$19` | `03` | (48,40) |
| 6 | `$00`..`$19` | `03` | (50,43) |
| 6 | `$06`..`$20` | `1E` | (50,59) |
| 6 | `$06`..`$20` | `1E` | (56,66) |

**Level 3's entries carry `+2 == 0`**, and take the first path, which
picks a window into the pointer array at `$23D62` and walks it by
index. The window depends on the attr AND ON A COIN FLIP:
`$13A98(2)`, the bounded random helper documented in
`docs/decomp-inventory.md` as an LFSR on the seed at `$4003A6`. So
**level 3's acid pools are not in fixed places**:

| attr | pools | coin 0 | coin 1 |
|---|---|---|---|
| `$05` | 1 | (62,60) | (61,59) |
| `$06` | 6 | (71,66) (63,69) (64,68) (61,68) (67,70) (73,72) | (74,71) (73,70) (71,70) (61,67) (62,68) (64,68) |

The flip is per entry, so a wave is internally consistent but two
waves in one game need not agree.

### What these tables do NOT give you

The spawn tile is where an object APPEARS. The remaining nodes of its
def graph are the network it then roams, so where something is at a
given frame still needs the live record - `trace --movie` on
`+$C`/`+$10`, not these tables.
