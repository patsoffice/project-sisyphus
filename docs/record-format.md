# The record format: game state in work RAM

A RECORD is a fixed-stride struct in work RAM holding one animated
thing's state: where it is, how fast, what mode, which animation
frame. The game keeps several kinds, each as its own array, and the
routines that tick them are the bulk of what this port has ported.

**It is the other half of `docs/level-format.md`.** That document
describes static data in ROM: heights, strips, spawn points, start
tiles, none of which changes. This one describes the mutable state
that moves through it. The link between the two is thin and specific:
a level's `+$14` start tiles are scaled into a record's `+$0C`/`+$10`
at setup, and `$262B2` picks a spawn point to write back there on a
respawn. Otherwise ROM is read-only input and the records are the
working set.

**How to read this document.** Section 5 is per-type detail. Section 6
is traps that have cost real bugs. Section 7 is what remains open.
Section 8 holds readings that were WRONG and are kept only so nobody
re-derives them; nothing in sections 1 through 7 depends on it.

**MOST OF THIS WAS WRITTEN BEFORE THE PORTS MOVED TO `old-ports/`, and
it shows.** Sections 1 through 4 used to say they were "current", which
is the one claim a document cannot make about itself. Three errors had
accumulated behind it: a struct named as living in `src/` that was
deleted on purpose, a type described as two bytes wide ten lines above
its own fourteen-byte definition, and an open question resting on a
non-conflict that does conflict. Each is corrected below and recorded
in section 8.

So treat a ROUTINE NAME here as a citation, not an address. Most are
`old-ports/` names, which `AGENTS.md` permits citing and warns may be
wrong: `sis_foetick`, `sis_1725a`, `sis_extents`, `sis_overlap`,
`sis_spawn`, `sis_spawnrec`, `sis_boxover`, `sis_ptrmatch`,
`sis_pubreq`, `sis_armreset` and `sis_foestep` are all in that set, so
grepping `src/` for one finds nothing and means nothing. A `$`-prefixed
ROM address is the stable handle; a `struct sis_*_rec` name is live and
checkable.

What HAS been re-verified against the tree, on 2026-12-26: every stride
in section 2's table, every struct name, and the shared-prefix claims in
section 4. The method is in section 2.

---

## 1. The layout

Work RAM is `$400000`..`$401FFF`, 8KB, and it is Atari's `.bss`.
Nothing is ever allocated: there is no malloc, every array is a fixed
global sized to the most of its kind that can be live at once, and a
record is "allocated" by finding one whose `+$18` is zero.

The record arrays sit in declaration order, each ending exactly where
the next begins. That adjacency is not a coincidence to be verified:
it is what a C compiler does with consecutive global arrays, and it is
one of the two chains `tools/memmap.py` measured the bases from.

```
$400018  players[2]      $E2 x  2 = $1C4
$4001DC  olist[31]       $0E x 31 = $1B2
...
$40098C  hud[2]          $0C x  2 =  $18
$4009A4  marbles[2]      $7C x  2 =  $F8
$400A9C  drives[25]      $56 x 25 = $866   -> ends $401302
$401302  actors[4]       $60 x  4 = $180
$401482  acids[7]        $42 x  7 = $1CE
$401650  rows[36]        $10 x 36 = $240
$401890  minis[9]        $28 x  9 = $168
$4019F8  birds[10]        $38 x 10 = $230   -> ends $401C28
```

`$10392` is the ROM's own statement of this. It is the reset that
clears every object array, one loop per array, each writing
`+$18 = 0` and `+$19 = the loop counter`:

```c
/* $10392, one loop per array */
static void sis_armreset(void)
{
    clear(0x4019F8u, 0x38u, 10);  /* type $0F        */
    clear(0x401890u, 0x28u,  9);  /* types 7, 8, 9   */
    clear(0x401482u, 0x42u,  7);  /* type $0E        */
    clear(0x401302u, 0x60u,  4);  /* type 4          */
    clear(0x4009A4u, 0x7Cu,  2);  /* type 2          */
    clear(0x400A9Cu, 0x56u, 25);  /* the drives      */
}
```

Two things fall out of it. `+$19` is ASSIGNED, not inferred: every
loop stores its counter there, so the field is the index within its
own array. And the drive array is cleared differently, zeroing
`+$0C`, `+$10` and `+$1F` as well as the usual pair, so it carries
state the others do not.

### The level builder borrows the whole record block

`$400A9C`..`$401C27` has **two tenants in time**, and this is the
single most confusing thing about the region:

1. **During each level build** the painter treats it as one flat cell
   buffer. `rom3.c` wires it as `.cells` in the paint context,
   `$1A444` fills it, and `$1A658` zeroes it.
2. **During play** the same bytes are the six typed record arrays
   above.

Measured over the full playthrough with a write watch: the painter's
window opens at every level start (frames 115-297, 1135-1219,
2638-2721, 5125-5187, 8498-8619) writing from `$1A4C4`, `$1AF9x` and
`$1B0Bx`, and the record writers only ever run after it closes. The
`$0F` records come alive at frame 9803 from `$19B4C` and `$19CAA`,
well after the level-5 paint window ended at 8619. They never
overlap.

**This is why an array read before its level seeds it holds `$3F`/
`$40` paint rather than zeros**, and why a dump taken in attract
shows records full of plausible-looking noise. The values are the
painter's leftovers.

### There is no gap, and the arithmetic said so

This section used to describe 12 bytes at `$4012F6`, between the last
drive record and the first actor, as the one part of the paint buffer
no record array covered. There are no such bytes. `$56` is 86, 86
times 25 is `$866`, and `$400A9C + $866` is `$401302`, which is where
the actors start: the drive array tiles into its neighbor with
nothing left over. The 12 bytes were the twenty-fifth record's own
tail, offsets `$4A` through `$55`.

The reading survived because the evidence for it was also the
evidence against it. Those bytes are written by the same
`$1A4C4`/`$1AF9x`/`$1B0Bx` painter PCs as the arrays, which was taken
as proof they belonged to the paint buffer and not to a record, when
it is equally what a record's tail looks like. Meanwhile four
independent parts of the map already disagreed: `sis_drivetab` is 100
bytes, which is 25 longs; its note walks the entries to `$4012AC`,
and `$4012AC + $56` is `$401302`; `sis_actorrec`'s note says
`SIS_CELLS_ADDR + $866` is where the drive records end; and
The port that preceded this recorded that `rom3.c` spells `$401302`
that way.

Nothing multiplied the count by the stride until `tools/memmap.py`
grew its RECORDS table, and the error fell out on the first run. That
is the whole case for binding these facts somewhere a build reads
them: all five statements were written down, in prose, and prose does
not notice when it contradicts itself.

### Two names for one set of bytes

Because the region has two tenants, it had one name for years:
`sis_cells`, a single 4492-byte map entry whose note already said
"IT IS ALSO SEVEN RECORD ARRAYS" and then listed six. The map now
carries the six arrays as `sis_driverec`, `sis_actorrec`,
`sis_acidrec`, `sis_enemyrec`, `sis_minirec` and `sis_birdrec`, which is
what lets the enemy records be their own cell instead of an offset
`$1B12A`'s shim had to spell by hand.

---

## 2. The one table

Every other table in this document is a view of this one. When a port
and a ROM disagree about a count or a step, start here.

| type | struct | base | stride | count | ptr table | spawner | what it is |
|---|---|---|---|---|---|---|---|
| 1 | `sis_player_rec` | `$400018` | `$E2` | 2, count at `$400396` | `$1EFF6` | setup | the player marbles |
| 2 | `sis_marble_rec` | `$4009A4` | `$7C` | 2, HARDCODED | `$1EFFE` | `$15A12` / `$22706` | the steel marbles |
| 4 | `sis_actor_rec` | `$401302` | `$60` | 4 | `$1F006` | `$14C46` / `$2257A` | the Marble Munchers |
| `$0E` | `sis_acid_rec` | `$401482` | `$42` | 7 | `$1F07A` | `$17346` / `$23D4A` | the moving acid pools |
| 7, 8, 9 | `sis_mini_rec` | `$401890` | `$28` | 9, as 3+3+3 | `$1F096` | `$18FFA`, a seeder | level 5's squashables, 3 seconds each |
| `$0F` | `sis_bird_rec` | `$4019F8` | `$38` | 10 | `$1F0BA` | `$19A40`, a band gate | level 5's birds |
| `$29` | `sis_enemy_rec` | `$401650` | `$10` | 36, as 3x12 | none, `$1B272` direct | filled by `$186AC` | the detaching playfield, Atari's "alien" |
| `$2A` | `sis_hud_rec` | `$40098C` | `$0C` | 2 | none | - | the HUD |
| default | `sis_drive_rec` | `$400A9C` | `$56` | 25 | `$1F016` | `$12DFA` / `$1DEC0` | hammers, vacuums, the goal, scenery |
| - | `sis_extent_head` | `$4001DC` | `$0E` | 31 | - | `$18E6C` inserts | the presentation slots |

The strides come from the port's own headers, each citing the
instruction that establishes it, and the ROM side corroborates every
one: `$1493C` holds `$60` as an immediate and adds it four times,
`$158CC` holds `$7C`, the row driver `$10`.

**NINE OF THE TEN ARE COMPILE-TIME ASSERTS, so this table is checked by
every build rather than by this document.** `grep -n 'CT_ASSERT(sizeof'
src/` lists them: `$E2`, `$7C`, `$60`, `$42`, `$28`, `$38`, `$10`,
`$0C` and `$56`, each beside the struct it sizes. Name the edit that
makes them fail: add or reorder a field in any record type. The tenth,
`sis_extent_head`'s `$0E`, has no assert because the type is not in
`src/` at all; see section 3.

**`$24AC6` corroborates two strides at once, from a ROM TABLE rather
than an instruction.** It is a four-entry directory of record addresses
that `$1BC88` walks: `$400018`, `$4000FA`, `$4009A4`, `$400A20`. The
first two are the player slots and differ by `$E2`; the last two are
the marbles and differ by `$7C`. Atari's own data agreeing with two
strides derived separately from two immediates is a stronger check than
either, and `tools/romdata.py` carries the four addresses as
`BUMP_SLOT_EXPECT` so the build fails if the table moves.

### Each array is sized to the max number of its type

The array holds exactly as many records as can be live at once. The
level column says only where that maximum happens to fall; the
dimension follows the count, not the level.

| type | records | max live | where that peaks |
|---|---|---|---|
| 2 | 2 | 2 | level 2 |
| 4 | 4 | 4 | level 6 |
| `$0E` | 7 | 1 + 6 in one wave | level 3 |
| 7, 8, 9 | 9 | 9 | level 5 |
| `$0F` | 10 | 10 | level 5 |

Confirmed 2026-12-22 by `make timeline` over the full playthrough,
which reaches every one of those maxima and never exceeds one.

### The drive array is a pool, not a queue

25 records, first-fit from index 0, where `+$18 == 0` means both
"dead" and "free". Records are static at fixed world positions and
the slot is RECYCLED once the player passes: `drive[0]` held a
flavor `$0A` at (504,560) from frame 5920 to 7760, then became a
flavor `$0C` at (840,864) at 7840, while the player moved from
(418,439) to (843,890) past it. Positions are playfield pixels, 8
per tile.

What a drive record IS comes from `+$1F`, the flavor, which selects
one of 43 arms in `$2AB36`'s switch. `$0C` is the hammers, `$0A` the
vacuum, `$05` the goal (one per player slot, except level 6 which has
five and is unexplained). The rest are not identified.

---

## 3. The three-level model

The system has three layers and conflating them is the usual source
of confusion:

1. **Storage.** Eight global arrays, sized to max live count, section
   1 above. A record lives at a fixed address for the whole game.
2. **Identity.** A `(type, index)` pair is the object handle. Nothing
   passes record pointers around; it passes handles, and `$1B12A`
   resolves them.
3. **Presentation.** 31 olist slots, each a handle plus a cached box,
   plus a 32-byte `$FF`-terminated order list at `$4003BC` which is
   bubble-sorted by PAIRWISE BOX OVERLAP rather than by any scalar
   depth, because the scene is isometric.

### `(type, index)` is a handle, and the tables hold DATA pointers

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
These are `&global[i]` as a compiler emits them, which is why the
tables are adjacent in ROM with each one's length exactly its array's
count.

Nor is the type dispatch a jump table. `$1B12A` opens with a chain of
byte compares, each arm loading its own table as an immediate:

**`sis_resolve` BELOW IS AN INVENTED NAME FOR A SKETCH.** No such
routine exists in `src/` or in `old-ports/`: the block is `$1B12A`'s
front end rewritten as C to show the shape, and the name was coined
here. Cite `$1B12A`.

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
and the result is used as a record base, at `+$3A` or `+$58` for the
sequence cursor depending on which type it was.

What the dispatch reads of `struct sis_extent_head` is just its
two-byte HEAD, the `type`/`index` pair that `sis_spawnrec` builds on the
stack and hands to `sis_boxover`, which is what the name records. The
struct itself is fourteen bytes; this document used to call it "a
two-byte struct" ten lines above its own `$0E` definition below, and
section 8 keeps that reading.

Dispatch on MODE, the `+$1A` byte, is a different mechanism;
`$1605C` is the one that does it.

### The olist slot

**THIS TYPE IS NOT IN `src/`.** It is `old-ports/extents.h:49`, and
nothing in the tree uses it: the only mention left in live code is a
comment in `src/scriptdata.h` that points at `src/extents.h`, a path
that no longer exists, and credits a cast in `src/display.c`, a file
that no longer exists either. The 31 records at `$4001DC` are real and
so is the `$0E` stride; what is stale is where this says to find the
declaration. A routine substituted into this area will have to write
the type again from the ROM, per `AGENTS.md` on `old-ports/`.

```c
/* old-ports/extents.h:49, transcribed. NOT a type in src/. */
struct sis_extent_head {   /* $4001DC, stride $0E, 31 slots */
    uint8_t type;          /* +$00  selects the array */
    uint8_t index;         /* +$01  selects within it */
    int16_t v[6];          /* +$02  the box: lo triple then hi triple */
};
```

`1 + 1 + 12` is exactly the `$0E` stride, and `$18F46` compares the
first two bytes as a handle and nothing else. The six shorts are
**lo triple then hi triple, not interleaved**: `sis_overlap` computes
`amin = a[0]+a[1]+a[2]` and `amax = a[3]+a[4]+a[5]`, then tests the
per-axis pairs (1,4), (0,3), (2,5) in y, x, z order.

`sis_spawn` inserts in painter's order: it scans for the first entry
whose box overlaps, takes the first slot whose `type` is 0, then
shifts. It writes only `type` and `index` and never copies the box.
Entry 31 is never written, so a middle insert into a full list drops
the old entry 30.

### Notes on the type system

- **a type is not one-to-one with an array.** Types 7, 8 and 9 share
  one set of nine record pointers.
- **types 1 and 2 are the player slots and the marbles.** Whatever
  the system is for, it is not enemies.
- **type 2's count of 2 is HARDCODED, type 1's is not.** Every walker
  over the player slots takes the count at `$400396`, while `$158CC`
  is a literal `for (i = 0; i < 2; i++)` whose context struct has no
  count field. So the two marbles exist whatever the player count is
  and are NOT one per player.
- **`+$19` is the index WITHIN a type**, not a global object id, and
  `$10392` assigns it. That is what makes `foe_target` correct: it
  stores a PLAYER's `+$19`, which is 0 or 1, and indexes type 1's
  two-pointer table.

`sis_extents` has cases past the pointer-table types, `$29` and `$2A`
among them, so the table above is the types WITH pointer tables, not
the whole set.

---

## 4. The shared prefix

The kinds are not independent layouts. Comparing routines that tick
different kinds, with different strides, different arrays and no
shared code, the same fields appear at the same offsets:

| off | width | what |
|---|---|---|
| `+$00` | long | velocity, x |
| `+$04` | long | velocity, y |
| `+$0C` | long | position, x |
| `+$10` | long | position, y |
| `+$18` | byte | STATUS. Zero is dead |
| `+$19` | byte | index within the type |
| `+$1A` | byte | MODE, which drives dispatch |
| `+$1B` | byte | spawn_attr |
| `+$1C` | long | animation script pointer |
| `+$24` | byte | frame counter |
| `+$25` | byte | the counter's limit |

**THERE IS NO `src/records.h`, AND NO `struct sis_rec_head`.** This
document named that file and that type, and neither is coming back.
The record types live in `src/mobrec.h` and `src/players.h`. It was exactly a shared-prefix struct,
`$1C` wide, composed by five kinds, and it was deleted deliberately:
`tools/memmap.py`'s NO_ROW note gives the reason, which is that it was a
C shape invented so five kinds could share a signature rather than
anything Atari wrote. `src/bump.c` records the same thing at the one
place a port most wants it.

What stands in for it is a PAIR OF ASSERTS PER FIELD, at the routine
that needs two types to agree:

```c
SIS_CT_ASSERT(offsetof(struct sis_player_rec, vel_x)
              == offsetof(struct sis_marble_rec, vel_x));
```

`src/bump.c` carries ten of those, one per field `$1BC88` touches, plus
`sizeof(struct sis_player_rec) == 0xE2`. Name the edit that makes them
fail: add a byte anywhere in the first `$59` bytes of either struct, or
reorder a field. That is strictly better than the struct was, because it
fails at the routine that depends on the agreement instead of asserting
a shape nothing in the ROM has.

Confirmed in three kinds whose TICK routines share no code (they do
meet later, in `sis_extents`):

- **type 4**, `sis_foetick`: returns on `+$18` of 0, bumps `+$24`,
  compares it against `+$25`, dispatches on `+$1A`, folds `+$00`
  into `+$0C` and `+$04` into `+$10`
- **type `$0E`**, `sis_1725a`: the same five, with its own stride and
  its own walker
- **type 1**, the player slots, `sis_setup`: writes `+$0C`, `+$10`,
  `+$14` and `+$18`

**`+$18` is the one to know.** Every tick routine tests it first and
returns on zero, which is why a table of dead records costs nothing
and why an A/B row over such a table witnesses nothing: the whole of
`$14966`'s near-vacuous row came down to this byte.

**`+$24`/`+$25` is the counter/limit pair, with types 7/8/9 the
exception.** The actor, the acid pool and `$0F` all bump `+$24`, test
`+$25 <= +$24` and clear; `$19BAA` also rewrites `$0F`'s limit to 1
or 4 as it runs. Types 7, 8 and 9 differ: `$1912C` takes its limit
from the MODE (1 for mode 1, 3 otherwise) and reads `+$25` as the
TYPE instead, which `$18FFA` wrote there. Nothing about the offset
says which it is; the writer does.

### Where the kinds diverge

Past the prefix each kind adds its own, and the same offset can mean
different things. The clearest case is the animation sequence
pointer:

| kind | sequence cursor | rewind target |
|---|---|---|
| type 4 | `+$58` | `+$5C` |
| type `$0E` | `+$3A` | `+$3E` |

Both walk a list of longs and rewind on `$FFFFFFFF`; only the offsets
move. Fields specific to type 4:

| off | what |
|---|---|
| `+$26` | the signed step the sequence advances by, scaled by 4 |
| `+$27` | the chase gate: the chase runs only on 6 through `$25` |
| `+$56` | the target index, into type 1's table |
| `+$57` | a request byte: `$64`, `$65` and `$66` reseed rather than count |

On player slots `+$14` holds the ground the record stands on, packed
with a hop height in its high word.

### `$1BC88` is the strongest evidence, and it reaches past `+$25`

The three confirmations above are three routines independently agreeing.
`$1BC88` is better than that: it is ONE routine walking records of TWO
DIFFERENT TYPES through one address register, reading the same offsets
on each. That is Atari treating the prefix as shared, not us noticing
that it could be.

Its directory at `$24AC6` names four records: `sis_slots[0]` and `[1]`
at `$400018` and `$4000FA`, then `sis_marbrec[0]` and `[1]` at `$4009A4`
and `$400A20`. One pointer, two strides, ten fields.

**Three of those ten sit well past the `$1C` prefix**, which is how they
got their names. They were `res_36`, `res_56` and `res_58` on the marble
record until this routine proved the player record's names apply there
too:

| off | name | what |
|---|---|---|
| `+$36` | `support_state` | zero means the marble is unsupported |
| `+$56` | `drag` | `$1BC88` adds `$14` to it on a hit |
| `+$58` | `cls` | a class byte; 10 bars a collision |

So the shared region is not `$1C` and then divergence. It is a prefix
plus named fields agreeing as far as `+$58`, with the gaps between them
reserved on one type and live on the other.

### Where types 1 and 2 actually conflict

Past `+$58` the two layouts stop agreeing, and they do CONFLICT rather
than merely name different subsets. Section 7 used to say they never
conflict below `+$74`. They do, in three places:

| off | type 1, the player slot | type 2, the marble |
|---|---|---|
| `+$6C` | `unk_6C`, a BYTE, `$25AF4` stores 9 | `unk_6c`, a WORD, `$15AFA` writes -1 |
| `+$6E` | `unk_6E`, a byte, `$25AFA` stores `$FF` | `path`, a 4-byte pointer |
| `+$70` | `unk_70`, `unk_71`, both `$FF` | still inside `path` |
| `+$72` | reserved | `path_start`, a second 4-byte pointer |

A byte against a word at `+$6C` is a genuine incompatibility, not two
names for one cell, and it is why `src/bump.c` reaches `+$6C` through a
cast to the marble type guarded on the record not being a player. The
earlier divergence point, `+$74`, is only where the PLAYER's windrose
starts; by then the marble has had two pointers and two bound words.

The first disagreement is earlier still and is not a conflict: at
`+$59` the player has a live script pointer where the marble has
fourteen reserved bytes. Reserved is not conflicting, which is the
distinction section 7's question was missing.

---

## 5. What each type is

### Type 1, the player marbles; type 2, the steel marbles

Settled 2026-12-17 by matching per-level spawn-list entry counts
against a played game.

**Type 2 is alive**, and level 1 is why it never looked it. Measured
by replaying a complete 13435-frame game with a watch on both `+$18`
bytes: eight writes in the whole game.

| record | `+$18` at | born | died | level |
|---|---|---|---|---|
| 0 | `$4009BC` | 2100 | 2627 | 2 |
| 1 | `$400A38` | 1491 | 2115 | 2 |
| 1 | `$400A38` | 6832 | 8028 | 4 |

Set to 1 at `$15B08`, cleared at `$15BE4`. Never 2, so the respawn
path `$158F6` takes on a `+$18` of 2 is not what drives these.

**The reason they were never seen is that level 1 spawns none.** The
per-level spawn lists live in a table of longs at `$22706` indexed by
`$400394 * 4`, and level 1's list is empty: its first byte is the
`$FF` terminator. Levels 3 and 5 are empty too, so attract and every
level-1 game could only ever read 0, and did.

| level index | list | entries |
|---|---|---|
| 0 (level 1) | `$2271E` | none |
| 1 (level 2) | `$22726` | 2 |
| 2 (level 3) | `$2273E` | none |
| 3 (level 4) | `$22746` | 1 |
| 4 (level 5) | `$22756` | none |
| 5 (level 6) | `$2275E` | 1 |

Two in level 2 and one in level 4 is exactly what the watch saw.

### Type 4, the Marble Munchers

Type 4 has its own spawner at `$14C46`, the SAME CODE as type 2's
with different constants: the same `$400394 * 4` index, the same
8-byte entries, the same `def[0]`/`def[1] << $13` plus `$40000` into
`+$C`/`+$10`, the same five slots of stride 6. Its table is at
`$2257A`, its span bytes land at `+$52`/`+$54`, and `$14D1E` clears
`+$1A` where type 2 sets `$20`.

Its per-level entry counts match the movie exactly:

| level index | type 4 entries | type 4 records live |
|---|---|---|
| 0 (level 1) | none | none |
| 1 (level 2) | 3 | 3, frames 1958..2506 |
| 2 (level 3) | 2 | 2, frames 4607..5379 |
| 3 (level 4) | none | none |
| 4 (level 5) | none | none |
| 5 (level 6) | 4 | not reached |

Three in level 2 and two in level 3 is the Marble Munchers, which
play-testing already tied to type 4. Level 3 is the proof the two
types are independent: two Munchers there, no type 2 record at all.

### Type `$0E`, the moving acid pools

Identified from play and corroborated by every structural fact
independently:

| what the code says | what an acid pool is |
|---|---|
| zero height, sits 8 BELOW the surface | a POOL, not a creature standing on one |
| renders green | green |
| mode 0, whole-cell velocity | slides cell to cell |
| seven records, live on levels 3 and 6 | where the pools are |

The geometry is the part worth keeping. Type 4 stands `$10` tall ON
the surface; type `$0E` has no vertical extent and sits below it.
Those two constants said "flat and sunken" before anything had been
seen on screen.

The one honest caveat: no ROM text names it, so this is an
identification from observation, not a string in the dump.

**Types 4 and `$0E` are one branch.** `sis_extents` handles them in a
shared case differing in exactly three constants:

| | type 4 | type `$0E` |
|---|---|---|
| sequence cursor it reads | `+$58` | `+$3A` |
| z base | `0` | `-8` |
| z size | `$10` | `0` |

### Types 7, 8 and 9

`$18FFA` assigns `+$25` directly as `k < 3 ? 7 : (k < 6 ? 8 : 9)`, so
the shared array is **three arrays of three laid end to end and
partitioned by index**, not a free list. Each record's own `+$25`
says which kind it is, which makes `$1912C`'s `!= 7` test a TYPE
test: types 8 and 9 advance their sequence and fold on its
terminator, type 7 either advances (mode 2) or folds every tick and
turns every fourth.

`$18FFA` is a SEEDER rather than a spawner, which is why the
spawner-shape search missed it: it takes no spawn list at all. It
early-outs if any of the nine records is already live, then plants
all nine itself with random collide-checked positions.

Confirmed on a live machine 2026-12-19 by reading the array during
the all-levels recording, which also fixed the frame window:
`$1912C` is gated on the level word at `$400394` holding 4, so it
runs on **level 5 and nowhere else** and attract never enters it.

Patrick's reading was that these are the small squashable creatures of
level 5, one kind per type, and `$1924E` SETTLES IT. That routine takes
the player record, runs only when the level word is 4 and the player's
region byte is 1, and walks the nine: for one that is live and not
already mode 2 it takes the published point at `$400690`/`$400692`
against the record's two whole words and squashes it when both
differences are under a threshold, 5 for a type 7 and 4 for the other
two. A squash sets mode 2, clears both velocities, folds through
`$194BA`, and pays:

| kind | splat animation | sound |
|---|---|---|
| 7 | `$21F7A` | `$5B` |
| 8 | unchanged | `$5A` |
| 9 | `$21EFE` | `$5C` |

then `player +$6A += 3`, `$285B0(player, $E)` and `$28608(player, 500)`.

**`+$6A` IS THE LEVEL CLOCK**, which is what makes the three worth
having: `$28C66` counts it down once every 60 frames and the number at
the top of the screen holds the same value, so a squashed creature is
three seconds. The end-of-level `bonus_units * 1000` in `players.h` is
the same seconds paid out at the usual thousand each.

THE BAND IS THE BIRDS' NEIGHBOR, from the same watcher: `$144E4` calls
`$18FFA` when the scroll crosses into course rows 29 through 56 and
`$190EE` when it leaves, where type `$0F`'s gate is rows 3 through 27.
And they WAKE UP when the marble arrives: `$1912C` scans the player
slots first, and a slot that is live, whose ground word is exactly
`$3F6E` and whose region is 1, sets the mode every creature takes
unless it already holds 2. Mode 1 animates at rate 1 where mode 0 is 3.

Measured at frame 9122 of full_playthrough: A3 held `$401930`, record 4,
a type 8, with `|dx|` 3 and `|dy|` 2 against its threshold of 4.
`$400082` went 57 to 60 and the score went 40,650 to 41,150. By frame
9455 three of the nine were squashed, and the five green sprite clusters
on screen sit on five records' projected columns, the squashed one drawn
as a flat splat.

### Type `$0F`

The birds of level 5. Its geometry needed no new reading, since
`$10392`'s clear states it, and its fields came free because `$19A40`'s
planter writes every one: `+$04`, `+$0C`, `+$10`, `+$14`, `+$18`,
`+$1A`, `+$1B`, `+$1C`, `+$24` and `+$25` in order. `$19E42` fills the
tail: the pack at `+$20` and three six-byte entries from `+$26`,
reaching `+$38` exactly. Six go live at frame 9810 on level 5.

THE SPAWNER IS A BAND GATE, which is why it never looked like the other
four. `$19BAA` holds the whole type behind `level word == 4` and calls
`$19A40` only while `$400762` is set and the frame counter is a multiple
of 8. `$144E4` sets that byte when the scroll crosses into course rows 3
through 27 and clears it on the way out, so birds launch over one
stretch of the course, seven or eight times a second, and nowhere else
in the game. There is no per-level table because nothing here is per
level: the five perches are one fixed ROM pair table at `$244F6`.

WATCHED ON THE BOARD, on the all-levels recording. The first launch is
at frame 10737 and all ten records are live by 11281. `$199D6`'s
projection is what ties a record to a sprite, `(pos_y - pos_x) + $88`
into `+$20`, and `$26F3E` draws at `+$20 + $18`: four of the five
magenta sprite clusters at frame 11282 sit on a record's column to the
pixel. The fifth is a record that had just left its perch, drawn as a
starburst rather than as a bird, which is the launch flash and not a
separate object.

NOTHING COLLIDES WITH THEM. Scanning the cartridge for `$4019F8` and
`$1F0BA` as 32-bit immediates finds five sites: the power-on clear,
`$19A40`, `$19BAA`, `$1B12A`'s box arm and `$26F3E`'s draw arm. A
read-watch over a whole record, with the bird teleported onto the
marble, reports those same readers and nothing from the player's chain.
The box `$1B12A` builds for one is a sort key for `$1A80A`, which is
draw order, not a hitbox.

### The drive record runs TWO script machines, not one

Settled 2026-12-23 by reading `$12896` against the ported
`src/script.c` and the five fields that carve up what was
`unk_26[0x10]`. The drive record carries two independent interpreters
whose state sits side by side, and four of its fields were named as
though there were only one.

**Machine A, the bytecode VM at `$12896`.** A stream of big-endian
WORDS, dispatched on `0..$12`: nineteen opcodes, anything else ends
the run. `+$36` is its program counter. The name it carried,
`script`, is what it POINTS INTO rather than what it is, which is why
it now reads `script_pc`: every opcode advances it past the words it
consumed and five of them assign it outright. `+$3A` is the stream's
start address and does not move; `$132E0` reloads `+$36` from it
(`drv_set_script_pc(slot, drv_script_src(slot))`), and `sis_ptrmatch`
compares it against a spawn entry's `def` to ask whether a live
record is already running that script.

The nineteen opcodes, with the record fields each touches:

| op | action |
|---|---|
| `0` | spawn: position x,y (`<< $13`), z (`<< $10`), then `+$1E` and `+$1F`; publishes or queues a spawn by `+$1E` |
| `1`, `2`, `3` | set mode 1, 2 or 0, each reloading the frame cursor |
| `4`, `5` | counted loop A: count into `+$24`, back edge into `+$2A` |
| `6`, `7` | counted loop B, same shape on `+$25` and `+$2E` |
| `8` | jump if a live player record is within 3 tiles in x and y |
| `9` | unconditional jump |
| `$0A`, `$0B` | call and return, through `+$32` |
| `$0C`, `$0D` | load frame script A (`+$46`) or B (`+$4A`) |
| `$0E` | velocity from two words (`<< 8`) |
| `$10` | fold velocity into position |
| `$11` | mode 4, saving the PC of its own opcode in `+$32` |
| `$12` | jump if NO live record matches `+$1B` |

**A count of 0 loops forever.** Opcodes 5 and 7 test for zero BEFORE
decrementing, so a zero count jumps back unconditionally. That is the
ROM's own `beq`, not a port artifact.

**The VM's register file is the shared prefix.** Velocity at `+$00`
and `+$04`, position at `+$0C`, `+$10` and `+$14`, status at `+$18`,
mode at `+$1A` and the class at `+$1B` are all fields section 4
already names. Opcodes `8` and `$12` read `+$18` on OTHER records to
decide a branch, which makes the status byte a VM input and not just a
tick guard.

**Machine B, frame playback.** An array of big-endian longs, each a
`struct sis_frame *`, terminated by `-1`. Reaching a frame is always
TWO loads, the cursor and then the long it names. `+$46` and `+$4A`
are two such arrays' base addresses, and VM opcodes `$0C` and `$0D`
are how a script chooses between them.

**And there are TWO cursors into it**, which is the part that was
missing:

| field | was | who moves it |
|---|---|---|
| `+$3E` `frame_cur` | `cursor` | the script. `$132E0` advances it; VM opcodes 1, 2, `$0C`, `$0D` reload it |
| `+$42` `frame_pub` | `unk_42` | `sis_pubreq` copies `+$3E` here on every publish |

`+$42` read as `unk_42` for as long as it did because both of its
sides are mute: its only writers are that copy and one constant, and
all seven of its readers are in `display.c`, reached as a bare
`rr + 0x42`. What it is shows up in `$27F30`'s arm, which computes
`(+$42 - +$46) >> 2` to get a FRAME INDEX out of the gap between the
cursor and its base. So the display only ever draws a frame
`sis_pubreq` signed off on, and the script can advance `+$3E` past it
without the sprite changing.

**The stride is 4 or 8, chosen by `+$1E`.** `$132E0` advances the
cursor by one long, and by a second when `+$1E` is non-zero.

Three readers turn a cursor gap into an index and they do not agree
on the shift: `sis_pubreq`'s award lookup (flavor 3) and `$13068`'s
flavor-`$19` arm both shift by THREE, while `$27F30` shifts by TWO.
Eight-byte and four-byte steps respectively, which lines up with the
two strides above, but **nothing here establishes that link**: it
would need showing that flavors 3 and `$19` carry a non-zero `+$1E`
and type 6's records do not, and no reading on hand says so. Treat
the shifts as measured and the reason as open.

### `+$24` and `+$25` are a third exception

Section 4 reads `+$24`/`+$25` as the counter/limit pair that type 4,
type `$0E` and type `$0F` share, with types 7, 8 and 9 the exception.
The drive record is another: its counter/limit pairs are at
`+$20`/`+$21` and `+$22`/`+$23`, and `+$24`/`+$25` are the VM's two
loop counters instead.

**`+$25` is genuinely two things.** `sis_pubreq` passes it to
`sis_emitpen` as a pen index when the flavor is 6, `$13068` counts it
to `$1E` and then sets `$40075E`, and VM opcode 6 overwrites it with
a loop count. It keeps the name `tick` only because that use has a
reader outside the VM. No script on hand puts a flavor-6 record in an
opcode-6 loop, and nothing enforces that.

---

## 6. Spawning

### Every per-level spawner

Found 2026-12-17 by searching the ROM for the shape the known
spawners share, `MOVE.W $400394,D0` / `ASL.W #2` / `MOVEA.L #imm,A0`,
which is five sites, though one is not a spawner at all:

| entry | table | array | what | list entry |
|---|---|---|---|---|
| `$12DFA` | `$1DEC0` | `$400A9C` | the 25 drive records | 6 bytes |
| `$14C46` | `$2257A` | `$401302` | type 4, Munchers | 8 bytes |
| `$15A12` | `$22706` | `$4009A4` | type 2, steel marbles | 8 bytes |
| `$17346` | `$23D4A` | `$401482` | type `$0E`, acid pools | 8 bytes |

**FOUR SPAWNERS, NOT FIVE.** The search also matched `$1BBAA`, which
is NOT one: it indexes two per-level tables the same way, `$24A94`
thresholds and `$24AAE` class lists, but it ALLOCATES NOTHING. It is
the slot-loop guard leaf, which disarms a flag and stamps `+$CB` on
live player slots when one matches that level's class list. Matching
the search's shape is not the same as being a spawner.

**THESE ARE ENTRIES, AND THE FIRST VERSION OF THIS TABLE WAS NOT.**
`MOVE.W $400394,D0` sits a few bytes INTO each routine, past the
`movem.l` and the two `move.b`s that take the class pair off the
stack. Every row originally named that instruction instead of the
entry: `$12E06` for `$12DFA`, `$14C52` for `$14C46`, `$15A1E` for
`$15A12`, `$17352` for `$17346`. A substitution against one of those
would redirect a JSR into the middle of a prologue. If a later search
finds a sixth spawner this way, walk back to the `movem.l` before
believing the address.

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

**`src/scriptdata.h` IS THE AUTHORITY, NOT THIS BLOCK.** It carries the
same type with `SIS_CT_ASSERT`s on every offset and the size, so a
layout error fails the build rather than the reading. It spells `def`
as `uint8_t def[4]` and not a `uint32_t`, because this is ROM data
read big-endian and the host builds without `SIS_NATIVE_MEMBUS`: a
plain integer member would come back byte-swapped there.

The entry's `lo`/`hi` become `+$76`/`+$78`, and `$15B72` is the
reverse query, walking the live records asking whether a tile falls
inside that span. `def` is stored at BOTH `+$6E` and `+$72`, which
reads as a fixed base and a moving cursor. `attr` lands in `+$1B`.

**WHICH IS WHICH, SETTLED, AND THE OTHER WAY ROUND FROM THE GUESS
BELOW.** `$15A78` writes both and reads neither, so the spawner cannot
say. `$160AE` can, and it is the only routine that does: it reads
`+$6E`, takes a link byte from inside the node it points at, and
rewrites `+$6E` as `+$72` plus six times that byte. So `+$6E` is the
CURSOR and `+$72` the BASE. The acid record agrees in order, `def_cur`
before `def_base`; the actor record's `way_head`/`way_cur` labels were
not re-examined and are still the spawner's reading.

`$15B08` then sets `+$18` to 1, `+$1A` to `$20`, clears `+$36`,
`+$56`, `+$58` and `+$67`, zeroes **five slots of stride 6** at
`+$38`, and calls `$18E6C` with `(2, +$19)`: the type and index.

### The def is a navigation graph

`def[0]` and `def[1]` are the spawn tile. `$15AAC` turns each into a
position with `coord << $13` plus `$40000`, so positions are tile
coordinates in fixed point and the `$40000` centers them in the cell.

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
at: `records.h` spells that tie as `SIS_NODE_STRIDE`.

**That node is type 2's. TYPE 4 WALKS A FOUR-BYTE NODE**, `{x, y,
next, pad}`, with a single exit rather than four, terminated the same
way by a node whose `x` is `$FF`. Reading race 2's five creatures with
the six-byte stride runs the two Munchers off the end of their lists
and into the next table. The editor's `level-editor/core/src/enemy.rs`
holds the arity per kind and its tests refuse a Muncher carrying a
steel marble's four exits.

### The records the spawners build

| type | struct | stride | the spawner's own fields |
|---|---|---|---|
| 2 | `sis_marble_rec` | `$7C` | `def_cur` +$6E, `def_base` +$72, `span_lo` +$76, `span_hi` +$78, `trail` +$38 |
| 4 | `sis_actor_rec` | `$60` | `way_head` +$4A, `way_cur` +$4E, `span_lo` +$52, `span_hi` +$54, `trail` +$2C |
| `$0E` | `sis_acid_rec` | `$42` | `def_cur` +$2C, `def_base` +$30, `span_lo` +$34, `span_hi` +$36, NO trail |

The acid record differs in two ways that matter. It has no trail
array, and its def points at a FOUR-byte `struct sis_acid_node` (x,
y, an index scaled by 4, and padding) rather than the six-byte
`sis_spawn_node` type 2 walks. Type 4's node is four bytes too, so the
six-byte stride is type 2's alone. And `$17346` writes the position
as `<< 19` with NO `+ $40000`, so an acid pool sits on its cell's
corner where a marble or a Muncher is centered.

The names differ because type 4's predate this work: `way_head` and
`way_cur` were already named for a waypoint walk before `$14C46` was
read, which is independent agreement rather than a tidy-up.

### Where the steel marbles and Munchers start, which is fixed

For these two the def comes straight from the entry, so the positions
are static.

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
`$15A9A` special-cases `$2276E` alone, subtracting `$10` from `+$78`
after the fact: level 2's first entry, the one born at 1491.

### Acid pools spawn in WAVES, and level 3's are RANDOM

`$17346` is the odd one out twice over.

**One entry spawns several pools.** `$173A4` reads the entry's attr:
`$05` sets the loop bound to 1, anything else to 6. The body from
`$173F2` allocates a record per iteration and registers each with
`$18E6C` type `$000E`, so a single entry fills a whole wave. Level 3
has one `attr $05` entry and six `attr $06` ones; the first two fill
all seven records, and the remaining five are LATER WAVES that spawn
as earlier pools die and free a record. `$172C2` returning -1 is what
stops a wave short.

**Level 6's defs come from the entry**, at `+2`, through the second
path at `$174AC`, which stores the pointer at `+$2C` and `+$30`:

| level | trigger span | attr | spawn tile |
|---|---|---|---|
| 6 | `$00`..`$19` | `03` | (48,40) |
| 6 | `$00`..`$19` | `03` | (50,43) |
| 6 | `$06`..`$20` | `1E` | (50,59) |
| 6 | `$06`..`$20` | `1E` | (56,66) |

**Level 3's entries carry `+2 == 0`** and take the first path, which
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

**What these tables do NOT give you.** The spawn tile is where an
object APPEARS. The remaining nodes of its def graph are the network
it then roams, so where something is at a given frame still needs the
live record: a watch on `+$C`/`+$10`, not these tables.

### Where the spawn tables are, since it comes up

Not in the level data. The level directory at `$2BE00` holds six
longs (`$2BEE2`, `$2C54C`, `$2CD9E`, `$2D648`, `$2DE1E`, `$2E790`)
so every level blob begins at `$2BEE2` or later, while all four spawn
tables (`$1DEC0`, `$2257A`, `$22706`, `$23D4A`) sit below all of them
and are reached by a hardcoded immediate rather than through the
directory. So do `$24A94` and `$24AAE`, which belong to the guard
leaf. All are per-level data indexed by the level number, but none is
part of the level geometry.

### How to drive any level

`$400394` IS THE ZERO-BASED LEVEL INDEX. It holds 0 during attract's
level 1 demo and 1 during level 2. The port spells this cell four
ways (`SIS_TILT_STATE_ADDR` in `build/memmap.h`, `B_TOGGLE` in
`board.c`, `flag394` and `.lvl` in `board_rsp.c`) and only the last
is right.

1. watch `$400394` for a write and run until it hits. It fires at
   `$01151C`, with `$011524` the `MOVE.W $00400394.L,D1` that reads
   it straight back
2. poke the level you want at that stop
3. run on: setup builds that level

**ITS LIMIT, which cost a wrong conclusion.** Attract's demo inputs
are canned for levels 1 and 2. Poke a different level and the
geometry changes but the inputs do not, so the marble barely moves
and never descends to where most objects spawn. A type `$0E` sweep on
a poked level 3 therefore read all-dead, and "live only on level 6"
went into this document, wrongly.

So the poke answers "does this level's setup build any of these" and
nothing about what appears later in a level. For that, replay a
recorded movie. **`make timeline MOVIE=<path> FRAMES=<n>`** samples
every array's `+$18` and prints the transitions, which is how the
max-live table above was measured; it reads memory through a real
playthrough, which is what the earlier drafts of this document said
no tool could do.

---

## 7. Open questions

- whether type 1's `$E2` slots are a superset of type 2's `$7C`, or
  two layouts that happen to share a prefix. **SUPERSET IS NOW RULED
  OUT**, so what is left is narrower: the two agree field for field as
  far as `+$58`, which `$1BC88` walks both types through one pointer to
  reach, and then CONFLICT at `+$6C`, `+$6E` and `+$72`, where a byte
  faces a word and two bytes face a pointer. Section 4 has the table.
  The open part is whether the agreeing region is one layout Atari
  shared or two that were edited in step, and the conflicts do not
  settle it: a shared head with private tails is an ordinary way to
  write this, and so is copy and paste
- which of the 43 drive flavors are what. `$0C` hammers, `$0A`
  vacuum, `$05` goal are established; `$03`, `$19`, `$3E` and `$B8`
  were observed with no arm at all
- why level 6 has FIVE simultaneous `$05` goals, `drive[12]`
  through `drive[16]`, all mode `$2`, where every other level has two
- why the strides are the sizes they are: whether each is the exact
  extent of its fields or carries slack
- who writes `+$1A` on a type 4 record, which is
  `project-sisyphus-i19p` and is what section 8's first entry needs
- what `struct sis_frame`'s `+$00..+$03` and `+$08` are. `+$08`
  points into an 8-byte-record stream at `$290E2` whose records are
  NOT uniform, and `get_xrefs_to $290E2` returns nothing, so no
  reader names it. Not guessed on purpose
- whether the marble record's `+$5A` should be renamed too. It is
  called `script` and holds a frame array, which is the confusion
  section 9 describes, but nothing has read its writers closely
- whether flavors 3 and `$19` carry a non-zero `+$1E`, which is what
  section 5's cursor-stride question turns on
- what `+$26` and `+$28` are. VM opcode 0 plants two words there when
  `+$1E` is 1 and nothing in the linked set reads them back

---

## 8. Superseded readings

Kept so nobody re-derives them. **Nothing above depends on this
section.**

### "Mode 1 is the enemy marble" was WRONGLY NAMED

An attract measurement at frame 2700 found three live type 4 records
and read their motion:

| record | `+$1A` | velocity | what the position did |
|---|---|---|---|
| 1 | `0` | `$00080000` | exactly one cell, `$80000`, discrete |
| 2 | `0` | `$00080000` | exactly one cell, discrete |
| 3 | `1` | `$00007897` | `$24CEB`, smooth and sub-cell |

**The motions are measured and stand.** What was wrong is the name:
`$14D1E` clears `+$1A` on EVERY type 4 spawn, so no type 4 record is
ever BORN in mode 1, and the enemy marble is type 2. The mode-1
record had its mode changed at runtime, and the smooth sub-cell
motion belongs to a Muncher in some other state.

The mechanism is real and is in `sis_foetick`: mode 0 folds velocity
into position only on the sequence terminator, so movement comes in
whole-cell jumps at animation boundaries, while modes 1, 5 and 6 run
`foe_ground`, the chase, every tick. Record 3's chase counter `+$27`
ran `$08` to `$17` across those 30 frames; records 1 and 2 held it at
0. `+$1B` does NOT separate them, since records 2 and 3 both carry 3,
which is one reason that field is called `spawn_attr`.

### "Type 2 has never been seen alive"

Recorded for two weeks on the strength of attract plus a one-player
level-1 game, with watchpoints that never fired. Both facts were
true and the conclusion was wrong: level 1 spawns no type 2 records
at all. See section 5.

### "Type `$0E` is a level 6 object"

Also wrong, for the reason in "How to drive any level": a poked level
3 runs level 1's canned inputs, the marble never descends, and the
pools that are plainly visible on level 3 in real play never spawn.

### "A tooling gap worth closing"

This document used to record that no path watched a record array
through a real playthrough, since `disasm replay --movie` emitted
only a PNG and `disasm trace --watch` took no movie. That gap is
closed: phosphor loads a `.phmi` and reads memory, and `make
timeline` is the result.

### "Sections 1 through 4 are current"

The preamble said so until 2026-12-26. Three claims behind it were
false by then, all of them from the tree the document was written
against, before the ports moved to `old-ports/`:

- `struct sis_rec_head` was named as living in `src/records.h`. It was
  deleted on purpose and `tools/memmap.py`'s NO_ROW note says it is not
  coming back. Paired `offsetof` asserts replace it.
- `struct sis_extent_head` was called "a two-byte struct" ten lines
  above its own fourteen-byte definition. Two bytes is its head, the
  `type`/`index` pair the dispatch compares.
- the type for that struct was cited as `src/extents.h`, with a cast in
  `src/display.c`. Neither file exists; the type is in
  `old-ports/extents.h` and nothing in `src/` uses it.

The lesson is not that the three were wrong. It is that a document
cannot assert its own currency, because nothing fails when that stops
being true. The strides in section 2 have compile-time asserts behind
them and did NOT drift.

### "Types 1 and 2 never conflict below `+$74`"

Section 7 carried this while the types conflicted at `+$6C`, `+$6E` and
`+$72`. The reading came of comparing which offsets each layout NAMES,
where the marble's reserved blobs look like agreement; comparing the
WIDTHS of the live fields is what shows the byte against the word.
`src/bump.c`'s guarded cast is the code that had to know.

### Two invented names

- **there were no ghosts in this game.** Some 470 references carried
  a name that persisted from an early guess. They are type `$0E`,
  the moving acid pools. The rename happened and no reference
  remains. Four differentials had also declared
  `const GHOSTS = 0x401890`, which is types 7, 8 and 9, not the acid
  pools at `$401482`; they say `MINIRECS` now.
- **"foe" was a guess that happened to land**, and is kept out of the
  names anyway. The ROM calls `$401302`'s four records type 4 and
  every live one measured is hostile, so the name is accurate for
  the array. But the TYPE SYSTEM is not about enemies: the player
  slots and the marbles are types in it too, and type 4 shares its
  layout with the acid pools, which are a hazard rather than a
  creature. `src/mobrec.h` calls the layout an ACTOR record, naming
  what the array provably is. What WAS wrong there was two arrays
  sharing the word, and that is fixed: `$401890` is `B_MINIRECS`,
  not a second `B_FOERECS`.
- **Type `$29` is `sis_enemy_rec` anyway, by choice.** Atari's design
  document calls it an ALIEN, section 2.1.5, "parts of the playfield
  which detach themselves to attack"; this project spells that enemy.
  So the word now carries two meanings here: the type 4 actors above,
  which prose has used it for all along, and type `$29`'s detaching
  playfield. The arrays are at different addresses on different
  strides and neither reads the other, so this cannot go wrong in
  code the way `B_FOERECS` did. It can go wrong in PROSE: write "the
  type 4 actors" or "the type `$29` records" where it matters, and do
  not read a bare "enemy" in text written before 2026-12-24 as
  anything but type 4.

### "`$1EFF6` is four pointers"

It is TYPE 1's table and holds TWO, the two player slots. The right
answer is the interesting one, so it is worth stating what the lookup
actually does:

```c
/* $14A1C */
static uint32_t foe_target(const uint8_t *mem, uint32_t slot,
                           const struct sis_foestep *t)
{
    uint32_t i = (uint32_t)(int32_t)(int16_t)setup_u16(mem,
                                                      slot + 0x56u);

    return setup_u32(mem, t->eff6 + (i << 2));
}
```

**An actor's target is a PLAYER**, which is what makes `+$56` worth a
name, and it explains `$1D242`, which scans the player table to
decide which one a given record chases.

---

## 9. Traps

### `+$56` holds an ID, not a position

`$15794` does not store the slot's position in the table; it stores
the chosen record's `+$19` ID byte, sign extended:

```c
/* $15794: `pick` is the chosen target, `rec` the actor */
setup_put16(mem, rec + 0x56u,
            (uint16_t)(int16_t)(int8_t)mem[pick + 0x19u]);
```

`+$19` is an identity: the same byte `way_taken()` compares to decide
whether a candidate is already spoken for. So `+$56` names WHICH
OBJECT, and `$1EFF6` is what turns an id back into an address.

**The candidates are players only.** `$15794` walks
`t->slots + i * $E2` for the player count, so only a type 1 record
can ever be picked. The index is nonetheless a SIGNED word and
unchecked, and type 2's table is immediately adjacent, so an id of 2
or 3 WOULD resolve to a marble. Nothing establishes that any object
carries such an id: this is a note about the shape of the lookup, not
a claim about the game.

### `+$3E` is a pointer in one kind

This has cost real bugs twice. On a type `$0E` record `+$3E` is the
rewind target, a POINTER, and `$13344` tests the long it points AT
against -1, not the pointer itself. A port that compared the pointer
never took the early exit. `test_slots` had the same misreading and
passed either way, because its fixture staged a bare value there.

The general shape: an offset holding an ordinary long in one kind can
hold a pointer in another, and nothing about the byte at that address
says which. Ghidra's notation separates them (`_DAT_0040065a + idx`
is the VALUE at that address used as a base, `&DAT_0040076e + idx` is
the table AT it) and it is easy to skim past. Check the spelling
whenever a record field is an address.

On the drive record it is now `frame_cur`, and section 5 covers both
cursors. The rewind target this entry describes is `+$46`/`+$4A`.

### A field named for what it points at reads like what it is

`+$36` was `script` and `+$3E` was `cursor` on the same record, which
makes them sound like one mechanism in two parts: the script, and the
cursor into it. They are two unrelated interpreters. `+$36` walks a
word stream of opcodes and `+$3E` walks an array of frame pointers;
nothing ever sets one from the other. Reading `rec->script` as "the
thing `rec->cursor` indexes" is the natural reading and it is wrong,
which is the whole argument for `script_pc` and `frame_cur`.

**The confusion is still live elsewhere.** The marble record's `+$5A`
is also called `script`, and `collide.c` plants `$20FAA` into it,
which is a FRAME array, not bytecode. So two records carry a field
called `script` holding two different kinds of thing. The drive
record's is renamed; the marble record's has not been read closely
enough to rename, and that is open.

### Which kind a routine works on is settled by the WALKER

Measured 2026-12-18 after typing `$1815A` wrong. **The fields a
routine reaches tell you how wide the record is, not which one it
is.** `$1815A` writes `+$6E`, which only the marble record had a name
for, so it was typed as a marble's, and both its callers turn out to
walk the player array. The player record carries that cell too;
nobody had looked.

There are two walkers and everything hangs off one of them:

| walker | base | stride | count | body |
|---|---|---|---|---|
| `$251DE` | `$400018` | `$E2` | `sis_nslots` | `$253EC` |
| `$158CC` | `$4009A4` | `$7C` | 2, a literal | `$158F6` |

So `$17F66`, `$253BC`, `$1815A` and `$26196` are reached through
`$253EC` and see PLAYER records, while `$1605C`, `$160AE` and
`$15C46` come through `$158F6` and see marble records. Chase the
xrefs up to one of those two before choosing a type.

**Two routines are reached from both**, and not for the same reason:

- `$261BC` reaches the player-only cells at `+$BC` and `+$C4` ONLY
  inside the arm its `primary` flag opens, and that flag is the ROM's
  own identity test at `$261D4` against the two player bases. The
  test is what makes the player view sound, so the port takes the
  prefix and recovers the player record inside that arm.
- `$253BC` reaches `+$1D`, `+$2A`, `+$32`, `+$34` and `+$36`
  unconditionally on both, with no test to hang that on. It is the
  one routine the current types cannot express, which is the argument
  for a shared body wider than the prefix.

  **IT LANDED ANYWAY, AND THE CAST IS WHAT IT COST.** `sis_mark_footing`
  in `src/roll.c` takes `struct sis_player_rec *`, and the marble
  walker's body in `src/marble.c` reaches it as
  `(struct sis_player_rec *)(void *)rec`, which is the third of four such
  casts in that one function: `sis_anim_step`, `sis_screen_track`,
  `sis_gate` and this. The casts are sound at these offsets and not by
  luck: every field the routine touches is either shared with the marble
  record at the same offset (`pos_x` `+$0C`, `ground` `+$14`, `region`
  `+$1B`, `support_state` `+$36`) or lands inside `res_1D` and
  `res_2A[$0C]`, which `struct sis_marble_rec` reserves and nothing else
  reads. So this paragraph's argument stands as an argument: four casts
  in a row are what a type system says when the shared body is real and
  unnamed.

### "record" and "slot" mean the same thing

`sis_foetick(uint32_t slot, ...)` and `sis_1725a(uint32_t rec, ...)`
operate on the same sort of thing. The parameter name is whatever the
porter reached for, not a type distinction. Where this document needs
to be specific it says which KIND.

### Why the context structs are lists of addresses

Every context struct in this port is a list of ADDRESSES rather than
a pointer to a struct because these live at fixed places in 8KB of
work RAM that the genuine ROM reads and writes in the same frame. A
substituted routine has to write `$400996` and not `$40098C` because
Atari's code is reading the same bytes.

---

## Method

Same discipline as the level format: a field is derived from the
instruction that reads it, and the strides from the instruction that
establishes them. What a record MEANS is often only legible from the
routine that ticks it, so the citations point at routines rather than
at single reads where that is the honest answer.
