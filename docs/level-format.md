# The level format, as far as the ROM has been read

What a level IS, in data.

A level is **one header record**. An array of six pointers - one per
race - gives its address, and the header is a fixed field block that
names everything else: where the marbles start, how many rows the level
has, and the two tables the terrain is built from. Those are **strip
records**, which describe bands of the playfield, and **height
streams**, which give each cell its corner heights a byte at a time.
The geometry lives in the cartridge; the streams live in a second ROM
region. Nothing in a level is a pixel.

So, in order: the directory, the header and its fields, the strip
record, the stream encoding, and the corner heights they decode to -
all of it in the coordinate system the next section defines.

**ON THE ROUTINE NAMES.** A `sis_*` name here is a CITATION, not an
address. Many are names from the port that preceded this one, now in
`old-ports/` and bound for deletion, so grepping `src/` for one finds
nothing and means nothing. The `$`-prefixed ROM address is the stable
handle and every finding below rests on one. Where this document said a
file "records" or "settles" something, the evidence is a comment in that
preceding port, which `AGENTS.md` permits citing and warns may be wrong:
re-verify before building on it.

### On the addresses in this document

An address is PROVENANCE, not a name. `$2BE00` is the level directory;
the address says where to disassemble to check that claim, and is
otherwise not the interesting half. Every field here is tied to the
instruction that reads it, because that is the only thing that makes a
format document better than a guess, and the bytes alone will support
several alignments with the wrong one reading exactly like the right
one.

This document is incomplete on purpose: fields nobody has traced are
listed as unknown rather than filled in with a plausible name.

Addresses are image addresses. `atari-assets/marble_program.bin` is a
base-0 dump of the whole space, so `$2BE00` is at file offset
`$2BE00`; the 128K cartridge is the window at `$10000`.

## Six of everything

There are six races, and the ROM carries six of each per-level table.
That count is worth stating first because it is the sanity check on
every table below: a seventh entry means the table is not per-level.

| what | per level | where |
|---|---|---|
| level directory | a pointer to the header | `$2BE00` |
| level header | `$66A`-`$972` bytes | through the directory |
| spawn-point directory | a pointer to an `$FF`-terminated list | `$1EF1A` |
| level slice | `$C3` words, PURPOSE NOT KNOWN | `$1FC10` |
| staging byte | one byte, to the staging dispatch | `$24994` |
| staging word A | one word, to a second dispatch | `$239A0` |
| staging word B | one word, to the staging dispatch | `$239AC` |
| region-crossing directory | a pointer to an `$FF`-terminated list | `$1EB16` |
| fall velocity x | one signed byte, a whole tile per tick | `$1EB2E` |
| fall velocity y | the same, in the other axis | `$1EB34` |

The last three of the first seven are named for what they DO rather than
what they are,
because what they are is not settled: the dispatches they feed have not
been read. That is still better than the three rows that used to read
"a byte table" and "a word table" twice, which said only that someone
had counted six entries.

## The coordinate system, and what a tile measures

Every number below this point is in one of three units, and the whole
format is unreadable without knowing which. The conversions are exact
and each is a shift in shipped code, not a ratio anybody fitted.

| scale | unit | one tile | read as |
|---|---|---|---|
| fine | 1 | `$80000` | a RECORD's longs at `+$0C`, `+$10`, `+$14` |
| published | `$10000` fine | 8 | the HIGH WORD of those longs |
| tile | `$80000` fine | 1 | `pos >> 19`, or published `>> 3` |

Those three offsets are `pos_x`, `pos_y` and `ground` on
`struct sis_rec_head`, shared by every record kind - NOT the header
offsets of the same names further down this document, which are a
different space entirely.

**A TILE IS `$80000` FINE UNITS, which is 2^19**, and the number is a
literal in five separate spawn sites rather than a derivation:

```c
wr_be32(r->h.pos_x, (uint32_t)((int32_t)px * 0x80000 + 0x40000));
wr_be32(r->h.pos_x, ((uint32_t)(int32_t)b0 << 19) + 0x40000u);
```

Both forms appear among the routines that read it, and `$40000` -
half a tile - is the CENTRE offset that puts a planted object in the
middle of its cell rather than on a corner. The readback agrees:
`sis_acidstep` and `sis_acidmove` recover a tile index with
`(int32_t)rd_be32(rec->h.pos_x) >> 19` to compare against a waypoint's
tile bytes, and the same shift runs on the saved pair.

So the fine long carries **19 bits of resolution per tile** - about
524,000 steps across one cell - of which the top 3 are the tile index
and the bottom 16 are below anything the rest of the game can see.

### The published coordinate is the high word, and it is eighths

Nothing outside the integrator uses the full long. The publish writes
the high word and the quantize splits it:

```c
/* the XY publish ($1BB08) and the full publish ($1BAB2) */
at_put16(... pub.pub_x, rd_be16(h->pos_x));

/* the quantize ($1BB50): published -> tile plus sub-tile */
sub_x  = x & 7;
tile_x = x >> 3;
slope  = (x & 7) <= (y & 7) ? 1 : 0;
```

`>> 3` and `& 7` are what make it **eight published units per tile**,
and three more sites say the same from the other direction: the enemy
publish (`$1BB28`) writes an enemy record as `(int8_t)tile_x << 3`,
`sis_rsetup` plants a
respawn point as `(tile * 8 + 4) << 16` - the `+ 4` again the cell
center - and `sis_pubsplit` repeats the `>> 3`/`& 7`
pair for the ground query.

`slope` IS THE DIAMOND'S DIAGONAL. Comparing the two sub-tile offsets
splits the cell into two triangles, and the ground query below uses it
to pick which pair of corners forms the plane under the marble.

### The projection is 2:1 isometric: a cell is 16 by 8 pixels

`sis_rscroll` is the whole of it, in published units:

```c
d4  = wrap(pub_y - pub_x + 0x88);                    /* screen x */
avg = (pub_x + pub_y) >> 1;
d2  = wrap(height_ref + ground_hi + 0x54 - avg);     /* screen y */
```

`height_ref` IS THE HEADER'S ORIGIN FIELD, which is worth following
because it is the one place a header field reaches the screen directly.
The level entry sign-extends `+$10` into a LONG - `$16F4A` is
`move.l D0,($40097C)` after an `ext.l` - and the projection reads the
word at `$40097E`, which is the low half of that same long. For an
origin of `$C0F0` the long is `$FFFFC0F0` and its low word is `$C0F0`
again, so the reference the projection adds starts out as the origin
word bit for bit.

The long is also what moves: five readers compute
`($40097C) - origin`, so it is a running camera total measured from the
origin. WHAT MOVES IT IS NOT ESTABLISHED HERE - the header sets its
starting value and the projection reads its low word, and the code
between those two has not been traced.

Read as basis vectors, one tile of movement is:

| step | screen x | screen y |
|---|---|---|
| `+1` tile in x | `-8` px | `-4` px |
| `+1` tile in y | `+8` px | `-4` px |
| `+1` published unit of height | `0` | `-1` px |

so **a cell draws as a diamond 16 pixels wide and 8 tall**, the classic
2:1 lattice, and ONE PUBLISHED UNIT OF ELEVATION IS ONE PIXEL - the
ground term enters `d2` unhalved where the x/y sum is shifted down one.

ONE TERM IS MISSING FROM THAT, and it is a drawing rule rather than a
geometric one. Before the two lines above, `$1BA1A` adds **2 to the
height term** when three things hold at once: the record's class byte at
`+$58` is `$2F`, `$30` or `$31`, its published x is ODD, and the
magnitude of its x velocity long exceeds `$4000`. So a fast marble of
those three classes draws two pixels high on alternate columns - a
half-tile bob, pinned to the lattice's parity, that costs nothing in
world space because it never touches the position.

The orientation builder (`$1C014`) agrees on the shape from a different
direction. It projects the windrose's eight direction vectors around
the slot's screen origin with `hi` from `(b - a)` and `lo` from
`(c - ((a + b) >> 1))`, which is the same `y - x` horizontally and
`z - (x + y)/2` vertically. It reads that origin out of the record's
`scr_x`/`scr_y` at `+$1E`/`+$20` - where the scroll tracker leaves the
pair above - so the projection is computed once per record and the
eight vectors hang off it.

The grid width closes against the display. A row is 22 cells, 21 on an
odd diagonal; 22 cells of 16 pixels is 352, against a 336-pixel
screen - one screen wide plus a margin, which is what an isometric
scroller needs and what a 21/22 parity narrowing looks like in pixels.

`$88` and `$54` are BIASES AND NOTHING IS CLAIMED ABOUT THEM. They
place the origin in motion-object coordinates; neither is the centre
of a 336-pixel display, and what they are measured from has not been
traced.

### Height is the same unit, and `$10000` is the proof

`sis_rground` is where the level's corner heights become a world
coordinate:

```c
return (int32_t)(((int32_t)g4 * (int32_t)at_s16(RSP_SUB_X) +
                  (int32_t)g6 * (int32_t)at_s16(RSP_SUB_X + 2u)) *
                     0x2000 +
                 ((int32_t)at_s16(RSP_H_C42) << 16));
```

A corner height is multiplied by **`$10000`**, which is the published
unit exactly - so a height word out of the level data is one published
unit, one screen pixel, and one eighth of a tile. The interpolation
term settles the sub-tile: a step of 1 in `sub_x` is worth `$2000`, and
eight of those make `$10000`, one whole corner-height unit. `sub_x` only
reaches 7, which is the fencepost a lattice wants - the eighth step is
the NEXT cell's corner and that cell's own query supplies it.

Which pair of corners it uses is `slope`:

```c
if (at_s16(RSP_SLOPE) == 0) { g4 = C38 - C42; g6 = C36 - C38; }
else                        { g4 = C36 - C2C; g6 = C2C - C42; }
```

THE FOUR CELLS COME ONE FROM EACH ROW. `sis_rcaba` fills four rows of
four corners into `sis_heightgrid` at `$401C28`, and `$401C2C`,
`$401C36`, `$401C38` and `$401C42` are `row0+2`, `row1+3`, `row2+0` and
`row3+1` - which is what a cell's four corners look like on an isometric
lattice, where they belong to four different diagonals rather than to
one row.

THE FOUR ROWS ARE ONE ARRAY, `int16_t grid[2][2][4]`, `$20` wide. The
four flat literals `$1C676` loads into A0 through A3 are an UNROLLED
READER rather than four objects, and three witnesses outvote them.
`$1CABE` walks all four with a SINGLE pointer, advancing by `*p + 8`
where the addend comes from the stride-3-word table at `$24B3A`; those
addends read +8, -16, +8, so the walk is `$401C28`, `$401C38`,
`$401C30`, `$401C40`, a row stride of `$10` and a column stride of 8,
which is column-major across a 2x2. `$1CC62` reaches all four off ONE
base in A1, as `lea (0x8,A1)`, `lea (0x10,A1)` and `lea (0x18,A1)`. And
the rotating index is the 2x2 itself: each tile contributes the one
corner facing the sample point, which is what a bilinear read of a
neighborhood needs.

`sis_rcaba` also settles something the reference stream section leaves
open. The per-row value is applied as `refs[row] - 0x80`, so **a
reference word is a row base height biased by `$80`**, which makes
level 1's `$0080` a base of zero and explains the `$80` the stream
decoder restarts at.

And a terrain byte of zero is handled as a SPECIAL CASE rather than as
a height:

```c
int16_t sc = (int16_t)(*psum - 0x80);
pc[0] = (int16_t)(pb[0] ? (int16_t)(sc + pb[0]) : 0);
```

A nonzero byte is `base + byte`; a zero byte sets the corner to a flat
0 instead, skipping the base entirely. On a row whose base is not zero
those two are far apart, so **zero does not mean "ground level" - it
means something else, and a hole is the obvious reading**. What makes
it only a reading is that the hole tests proper are elsewhere:
`sis_height` returns 0 outright on a zero tile-table entry and on
`(v & $0FFF) == 0`, and whether a zeroed CORNER is the same condition
has not been traced.

### How big things are, in published units

`sis_extents` is the authoritative answer: it writes a six-word box -
min `(x, y, z)` then max - anchored on the record's published position.
That routine carries the full dispatch; the sizes are:

| type | footprint | height | source of the footprint |
|---|---|---|---|
| 1, 2 | 6 x 6 at `pos-3` | 6 at `pos+1` | fixed |
| 3 | per frame | `$10` at `-$10` | descriptor at `+$3E` |
| 4 | per frame, else 8 x 8 | `$10` | descriptor at `+$58` |
| 5 | per frame | `$18` | descriptor at `+$3E` |
| 6 | `$20` x per frame | `$28` | descriptor at `+$3E` |
| 7, 8, 9 | per frame | 6 live, 0 when caught | descriptor at `+$1C` |
| `$0A` | per frame | 0 at `-8` | descriptor at `+$3E` |
| `$0B`, `$0D` | per frame, else 8 x 8 | `$18` at `-8` | descriptor at `+$3E` |
| `$0C` | per frame, else 8 x 8 | `$10` | descriptor at `+$3E` |
| `$0E` | per frame, else 8 x 8 | 0 at `-8` | descriptor at `+$3A` |
| `$0F` | 8 x 8 at `-4`, or none | 4 | fixed, collapses in mode 2 |
| `$29` | 4 x 4 at `byte*8+2` | `$14` | the `$1658` table |
| `$2A` | a point | a point | the `$98C` table |

**THE MARBLE IS A 6-CUBE**, three quarters of a tile, and two routines
say so independently: `sis_extents` gives types 1 and 2 a 6 x 6 x 6 box
at `pos - 3`, and `$14E92` builds the same box by hand as `pub - 3`
with a span of 6 before walking the enemy table. Types 1 and 2 are the
player records at `$400018` and the marble records at `$4009A4`;
`docs/record-format.md` has the pointer-table chain that fixes which
is which.

TYPE `$29` CORROBORATES THE EIGHTHS from a sixth direction. Its box is
built as `rd_sb(table + i) * 8 + 2`, which takes a signed byte that is
already a TILE coordinate and multiplies it into published units - the
same `* 8` the publish does with a shift - then centres a 4-wide box
inside the cell with `+ 2`. Nothing else in the dispatch reads a tile
byte, which is why this one needs the conversion spelled out.

Type 6 is the outlier worth noticing: `$20` published units wide is
FOUR TILES, with a `$28` height, which is not an actor shape. What it
is has not been traced.

**AN ENEMY'S BOX TRAVELS WITH ITS ANIMATION FRAME.** The per-frame
entries above chase the record's sequence pointer and read four SIGNED
BYTES at `+4` through `+7` - `bx`, `by`, `bw`, `bh` - so the box is a
property of the drawn frame and not of the creature. Signed bytes give
it `+-128` published units of reach, sixteen tiles, which is far more
than any frame is likely to use.

Where that pointer is `-1` the fallback is **a span of 8, one tile's
footprint**, but its ANCHOR IS NOT UNIFORM and the difference is a
whole tile: types 4, `$0E` and `$0F` start it at `-4`, centred on the
record, while `$0B`, `$0C` and `$0D` start it at `0`, so their box
hangs off one corner. Nothing here says why, and a reader sizing a
hitbox has to take the type's own arm rather than the shape.

Types 7, 8 and 9 are the ones that change box on being CAUGHT: live
they are 6 tall starting at the record's own z, and in mode 2 - the
mode `$1924E` and `$19D94` stamp - the height becomes zero and the
min drops 8 below, which is a plane under the floor rather than a
body.

The hand-rolled tests in the catch scans are in the same unit and are
worth having beside the table, because they are the numbers the game
actually plays by:

| test | window | in tiles |
|---|---|---|
| `$1924E` catch radius | 4, or 5 for kind 7 | 1 to 1.25 wide |
| `$193D8` overlap radius | the same 4 or 5 | 1 to 1.25 wide |
| `$19D94` hole | `-6..+6` x, `-4..+8` y | 1.5 by 1.5, offset |
| `$14E92` marble | `-3..+3`, z `0..$0E` | 0.75 |
| `$14E92` enemy default | `-4..+4`, z `0..$10` | 1.0 |

## The directory, and how a level is selected

`$400394` holds the level word. Everything per-level indexes off it,
and `$1A236` is the clearest example - it is the routine that enters a
level. In the port's own idiom:

```c
/* $1A236, the level entry. */
#define SIS_LVLDIR_ADDR 0x2BE00u

at_put16(SIS_TILT_STATE_ADDR, 0);       /* $400394, the level word */
at_put16(0x400662u, 0);
at_put16(0x400664u, 1);

level = (int16_t)at_u16(SIS_TILT_STATE_ADDR);
at_put32(SIS_LVLREC_ADDR,
         at_u32(SIS_LVLDIR_ADDR + (uint32_t)level * 4u));
```

The one thing the C hides and the instructions do not: `$1A24C` reads
`$400394` BACK rather than reusing the zero it just stored, so the
index is a live read of the cell and not a constant. It matters only
if something between the two writes it, and nothing does here - but
the ROM's shape is the live read.

So the directory is **an array of six pointers to the level header** -
`struct sis_level_header *levels[6]`, indexed by the race - and
`$400474`, `sis_lvlrec` in the map, caches the one it selected. 33
routines read that cell; it is the spine of the whole format, and
"which level am I on" is a pointer in RAM rather than an index anything
recomputes.

The six headers it points at:

| race | `levels[n]` points at | span to the next |
|---|---|---|
| 1 | `$2BEE2` | `$66A` |
| 2 | `$2C54C` | `$852` |
| 3 | `$2CD9E` | `$8AA` |
| 4 | `$2D648` | `$7D6` |
| 5 | `$2DE1E` | `$972` |
| 6 | `$2E790` | to the cartridge end |

The sizes are differences between consecutive entries, so they are the
SPAN between headers rather than a length the ROM stores. Nothing
read so far gives a header its own length field.

### The 202 bytes between the directory and the first header

It begins exactly where the six-long directory ends, `$2BE00 + 6*4`,
and runs to the first header. What can be said about it:

**It is the pen table for `$1344C`'s `$19` upload path.** `$1358C`
reads a byte from the level header's `+$2A` stream and `$1358E` adds
it to `$2BE18` with `addi.l #$2be18,D1`, handing the sum to `$1A668`
as its pen argument. So the stream's bytes are indices into this
region and this region is what they index. See `sis_tile_pens` in
`tools/memmap.py`.

This entry used to read "**No instruction in the ROM names any
address in it**", checked at `$2BE18`, `$2BE40` and `$2BEC0`, and
concluded the region was either dead or reached through a pointer no
scan could attribute. The conclusion was wrong and the check was the
reason: **Ghidra does not report an xref for an address used as an
immediate operand.** `$1353E`'s `movea.l ($0002be14).l,A0` shows two
xrefs; `$1358E`'s `addi.l #$2be18,D1`, eighty bytes later in the same
function, shows none. A scan that trusts the xref list cannot see the
second one, so "nothing names it" meant "nothing dereferences it",
which is a different claim.

The directory base itself does have exactly two readers, `$1A260` and
`$16EE6`, both computing `$2BE00 + level*4`, so neither reaches past
`$2BE17` - that part held up. `$1353E` is a third reader and takes
the last entry as a literal rather than by index.

**Its shape is uniform but its unit is not settled.** Every second
byte is `$00`, `$10`, `$20` or `$30` - low nibble always zero - and
every other byte is small. The head reads `24 00 24 10 24 20 24 30
24 00 06 10 16 00 08 10` and the tail `15 20 0F 00 17 20 0D 00 19 20
0B 00 1B 20 09 00`, so the pattern holds across all 202 bytes. That
admits 2-byte units of (value, selector) or 4-byte units of two such
pairs, and nothing here separates them.

**202 bytes is 101 words, an odd count**, which argues against a clean
word table - or says a boundary is off by one unit. The first header's
start is not in doubt: the row count in level 1's header sums its own
reference stream exactly, so the directory's target is right and the
gap's END is right with it.

Recorded rather than sliced. A region with no reader is the one case
where reading the bytes CANNOT be checked against a consumer, which is
this document's whole method - so the shape above is an observation
and the unit is left open.

### The per-level staging bytes are two six-entry tables that abut

The level stage routine (`$16EC6`) is the other writer of `sis_lvlrec` -
it does the same `levels[level]` load the level entry does - and it
fills both of the staging words the level entry had cleared and set:

```c
/* the level stage routine: staging words A and B, per level */
at_put16(STAGING_A, at_u16(0x239A0u + (uint32_t)level * 2u));  /* $16F1E */
at_put16(STAGING_B, at_u16(0x239ACu + (uint32_t)level * 2u));  /* $16F24 */
```

(`STAGING_A` is `$400662` and `STAGING_B` is `$400664`.)

and hands each to `$2FFB8` and `$2FF28` in turn.

The twelve words at `$239A0` are **two six-entry tables that abut**,
not one table of twelve - `$239AC` is `$239A0 + $C`, and each reader
indexes its own base by the level:

| table | into | level 1-6 |
|---|---|---|
| `$239A0` | `$400662` | 0, 1, 1, 1, 1, 1 |
| `$239AC` | `$400664` | 1, 2, 2, 3, 3, 0 |

Both belong in the six-of-everything list. Read as twelve they look
level-selected rather than level-sized, which is how one routine
reading a table twice at two bases manufactures a single table of
twice the length.

### Where the six spawn-point lists actually are

The directory row above gives `$1EF1A` and the entry type. The lists
it points at, with the count each holds:

| level | list | points | bytes |
|---|---|---|---|
| 1 | `$1F1D8` | 59 | `$F0` |
| 2 | `$1F2C8` | 79 | `$140` |
| 3 | `$1F408` | 87 | `$160` |
| 4 | `$1F568` | 159 | `$280` |
| 5 | `$1F7E8` | 104 | `$1A4` |
| 6 | `$1F98C` | 144 | `$244` |

**Every list abuts the next**, which is the check that makes the
counts worth printing: each start plus its own byte extent lands
exactly on the following start, so no list has an orphan entry and
none runs long. The counts exclude the terminator, which is an entry
of its own (`FF FF FF` then a pad), so level 1 occupies 60 records.
`$1EF32` is the next thing after the directory and belongs to
`sis_partoffs`, which is what bounds the directory at six rather than
an assumption about levels.

These are generated rather than read at runtime:
`tools/romdata.py` emits `atari-assets/romdata_respawn.h` and
verifies each list by re-encoding it to bytes and comparing against
the image, so the table above is checkable without Ghidra.

**`attr` is a group key, not an attribute.** `sis_rnear` matches a
point's `attr` against the candidate record's respawn group, so it
selects WHICH points a given record may use. Level 1 is mostly 0 with
a run of 6 and a tail of 4.

**The points are x/y mirror pairs, loosely.** Level 1 opens
`(0A,16)`, `(16,0A)`, `(0C,1C)`, `(1C,0C)`, `(18,23)`, `(23,18)`, and
the pattern holds for much of the list, but it is not a rule: `(25,2F)`
sits four entries away from `(2F,25)`. Reflection across the course
diagonal is a fair description of the SET and not of the order, so do
not index a list expecting `i^1` to be a partner.

### Where the six region-crossing lists are

`$1EB16` holds six longs, the same directory shape as the spawn points,
and what they point at is how the game knows a marble has left one part
of a course for another. `$1365C` walks the list for the current level
on every tile change and writes the record's region byte from it.

| level | list | lines | bytes |
|---|---|---|---|
| 1 | `$239B8` | 10 | `$42` |
| 2 | `$239FA` | 16 | `$66` |
| 3 | `$23A60` | 15 | `$60` |
| 4 | `$23AC0` | 22 | `$8A` |
| 5 | `$23B4A` | 12 | `$4E` |
| 6 | `$23B98` | 17 | `$6C` |

**Every list abuts the next**, by the same check the spawn points get:
each start plus its own extent lands exactly on the following start, and
the last ends at `$23C04`. The counts exclude the terminator, which is a
record of its own, so the six lists occupy 98 records and 588 bytes for
92 live lines. (`romdata.py --check` reports 600 for this table: these
588 plus the twelve bytes of the two velocity tables below, which it
transcribes in the same pass.)

The directory and those two tables end at `$1EB3A`, which is where
`sis_pf_rowbase` begins, 119 entries of it. `src/heightfield.c` names
that address from the other side: the painter and the height walker both
reach the terrain store through that row table.

A record is six bytes:

```c
struct sis_crossing {
    int8_t x, y, limit;     /* the line */
    uint8_t below, above;   /* the region each side of it */
    uint8_t pad;            /* always zero */
};
```

**A NEGATIVE COORDINATE SELECTS THE AXIS, and its magnitude is where the
line starts.** `$1365C` tests `x` for sign first: negative means the line
runs along x, and the walk steps `at` from `-x` to `limit` with `y` held;
otherwise it runs along y, from `y` to `limit` with `x` held. Either way
a negative value is negated before use, so the sign is a flag and the
magnitude is a coordinate. `limit` bounds the span inclusively.

**`below` and `above` are the regions, and `$FF` in both is the
terminator.** The walk fires when the PREVIOUS tile was on the line and
the current one is not, and then picks `below` or `above` by comparing
the current tile against the held coordinate. A region of `$FF` means
the marble has left the course.

These are generated rather than read at runtime: `tools/romdata.py`
emits `atari-assets/romdata_crossing.h` and checks the extents, that
every sixth byte is zero, and that each list ends where the next
begins, so the table above is checkable without Ghidra.

### What leaving the course costs, per level

The two six-byte tables at `$1EB2E` and `$1EB34` **abut**, the same
shape as the staging words, and `$1365C` indexes each by the level word
when a crossing hands a marble the region `$FF`:

| table | into | level 1-6 |
|---|---|---|
| `$1EB2E` | `vel_x` | 2, 0, 0, 0, 0, 1 |
| `$1EB34` | `vel_y` | 0, 2, 2, 2, 2, 0 |

The byte goes into the velocity's HIGH word, so it is a whole tile per
tick: a marble that falls off level 1 drifts two tiles a tick in x,
levels 2 through 5 send it two in y, and level 6 sends it one in x.
Read as twelve bytes they would look level-selected rather than
level-sized, which is the trap the staging words already document.

**Level 1 has an exception that is not in either table.** A marble
leaving from the region it HELD being 3 or 4 gets zero in both axes
instead, falling straight down; the region tested is the saved one, not
the one the walk just wrote.

## The header

Offsets below are from the header base. The "from" column cites the
instruction that reads the field, which is what makes the entry a fact
rather than a reading of the bytes; the "level 1" column is that
header's own value, included because a constant we understand is worth
writing down.

TWO LEVELS RATHER THAN ONE, because a single header cannot tell a
field from a coincidence. Level 1's `+$18` and `+$24` are both `$A0`,
which reads like one number used twice until level 5 shows `$EE`
against `$3D6`.

LEVEL 5 IS THE ONE TO COMPARE AGAINST, and not by accident: it is the
race the marble travels UPWARD where the other five go downward, so it
is where a field that encodes direction or extent is most likely to
differ from level 1. It is also the only level the playfield writer
branches on.

| off | width | level 1 | level 5 | from | what |
|---|---|---|---|---|---|
| `+$00` | long | `$0819B4` | `$0812AA` | `$1AA4A` | a pointer TO a pointer: the tile-class key table |
| `+$04` | long | `$08079C` | `$081C30` | `$16F98` | a level-ROM-start pointer the playfield writer walks |
| `+$08` | long | `$02C1EA` | `$02E28A` | `$1A462` | a BITSTREAM, one bit per strip, sixteen to a word |
| `+$0C` | long | `$02C26E` | `$02E32A` | `$18FD2` | the run-length reference stream, expanded by `$18FD0` |
| `+$10` | word | `$C0F0` | `$C114` | `$16F44`, `$13F2C` | the level's ORIGIN, signed, copied to the camera total |
| `+$12` | word | `$0168` | `$0380` | `$16F5A`, `$16FB8` | added to the origin on LEVEL 5 only - the upward race's displacement |
| `+$14` | 2 words | `$1111 $1012` | `$7D7C $7B7E` | `$259EE` | the marbles' START TILES, one word per player |
| `+$18` | word | `$A0` | `$EE` | `$1A4AA`, `$17806` | the level's HEIGHT in rows, and one reference word per row |
| `+$1A` | word | `$42` | `$6E` | `$1A45A` | the STRIP count - one painter call each |
| `+$1C` | long | `$02BFD2` | `$02DF1A` | `$1A4D0` | a table of 8-byte strip records, `+$1A` of them |
| `+$20` | long | `$02BFA2` | `$02DEDE` | `$1AE44` | a table of stream pointers, indexed by a strip's `top & $1F` |
| `+$24` | word | `$A0` | `$3D6` | `$1A470` | a count, doubled and added to the search-table pointer |
| `+$26` | long | `$081874` | `$08087E` | `$16F34` | the search table's BASE, copied to the search-table pointer (`$40065A`) |
| `+$2A` | long | `$080832` | `$081DCE` | `$16F9E` | a level-ROM-start pointer the playfield writer adds to |
| `+$2E` | long | `$02C27C` | `$02E358` | - | first of a run of in-blob pointers, stride PER LEVEL |

A comment in the port that preceded this settled which fields are
pointers, in those words: "+$08, +$0C, +$1C and +$20 are in-blob, +$00 and +$26 are
bank-window" - in-blob meaning inside the cartridge image the
relocator rewrites, and the other two outside it. That list is this
table's second source and it agrees with it, `+$26` included, which
the first draft of this document had refused to slice at all.

`+$04` is absent from that list and IS read, at `$16F98` - so the list
is the fields the port reads THROUGH `sis_lvlrec`'s relocation, not
every field with a reader.

### The run at `+$2E`, and why its stride is not a fact

Four consecutive in-blob longs follow `+$2A` in both headers, but the
spacing differs: level 1 steps `$14` - `$02C27C`, `$02C290`,
`$02C2A4`, `$02C2B8` - and level 5 steps `$1E` - `$02E358`,
`$02E376`, `$02E394`, `$02E3B2`.

A fixed-stride table cannot have two strides, so one of three things
is true and nothing read so far separates them: the entries point at
variable-length data and the spacing is incidental, the stride is
itself a field, or the run is not a table at all. The first draft of
this document asserted `$14` off level 1 alone, which is exactly the
error a second header catches.

### The playfield writer, and the header fields it closes

The playfield writer (`$16F6C`) closes `+$04`, `+$12` and `+$2A`, and
it also explains the two staging words the level entry sets. It hands
staging word B to one dispatch (`$2FFB8`) and staging word A to another
(`$2FF40`) - the pair the level entry clears and sets - then loads
`#$A00006`, six into the playfield at `$A00000`, and walks `+$04` and
`+$2A` against it, stepping `$80` at a time AWAY from `$A00000` and
wrapping back by `$2000` once it passes `$A01FFF`. Only the `+$12`
path below steps backward, and only by the one row it adds.
WHAT THE TWO DISPATCHES DO WITH THEIR WORD IS NOT KNOWN; this document
can say which word reaches which, and no more.

`+$12` is read only on a path gated by the level word being 4, so
**level 5 alone** - and that gate is not an arbitrary special case.
Level 5 is the race the marble travels UPWARD; every other race runs
downward. So the one level-specific branch in the playfield writer is
the one level whose traversal is inverted, which is the reading to
start from rather than treating `== 4` as a magic number.

One reader inside the writer (`$16FB8`) takes it as `(v >> 3) - 1`,
which is 111 against a strip count of 110 - suggestive, and NOT
asserted: no instruction read so far ties the two together. The section
below has what the field IS; this one is only about why the gate
exists.

The level word is ZERO-BASED, which is what makes `== 4` the fifth
race: `$1A236` starts a run with `clr.w ($400394)`, and the directory
indexes from there.

### `+$10` and `+$12`: the origin, and the upward race's addend

The level stage routine (`$16EC6`) ends by setting the **camera total**
from them, and the two are the same kind of thing:

```c
at_put32(0x40097Cu, (int32_t)(int16_t)hdr->origin);      /* $16F4A */
if (at_s16(SIS_TILT_STATE_ADDR) == 4)                    /* level 5 */
    at_put32(0x40097Cu,
             at_s32(0x40097Cu) + (int32_t)(int16_t)hdr->origin_up);
```

`+$10` is SIGNED and large and negative - `$C0F0` is -16144, `$C114` is
-16108. The camera total is the long at `$40097C`, `.total` in
the preceding port, whose comment already said "from lvlrec+$10"; its
low word is the `height_ref` the projection adds.

**Five sites read `+$10` back the same way**: `$134A8`, `$13F2C`,
`$144F8`, `$1450F` and the write at `$16F44`, each doing
`total - origin` and shifting right 3 or 4. So the field is the
reference point every position is measured from, and the difference is
what the game actually works in.

Which makes `+$12` legible too. For five races the difference is
exactly ZERO, because the total is just `+$10`. For level 5 it is
`+$12`, so `(total - origin) >> 3` is 112 there and nothing anywhere
else - the upward race starts displaced, and `+$12` is that
displacement. One field, one level, one reason.

### `+$14`: where the marbles start

Two words, and `sis_setup` (`$259B4`) indexes them by the SLOT:

```c
u1 = setup_u16(mem, pos_base + 0x14u + (uint32_t)s * 2u);   /* $259EE */
slot[0x0C] = ((u1 >> 8) & 0xFF) * 0x80000 + 0x40000;        /* X */
slot[0x10] = ( u1       & 0xFF) * 0x80000 + 0x40000;        /* Y */
```

A word per player - X in the high byte, Y in the low, each scaled by
`$80000` with `$40000` added, which is the tile-center bias the spawn
points use in their own form. The loop bound is the player count at
`$400396`, so **the table is two words because the game is two
players**, which is why the field is four bytes and not some other
size.

The starts, as tiles:

| level | player 1 | player 2 |
|---|---|---|
| 1 | (17, 17) | (16, 18) |
| 5 | (125, 124) | (123, 126) |

Adjacent in both, which is the check that the byte order is the right
way round: swapping X and Y would put the two marbles the same
distance apart, but reading the words as one long would not.

The ROM spells the high-byte extract as `asr.w #8` with a count of 0 -
the 68000 encodes a shift of 8 as 0 - which is worth knowing before
mistaking it for `asr.w #1` in a hand decode.

**THERE IS NO START HEIGHT IN THE HEADER.** The two lines after the
pair above publish the slot and then take its Z from the terrain:

```c
sis_rbab2((const struct sis_rec_head *)pu);
g = sis_rground(0);
setup_put32(pu, 0x14, (uint32_t)g);      /* $259B4's Z */
```

So a level says WHERE on the lattice a marble starts and the height
field says how high that is - which is why `+$14` is two words and not
three, and why a start tile over a hole would drop the marble rather
than being rejected.

### `+$00`: the tile-class key table, two loads deep

The classifier reads the level-header pointer (`$1AA44`), then the long
that one points at (`$1AA4A`), so the pair is three dereferences:

```c
base = SIS_AT(rd_be32(SIS_AT(rd_be32(SIS_AT(t->keyptr)))));
```

`keyptr` is `sis_lvlrec`, so that is the cell, then the header's
`+$00`, then the long AT `$0819B4` - the table's own address. The
field is a pointer to a pointer, which is why `memmap.py` records the
cell being spelled `.lvlrec` in one context and `.keyptr` in another.

What the table classifies is a tile by its FOUR CORNER HEIGHTS.
`tclass_general` (`$1AB7C`) rebases each non-zero corner by
`128 - ref`, packs them two to a word, and scans for the result:

```c
key  = (uint32_t)(uint16_t)(((uint16_t)v1 << 8) + (uint16_t)v2) << 16;
key |= (uint32_t)(uint16_t)(((uint16_t)v3 << 8) + (uint16_t)v0);
```

Note the corner ORDER - `v1:v2` into the high word and `v3:v0` over
the low one, which `$1AB9A` does as a swap rather than in sequence.

The scan is a flat array of longs, terminated by `$FFFFFFFF`, and it
reads each long twice over two iterations: once as the terminator test
and once, a step later, as the key comparison. The answer is **the
matching long's byte displacement from the base**, not a value the
table holds - so the table IS the classification, by position.

### `+$0C`: the reference stream, and its encoding

The reference expander (`$18FD0`) is fifteen instructions and the whole
encoding is in them:

```c
/* expand the header's +$0C stream into sis_refs. */
const uint8_t *in = SIS_AT(at_u32(at_u32(SIS_LVLREC_ADDR) + 0x0Cu));
uint8_t *out = SIS_AT(SIS_REFS_ADDR);
uint16_t count;

while ((count = rd_be16(in)) != 0) {
    uint16_t value = rd_be16(in + 2);
    uint16_t i;

    in += 4;
    for (i = 0; i < count; i++) {
        wr_be16(out, value);
        out += 2;
    }
}
```

So the stream is **word pairs of (count, value)**, each emitting
`count` copies of `value` as words into `sis_refs` at `$400478`, and a
count word of **0** terminates it. Nothing else: no escape codes, no
literal runs, no back-references.

The destination is a flat word array, so the expanded size is the sum
of the counts - which is where the 160 below comes from and why that
number can be read two ways.

## The strip record

The 8-byte record at `+$1C` is what the painter is handed, and the
strip painter (`sis_1ad54`, `$1AD54`) takes it apart into six fields,
four of which are BYTES inside the four words:

| off | width | what |
|---|---|---|
| `+0` | byte | `col0`, signed - the column the strip starts at |
| `+1` | byte | `row0` - the row it starts at |
| `+2` | byte | `cspan`, signed - column extent |
| `+3` | byte | `rspan` - row extent |
| `+4` | word | `base` - carries flag bits as well as a value |
| `+6` | byte | `top`, signed - bit 7 is a flag, low 5 bits SELECT A STREAM |
| `+7` | byte | with `+6` as a word: `& 7` is a direction, `& 8` a negate |

`colN` is `(col0 - 1) + cspan` and `rowN` is `(row0 - 1) + rspan`, so
the spans are inclusive counts rather than offsets. The flags are
assembled from four places: `col0`'s parity, bit 2 of the two spans
added (`$1ADB8`), bit 1 of `base` bringing `$10` and its bits 2 and 3
(`$1ADF2`), and bit 7 of `top`.

Level 1's first records read `13 07 07 07 40 0C 41 0C`,
`0D 0D 07 07 40 0C C1 0C`, `07 13 07 07 40 0C 41 0C` - so `col0` and
`row0` are `(19,7)`, `(13,13)`, `(7,19)`, which sum to `$1A` in all
three. The next four sum to `$20`, the one after to `$26`. Constant
sums are a diagonal and the step between groups is 6, which is the
shape an isometric field gives. `cspan` and `rspan` are 7 throughout
these, and `w3`'s high bit alternates - `$41` against `$C1`.

### `+$20`: the stream table, and what the streams are

`top`'s low five bits index the `+$20` table, two dereferences deep:

```c
/* the strip painter ($1AD54): the stream this strip paints from. */
stream = at_u32(at_u32(at_u32(SIS_LVLREC_ADDR) + 0x20u)
                + (uint32_t)(top & 0x1Fu) * 4u);
```

`$1AE44` is the outer addition, and it adds the long at `+$20` to a
register ALREADY HOLDING the scaled index - so the shape is
`tab + idx * 4`, not `base + bias`, and `+$20` is the table's
ADDRESS. (This one keeps its mnemonic, `adda.l (0x20,A1),A0`, because
the mistake it records is specifically that instruction read without
its other operand. Everywhere else this document uses C.)

The table has **12 longs** for level 1, which is what the gap to that
level's strip records allows - `$30` bytes between the two, with the
stream table first. `top & $1F` would reach 32, so **the mask is wider
than the data**, and what a strip with a `top` above 11 would select is
not known: no level read so far has one.

**Every entry points into `$08xxxx`** - `$081FB0`, `$081F00`,
`$081F92`, `$081F2A`, `$081FAB`, `$080029`, `$080004`, `$080004`,
`$081F24`, `$080004`, `$081FB2`, `$080050`. That is the **LEVEL ROM
START REGION** - the ROM at `$080000`, outside the cartridge window and
addressed like any other ROM. The hardware and the emulator deal with
that region, and nothing in our code has to. Header `+$00` and `+$04`
point there too. The rest of this document calls it by that name.

## There are no pixels in the level data

Worth stating plainly, because it is the first thing a reader expects
of a level format and this one does not have it. A level says what the
terrain IS; the sprites and tiles it draws with live elsewhere and are
selected by class.

What a level carries is a HEIGHT FIELD. The chain is:

1. the header names strips (`+$1C`) and streams (`+$20`)
2. a strip's `top & $1F` picks a stream out of the level ROM start
   region
3. the stream is signed bytes, one per cell, biased by the strip's
   `base` and negated on `w3 & 8`, restarting at `$80`
4. each byte lands in one or more of a cell's four CORNER words
5. the key table at `+$00` classifies a cell by those four corners and
   answers with a displacement
6. the displacement is written over the cell's own first word and
   packed into the playfield, where the hardware draws a predrawn tile

That displacement is a tile class. **The pixels are in the tile
graphics**, which the playfield hardware draws and which this format
never touches - so no amount of reading the level data will produce an
image, and looking for an encoding in it is looking for the wrong
thing.

So the division is: the cartridge carries the level's GEOMETRY - rows,
strips, spans, corner heights - the level ROM start region carries the
height STREAMS those strips tile from, and neither holds a pixel.

### Where the classification goes

A tile class becomes a drawn tile with no further software stage: the
chain ends inside code already in this tree.

The band loop (`$1A5FE`) calls the playfield packer (`sis_1a9cc`) once
per PAIR of rows, handing it the band's cell block and a playfield
offset out of the row table:

```c
sis_1a9cc(b->playfield + off, b->cells + (uint32_t)i * 0x160u);
```

`$160` is 352 bytes, the 44 cells of two rows at 8 bytes each. The
packer reads eight words at a stride of 8, so what it takes is each
cell's FIRST word: the one the cell classifier (`sis_1aa38`) wrote its
answer over, since that routine classifies twenty-two groups of four
corner values per row and writes each answer back over the group's
first word. It writes 54 bytes for those 44 cells.

THE CLASSIFIER'S `code` IS NOT WHAT GETS STORED, which is the
difference between one table and two and is worth stating outright -
the tile budget rests on which. Its last line settles it:

```c
wr_be16(at - 8, (uint16_t)sis_1abd4((int32_t)code));   /* $1AB70 */
```

The `code` is the KEY to a search, and the table search
(`sis_1abd4`)'s answer - a word INDEX into a sorted table - is what
lands in the cell and then in the playfield.

That search closes `+$24` and `+$26` as well. It takes its bounds from
two pointer cells, the search table's FIRST and LAST entry addresses
(`$40065A` and `$40065E`), and the level stage routine fills the first
from the header's `+$26` while `+$24` counts the entries. So the chain
has two tables and not one:

| step | from | to |
|---|---|---|
| classify | four corner heights, `ref`, parity | a `code` |
| search | `code` in the `+$26` table | a word index |
| pack | the index, eight cells at a time | the playfield |

The `code` is reached by several paths, only one of which touches the
key table at `+$00`, so a tile's identity is NOT a position in that
table. It is a position in the per-level `+$26` table, which is what
"the search table" has meant all along.

**A PLAYFIELD ENTRY IS TEN BITS, AND THAT IS NOW MEASURED RATHER THAN
INFERRED.** 54 bytes for 44 cells gives the number by arithmetic, which
is not the same as reading it off an instruction. The height walker
(`$1CABA`, in `src/heightfield.c`) reads an entry back, and it does so
through a precomputed extract of a byte offset and a shift per column.
Taking the field's bit position relative to the row base,
`(offset - 2) * 8 + 21 - shift`, comes out as 0, 10, 20, 30 and on:
exactly ten bits a column. The `$7FE` mask keeps those ten doubled,
which is why the class table it indexes has 1024 entries, one per tile
code. Verified live as well as in the listing: at frame 600 the walker's
base register holds `$A00D70`, which is row 53's base `$D4E` plus the
column's offset `$24` less 2.

The classifier's band codes carry corner flags at `$1000` through
`$8000`, well above ten bits, and that is no contradiction once the
search sits in between: the wide code is the search KEY and the narrow
index is the stored value. What a band code means is worked out under
"What a class word is worth" below; whether distinct codes can search
to the same index is still open. Anyone sizing a
tile budget needs the `+$26` table read first, but the budget's ceiling
is now a measurement: 1024 codes.

### What the `+$26` search table holds, for level 1

**160 words.** The header's `+$24` says so outright, and the staged
bounds say it again independently: at frame 400 `$40065A` and
`$40065E` hold `$081874` and `$0819B2`, the FIRST and LAST entry
addresses, and `($0819B2 - $081874) / 2 + 1` is 160.

`$08xxxx` is slapstic-banked and reads unmapped once the level is
built, so the table comes from the decoded image rather than live.
**Bank 0, and only bank 0, reads as 160 strictly ascending words.**
That is what picks the bank rather than an assumption about which one
is selected: the search compares unsigned on a sorted table, so no
other bank can be it.

The entries fall into four groups, and the groups say what a code is:

| group | entries | what they are |
|---|---|---|
| `$0000` | 1 | the all-void cell, whose code is corner 0 |
| `$0004`-`$0048`, stride 4 | 18 | `tclass_general`'s byte offsets |
| `$0800`-`$0810`, stride 2 | 9 | `sis_rlinks` indices, taken at `$1AA80` |
| `$1xxx`-`$Fxxx` | 132 | band codes, grouped by corner flag |

The 19 flagless entries are not a coincidence of stride. The level's
`+$00` key table is **19 longs and a `$FFFFFFFF`**, and
`tclass_general` answers a BYTE OFFSET into it. Entry 0 is never
compared against a key, so the reachable offsets are `$0004` through
`$0048`; `$0000` arrives by the other road, an all-zero cell whose
code is corner 0. Nineteen entries, nineteen codes, both ends
accounted for.

**`$5000` AND `$A000` ARE ABSENT, AND THEY ARE THE OPPOSITE PAIRS.**
The corner flags are `$1000` for `+$2`, `$2000` for `+$4`, `$4000`
for `+$6` and `$8000` for `+$0`, so `$5000` is west with east and
`$A000` is north with south. Every other combination of the four is
present. A rim cell holding only two opposite corners has no stamp in
this level's vocabulary at all, which is the same fact the editor's
`every_rim_cell_of_the_practice_race_has_two_adjacent_corners`
measured from the painted field, arrived at from the other direction.

### The search table is the level's own derived stamp library

Classifying the captured height field cell by cell and collecting the
distinct codes answers **152, of which 151 are in the table**. Every
input is read rather than assumed: `ref` from the `+$0C` run-length
stream, which expands to 5 rows of `$0080`, 125 of `$4000` and 30 of
`$0080`, so the `$4000` block is exactly the painted rows 5 through
129; `sis_difftab` from `$1EC28`; the key table from `+$00`.

The one code that is not in the table, `$7FC0`, comes from exactly
twelve cells in rows 11 through 16. The nine table entries the field
never needs are exactly `$0800` through `$0810`. **They are the same
twelve cells**: the capture excludes the patch passes `$1ABC4` and
`$1A658`, so corner `+$0` is still zero where the finished level holds
a literal tile code. 151 shared plus those 9 is 160, with nothing left
over on either side.

So the search table is not a vocabulary fixed ahead of the geometry:
it is the sorted set of codes the level's own cells require, which is
what the GDC postmortem's "derive required library of stamps" step
produced. It can be computed from a height field rather than read.

**`marble_program.bin` MAPS 1:1 AND `program.bin` DOES NOT.** The
latter carries `sis_difftab` at file offset `$EC28`, a whole `$10000`
below its address. Reading the difference table there answers band
indices wrong by three bands that look entirely plausible: it put 20
codes outside the table instead of 1, every one of them a well formed
band code with correct corner flags. Assert an image's mapping against
a live read before trusting an offset into it.

### The stream is signed height bytes, and it LOOPS

The streams `+$20` names are not pixels. `paint_cell` in
is the decoder and it takes **one signed byte per cell
visited**:

```c
v = (int16_t)(int8_t)*SIS_AT(c->cur);
if (c->neg != 0)
    v = (int16_t)(-v);
v = (int16_t)(c->base + (uint16_t)v);
...
c->cur++;
if ((int8_t)*SIS_AT(c->cur) == -128)
    c->cur = c->stream;
```

So a byte is a height, negated when the strip record's `w3 & 8` is
set and biased by its `base` word. `$80` is a **restart**, not a
terminator: reaching it rewinds `cur` to the stream's head, so a
short stream tiles across a long strip and the pattern repeats.

The cursor advances once per cell VISITED whether or not the cell
lands in range, which is the reason its bounds
test cannot be hoisted into the caller: the routine owns the stream
position.

### A cell is four corner heights

The height goes into a cell of **8 bytes - four words - and the words
are the four CORNERS**:

| word | corner |
|---|---|
| `+0` | `(colN, rowN)` |
| `+2` | `(colN, row0)` |
| `+4` | `(col0, row0)` |
| `+6` | `(col0, rowN)` |

`paint_cell` picks which to write from where the cell sits in the
strip. An interior cell gets all four; a cell on one edge gets the two
corners that lie on it; a cell at a corner of the strip gets one. That
is how overlapping strips build a continuous field without fighting -
each strip writes only the corners it owns and the neighbour writes
the rest.

Which also closes the loop with `+$00`: the key table classifies a
tile BY its four corner heights, and this is what puts them there.

### At runtime the game holds four of them, in a ring

The level blob's cells are the whole course. What the physics reads is
`sis_heightgrid` at `$401C28`, sixteen words that the height walker
(`$1CABA`) refills around whichever tile a record stands on: **four
groups of four corners, which is four CELLS of the lattice above**.

The walker writes them in the order **0, 2, 1, 3**, not in address
order. Its step table carries `d_out` values of 8, -16 and 8 bytes, so
the cursor goes forward one group, back two, forward one; `romdata.py`
carries those three numbers as `GRIDSTEP_EXPECT`.

**THE FOUR CELLS ARE A 2 BY 2 BLOCK, and the reader proves it
independently of the writer.** `$1C676` handles four edges, and each one
reads four corners: a pair from one group and a pair from another.

| edge | groups | that group's pair | the other's |
|---|---|---|---|
| 0 | 0 and 3 | `+$2C`, `+$2E` | `+$42`, `+$40` |
| 1 | 0 and 1 | `+$2C`, `+$2A` | `+$36`, `+$30` |
| 2 | 2 and 1 | `+$38`, `+$3A` | `+$36`, `+$34` |
| 3 | 2 and 3 | `+$38`, `+$3E` | `+$42`, `+$44` |

**EACH EDGE IS ONE BOUNDARY SEEN FROM BOTH SIDES, which is why the
comparisons are WITHIN a pair and not across.** Take edge 0: by the
corner table above, group 0's `+$2C` and `+$2E` are its `(col0, row0)`
and `(col0, rowN)`, while group 3's `+$40` and `+$42` are its
`(colN, rowN)` and `(colN, row0)`. Those are the same two lattice points,
reached from the cell on either side. So the gate, `e2c != e2e ||
e42 != e40`, asks whether that boundary is sloped as either cell
records it, and the arm test, `e2c < e2e || e42 < e40`, asks which way.
The tie test is the one comparison that does cross, `e40 == e2e`,
putting one corner from each side against the other; what it means has
not been read, only what it does.

The pairings are 0-1, 1-2, 2-3 and 3-0: a **ring**, every group adjacent
to exactly two others. Four cells in a cycle is a 2 by 2 block and
nothing else, so the four edges are that block's four internal
boundaries. This is worth deriving rather than assuming, because the
length is also spelled `2 * 2 * 4 * sizeof(uint16_t)` in a compile-time
assert, and per `AGENTS.md` such an assert restates a `#define` and
proves nothing. The ring comes from the instructions.

`$1C676` then runs eight peak tests, two per group: whether that cell's
corner `+0` is strictly above its other three, and whether corner `+4`
is. Each lights a bit in the support mask at `$40066A`, low nibble for
the first four and high nibble for the second, and publishes that corner
as a candidate height. `$160F6` picks among the eight afterward.

### The grid is 22 wide, and the band proves it

The cell address is built isometrically:

```c
sum = (int32_t)x + (int32_t)y - (int32_t)c->origin;   /* the row */
r   = (c->skew - x) + (int16_t)((int16_t)sum >> 1);   /* the column */
if (r >= 0 && r < 22 - (sum & 1))
    at = c->cells + (r + sum * 22) * 8;
```

`sum` is the diagonal the painter was handed as `top + $15`, `r` the
cross axis from `(top >> 1) + $15`, and a row holds **22 columns, or
21 on an odd `sum`** - the parity narrowing that an isometric lattice
needs.

The arithmetic closes against something already known. A band is `$18`
= 24 rows; 24 rows of 22 cells is 528 cells; 528 cells of 8 bytes is
4224 bytes, which is **`$420` longs** - exactly the count the band
clear (`$1A4C4`) zeroes at the top of every band. Three numbers derived
separately, one answer.

### The staging byte is per level, and that is as far as it goes

The band setup (`$1A4D6`) reads a signed byte from the staging table
(`$24994`), indexed by the level word, and passes it to the staging
dispatch (`$2FFB8`).

**WHAT THAT DISPATCH DOES IS NOT KNOWN.** The preceding port recorded that
the level stage routine, the band setup and the strip painter all stage
through it and through `$2FF28`, that `sis_stage_access` only WITNESSES
the call, and that the performing step is "a dispatch, not a model". So
the byte is an argument to a routine nobody has read, and the honest
statement is that this table is per level and selects something. It is
NOT a selector into the level ROM start region; the call tree rules
that out.

The six bytes are `02 02 01 02 00 00`: three distinct values across
the six races, two races sharing each. The port reads them through
`(int8_t)`, which these values do not exercise.

## Where the painted level actually lives, read from a running board

**THE TILEMAP AND THE TERRAIN STORE SHARE THE SAME RAM, A ROW AT A
TIME.** `tools/memmap.py` reaches this from the row table's two
strides; a dump of `$A00400` to `$A004FF` at attract frame 400, with
race 1 painted, shows it laid out. Each `$80` row of playfield RAM,
which is 64 words to the hardware, reads:

| Words | Bytes | Holds |
| --- | --- | --- |
| 0 to 1 | `+$00` to `+$03` | the last 4 bytes of the PREVIOUS pair's packed block |
| 2 | `+$04` to `+$05` | a zero word |
| 3 to 38 | `+$06` to `+$4D` | 36 hardware tilemap words |
| 39 to 63 | `+$4E` to `+$7F` | the first 50 bytes of THIS pair's packed block |

So a pair's 54 packed bytes begin at `+$4E` and run over the row
boundary into the next row's `+$00`, which is why the row table's
entry for pair N is `$4E + N * $80` and why `$1A9CC` emits `$36`. At
pair 8 that base is `$44E`, and `$44E + 54 = $484`, exactly where the
next row's zero word sits. Pair 9's `$4CE` lands the same way.

A tilemap word there is `00 62`, `00 44`, `00 45`: a PROM row of 0 and
the code in the low byte. The packed bytes next to them are nothing of
the kind (`26 89 92 64 9A 26 C9`), which is the quickest way to tell
the two apart in a dump.

**THIS IS WHY `$1CABA` READS TEN BITS AT A BIT OFFSET.** It is not
decoding the hardware's tile words at all. The game keeps its own
terrain in the 28 columns of each row the display does not reach, and
asks THAT when it wants a height. The two encodings are neighbors in
one RAM, not one encoding read two ways, and a reader that masks a
tilemap word for ten bits of terrain gets a tile code.

What is NOT settled here: whether the 36 tile columns are the whole of
a course's width or a scrolled window of it. 36 columns is 288 pixels
against a 336 pixel display and the 352 the cell geometry predicts, so
at least one of those three is a window rather than an extent. Two
rows agreeing says the LAYOUT is regular; it says nothing about the
extent.

### A block is a row PAIR, and the editor reproduces it

54 bytes is 432 bits, which holds 43 complete ten-bit fields with two
bits spare. **43 is 22 + 21**: an even row's cells and an odd row's.
The lattice's own shape is what makes that the right reading rather
than an arithmetic coincidence, and it is why `$1A9CC` takes `$160`
of source records, 44 cells at 8 bytes, to emit one block.

Field `k` is bits `[10k, 10k + 10)` from the top bit of byte 0. The
last field therefore begins at bit 420, which is byte 52's bit 4, and
the two spare bits are at the END of the block.

The row table runs in two bands. Pairs 0 to 62 step `$80` from `$4E`,
so pair 62's block is `$A01F4E` to `$A01F84`, inside the playfield.
**Pair 63 is `$A02400`, not `$A01FCE`**: the table leaves for the
unscanned motion-object banks and changes to a `$36` stride, packing
blocks back to back. Carrying the `$80` arithmetic across that
boundary reads somebody else's bytes and answers a height anyway.

**THE EDITOR'S DERIVATION AGREES WITH THE BOARD.** Race 1 was traced
by hand into `level-editor/levels/practice-race.level` and then run
through the classifier and the search; the board's own stored indices
were read out of a running machine at attract frame 400. Five pairs
spanning the course and both bands of the row table:

| Pair | Rows | Block | Fields agreed |
| --- | --- | --- | --- |
| 3 | 6, 7 | `$A001CE` | 43 of 43 |
| 8 | 16, 17 | `$A0044E` | 42 of 43 |
| 30 | 60, 61 | `$A00F4E` | 43 of 43 |
| 60 | 120, 121 | `$A01E4E` | 43 of 43 |
| 63 | 126, 127 | `$A02400` | 43 of 43 |

214 of 215, and the one disagreement is the known patch cell: at row
16 column 11 the board stored index 27, which the search table turns
back into `$0810`. That is one of the nine entries the editor reports
as "in the table and never needed", and `$7FC0` is what the editor
derives there because a patch cell's `+$0` corner reads zero and the
classifier sees a rim. So the nine unused entries and the twelve
missing cells are the same fact from two directions, and 151 shared
plus 9 unused is the table's 160 with nothing unexplained.

Re-run it with `level-editor stamps <level> --pair N`, which prints
the block's address, and `--block` with the bytes read from there.

## The layout as C

Everything above, collected. **These are a DESCRIPTION and not usable
declarations**, and the distinction matters enough to put before them
rather than after:

- the fields are **big-endian**, so on a little-endian host a cast
  reads every multi-byte field backwards. The port never casts; it
  reads each field through `rd_be16`, `rd_be32`, `at_u16`, `at_u32`,
  which is why the preceding port said `rd_be16(h + 2)` where this says
  `cspan`.
- the ROM has no padding rules to honour, so a compiler is free to
  insert what the data does not have.
- `sis_level_header` is OPEN at the end: the run of pointers from
  `+$2E` has a per-level stride, so it cannot be an array of anything.

With that said, the shape:

```c
/* THE DIRECTORY IS AN ARRAY OF POINTERS TO THE LEVEL STRUCT, and in
 * the original source it was almost certainly written as one:
 *
 *     struct sis_level_header *levels[6];
 *
 * Six entries, one per race, each the address of that race's header.
 * It is spelled as longs here only because the port reads it through
 * at_u32 rather than casting - see the big-endian note above. Found
 * at $2BE00. */
typedef uint32_t sis_level_dir[6];

/* The header a directory entry points at. Offsets verified against
 * the instruction that reads each field; see the table above. */
struct sis_level_header {
    uint32_t keytab_ptr;   /* +$00 -> a long -> the tile-class table */
    uint32_t pf_src;       /* +$04  level ROM start, the writer's     */
    uint32_t strip_bits;   /* +$08  one bit per strip, 16 to a word   */
    uint32_t ref_stream;   /* +$0C  (count,value) pairs, 0-terminated */
    int16_t  origin;       /* +$10  the origin -> the camera total,   */
                           /*       whose low word the projection adds*/
    int16_t  origin_up;    /* +$12  added to origin on LEVEL 5 only   */
    uint16_t start[2];     /* +$14  per player: X high, Y low byte    */
    uint16_t rows;         /* +$18  height, and the reference count   */
    uint16_t strips;       /* +$1A  painter calls per band            */
    uint32_t strip_recs;   /* +$1C -> strips * sis_level_strip        */
    uint32_t stream_tab;   /* +$20 -> longs, indexed by top & $1F     */
    uint16_t search_count; /* +$24  entries in the +$26 table         */
    uint32_t search_tab;   /* +$26  -> the search-table pointer;      */
                           /*       +$24 counts its entries           */
    uint32_t pf_c;         /* +$2A  level ROM start                   */
    /* +$2E: a run of in-blob pointers, stride PER LEVEL. Not an
     * array, not sized, and deliberately not declared. */
};

/* +$1C's entries. Eight bytes, and the four words are not four
 * fields - the first two each split into a pair of bytes. */
struct sis_level_strip {
    int8_t   col0;    /* +0 */
    uint8_t  row0;    /* +1 */
    int8_t   cspan;   /* +2  colN = (col0 - 1) + cspan */
    uint8_t  rspan;   /* +3  rowN = (row0 - 1) + rspan */
    uint16_t base;    /* +4  added to every height; bit 1 and bits
                       *     2-3 also become painter flags */
    int8_t   top;     /* +6  bit 7 is a flag; bits 0-4 pick a stream
                       *     out of the header's +$20 table */
    uint8_t  mode;    /* +7  & 7 a direction, & 8 negates the height */
};

/* THE SPAWN DIRECTORY, the same shape as the level directory: six
 * pointers, one per race, each to that race's spawn-point list. The
 * terminator is an ENTRY, not a byte - FF FF FF then a pad, so it
 * occupies a whole record. Found at $1EF1A.
 *
 * The point type is records.h's `sis_respawn_pt`: tile_x, tile_y, attr
 * and a pad, with the coordinates read as `index * 8 + 4`. A second
 * struct for these same four bytes lived in level.h as
 * `sis_spawn_point` and was removed; the two names are the same two
 * words in the other order, which is how it survived.
 *
 * BYTES, NOT LONGS. A 4-byte big-endian entry is a pointer on the
 * cartridge and an OFFSET on the host, where pointers are 8 bytes,
 * so a byte cursor read through rd_be32 is the only portable
 * spelling. This read `uint32_t [6]` here for a while against
 * level.h's `uint8_t [6][4]`. */
typedef uint8_t sis_spawn_dir[6][4];

/* What the painter fills, at sis_driverec: the level builder borrows
 * the whole record block while it paints, which docs/record-format.md
 * describes. 22 per row, 21 on an odd row, 24 rows to a band - which
 * is the $420 longs the band clear zeroes. */
struct sis_level_cell {
    uint16_t corner_cn_rn;  /* +0  (colN, rowN) */
    uint16_t corner_cn_r0;  /* +2  (colN, row0) */
    uint16_t corner_c0_r0;  /* +4  (col0, row0) */
    uint16_t corner_c0_rn;  /* +6  (col0, rowN) */
};
```

The two streams are not structs at all, which is worth saying in the
same place. The reference stream at `+$0C` is a sequence of word
pairs ended by a count of zero; the height streams the `+$20` table
names are a flat run of `int8_t` ended by `$80`, which RESTARTS rather
than terminates. Neither has a header or a length.

## Terrain that moves

Twelve of race 1's cells and twenty of race 2's are not painted ground.
The strip painter writes them like any other cell, and then a patch
list overwrites each one's word 0 with a small number that is an index
rather than a height. Those cells take their geometry from an array the
game rewrites while the level runs. That is how the practice race's
start ramp rises under a marble that has not moved, and how the
beginner race's bridge raises.

### The patch list, and where it comes from

`$1A550` runs once a band's strips are painted. It reads word pairs
from the same cursor that walked the strip bits, so the list is static
level-blob data and not anything computed:

- the first word is the cell's position within the band
- the second is the value to store
- `$FFFE` ends one band's list, `$FFFF` ends the band loop

The store lands on the cell's **word 0**, the `(colN, rowN)` corner.
The value is well under `$1000`, which is what takes the cell out of
classification: `sis_tclassify` reads "corner 0 non-zero and below
`$1000`" to mean the code IS corner 0, and stops there.

Two rewrites run after the painter and are not part of it: `$1ABC4`
and `$1A658`. A capture that credits their stores to the painter reads
patched cells back as ordinary terrain.

### The value is a link index

This is what the `$0800`-`$0810` group of the `+$26` search table is.
A patch value of `$0800 + 2k` names `sis_rlinks[k]`. `sis_height`
chases it: a class word with none of the top four bits set and bit
`$800` set is an index into that array, and the word found there is
read in its place. Race 1's nine entries are nine links, which is why
that group has exactly the stride and count it does.

`sis_rlinks` is at `$40076E`, 514 bytes. Race 1 uses links 0 through 8;
race 2 uses 0 through 11. Several cells share a link, which is what
makes a span move as one piece:

| link | race 2 cells (row, col) |
|---|---|
| 0 | 96,8 |
| 1 | 97,7 / 98,7 / 99,6 |
| 2 | 97,8 |
| 3 | 98,8 / 99,7 / 100,7 |
| 4 | 98,9 |
| 5 | 99,8 / 100,8 / 101,7 |
| 6 | 99,9 |
| 7 | 100,6 |
| 8 | 100,9 / 101,8 / 102,8 |
| 9 | 101,6 |
| 10 | 102,7 |
| 11 | 103,7 |

### The animator is `$1344C`

`$1344C` stores the words at `$13636`. It walks playfield rows in `$80`
steps and calls `$1A668`, so one routine moves the height field and
rewrites the tiles that draw it. **Both races use it**, with their own
words and their own cadence.

`sis_rlink_fill` at `$1D06A` also writes this array, from a flavor 6
drive record, and is NOT what drives race 2's bridge. Its seed table
`sis_rlinkseed` at `$1D370` and the four tables in `romdata_rlink.h`
belong to that other path. Simulating that fill produces a plausible
traveling wave which the hardware does not agree with, so READ THE
ARRAY rather than modeling the routine that might have filled it.

### The state table, measured

From `marblemadness-all-levels-highscore.phmi`, frames 2072 to 2096,
with a changed-write watch on `$40076E` for 24 bytes. Each state holds
four frames: the raise takes 24, the span stays up about 38, and the
fall replays these words backwards, for a cycle near 146 frames.

| state | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| rest | F040 | F040 | F040 | F040 | F040 | F040 | F040 | F040 | F040 | 0000 | 0000 | 0000 |
| 0 | EFC8 | F048 | 6FC8 | F048 | 6FC8 | F048 | 6FC8 | 9A48 | F048 | 9A48 | 9A48 | 9A48 |
| 1 | 0070 | 314B | 6FCA | F04A | 6FC9 | F049 | 6FC9 | 0074 | F049 | 0034 | 0038 | 0038 |
| 2 | 002C | 324D | 6FCC | F04C | 6FCA | F04A | 6FC9 | 0030 | F049 | 9ACC | 0034 | 0038 |
| 3 | 0078 | 33D0 | 6FCE | F04E | 6FCC | F04C | 6FCA | 007C | F04A | 0080 | 9ACC | 0034 |
| 4 | 003C | 3452 | 6FD0 | F050 | 6FCD | F04D | 6FCB | 0040 | F04B | 9B50 | 0044 | 0048 |
| 5 | 0084 | 0088 | 6FD2 | F052 | 6FCF | F04F | 6FCC | 008C | F04C | 0090 | 0094 | 9ACC |
| 6 | 004C | 35D8 | 6FD4 | F054 | 6FD0 | F050 | 6FCC | 0050 | F04C | 9BD4 | 9B50 | 9ACC |

A state writes only the words that changed, so the hardware log has
gaps where a value carries forward. The table above is already filled
in; do not read a gap as a zero.

At rest every live link is `$F040`, which is flat at the row reference
exactly. That is an independent check on `sis_refs`: the painter's
pre-patch heights for these cells are `$3F88`, so the reference for
rows 96 through 103 is 16264, and the two agree without either being
derived from the other.

The motion is a lift and then a pivot. Every cell rises `+8` together,
then the far end climbs to `+20` while the near end stops at `+12`.

### Race 1's start ramp

Measured from a movie that idles in the practice race, which is the
only way to see it: the ramp fires on a player who is not rolling, so
attract never shows it and a coined game that idles dies first.

Race 1 uses nine links and no key-table codes at all, so every word
below decodes by the top-nibble arm alone:

| link | race 1 cells (row, col) |
|---|---|
| 0 | 11,10 |
| 1 | 12,10 |
| 2 | 13,9 |
| 3 | 12,11 / 13,11 |
| 4 | 13,10 / 14,11 |
| 5 | 14,10 / 15,10 |
| 6 | 14,12 |
| 7 | 15,11 |
| 8 | 16,11 |

| state | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|---|
| rest | F040 | F040 | F040 | F040 | F040 | F040 | F040 | F040 | F040 |
| 1 | 20C2 | F040 | F040 | 60C2 | F040 | F040 | 40C2 | F040 | F040 |
| 2 | 2245 | F040 | F040 | 6245 | F040 | F040 | 4245 | F040 | F040 |
| 3 | 244A | F040 | F040 | 644A | F040 | F040 | 444A | F040 | F040 |
| 4 | 254E | 31C4 | F040 | 654E | F044 | F040 | 454E | C1C4 | F040 |
| 5 | 25D0 | 32C6 | 30C2 | 65D0 | F046 | F042 | 45D0 | C2C6 | C0C2 |

**The two directions run at different speeds.** The rise steps every
four frames, the peak is held about 129, and the retract steps every
twenty, back to flat. Race 2's bridge is symmetric where this is not,
so a renderer cannot assume one rate per object.

Each step's writes also straddle two consecutive frames here, where
race 2's land in one. Reading a state off a single frame catches half
of it.

The peak reaches `+16` above the row reference on links 0, 3 and 6, and
the three that lag give the ramp its slope.

### What a class word is worth

This is what a band code means, which the search table section leaves
open. `sis_height` turns one into four corner heights three ways, and
`src/heightfield.c` lines 520 to 568 is the whole of it:

- **`code >= $1000`**: the top nibble says, one bit per corner, which
  of two heights that corner takes. The high one is
  `(code & $7F) - $40 + ref`; bits 7 through 11 index `sis_cornerbias`
  at `$1ED62`, and the low one is `high - bias`, or **0** where that
  index is 31, the entry meaning take none.
- **`0 < code < $1000`**: four bytes of profile out of the level's own
  `+$00` key table at `keytab[code + k]`, each worth `b + (ref - $80)`.
  A zero byte stays **0** rather than picking up the base.
- **`code == 0`**: four zeros.

The corner bits run in the order the search table section already
gives: `$1000` is word `+$2`, `$2000` is `+$4`, `$4000` is `+$6` and
`$8000` is `+$0`. The walker's `out[0..3]` follow the same rotation, so
`out[0]` is the cell's SECOND word. Rendering race 2's span four ways
and keeping the one without spikes picks that same rotation, which is
two roads to it: flat tiles agree whichever you choose, so nothing
reports the error until a span raises.

### `+$00` reads back

The key table is the same one at both ends. `tclass_general` scans it
for a tile's packed corners and answers the matching entry's byte
displacement; that displacement IS the code, and the walker indexes
the four bytes straight back out. So entries are four bytes wide and
the table is the classification in both directions.

For the beginner race it lives at `$08102A`, inside the slapstic
window, where the debugger reads unmapped. Take it from **bank 1** of
`atari-assets/slapstic.bin` at offset `$102A`, where it runs to an
`FF FF FF FF` terminator. Level 1's is at `$0819B4`, nineteen longs,
as the search table section works out from the other direction.

### A returned 0 is no ground, and the editor picks its own depth

**0 is a physics answer, not a height.** Render it literally and the
cell drops to the level's floor and reads as a bottomless hole, which
is not what the arcade draws: the recess a span sits in is shallow.

The height field does not carry that depth and probably never did, so
it is the editor's to choose rather than the ROM's to recover. **12
units below the row reference** is the value picked here, by eye,
against the beginner race's bridge. It is one constant and nothing
depends on it being right.

## What is not here yet

- the header past `+$24`, and `+$04`, `+$10`, `+$14`. `+$00` is out
  of this list: the animated terrain section reads it from both ends
- what sets the animator's state index, and which direction it counts.
  The states are measured, the thing that selects one is not
- what `sis_rlink_fill` (`$1D06A`), its seed `sis_rlinkseed` and the
  four `romdata_rlink.h` tables are for. They write `sis_rlinks` from a
  flavor 6 drive record, which is a second path into the same array
- `$2BE18`-`$2BEE1`, between the directory and the first header
- the height stream format at `+$20` - the strip painter reads it, so
  that routine and `diff_1ad54`'s 21 vectors are where to start
- what a reference word MEANS. Mostly closed now, in the coordinate
  section: `sis_rcaba` applies it as `refs[row] - 0x80`, so a word is
  that row's BASE HEIGHT in published units with an `$80` bias, which
  makes level 1's `$0080` a base of zero and its `$4000` a base of
  `$3F80`. WHY THE SECOND VALUE IS WHERE IT IS is still open - a base
  of 16256 is 2032 tiles up, which is not a height anything draws, so
  it reads as a second role for the same word rather than a tall row.
  The array is also spelled `.refs`, `.extb` and `.lanes` by three
  other contexts, which `memmap.py` records as the duplication that
  named the cell
- WHETHER THERE ARE TWO HEIGHT SOURCES OR ONE, which the coordinate
  section raises and does not settle. `paint_cell` decodes the level
  ROM start region's stream into a cell's four corner WORDS; `sis_rcaba` reads
  four BYTES at `terrain + u4`, where `u4` is chased out of the tile
  table. Both end up as corner heights for the same lattice, and
  nothing here says whether that is one pipeline read at two points or
  two arrays that have to agree. It matters: one is the level blob and
  the other is reached through the tile class, so editing a level
  might have to touch both
- what `$88` and `$54` are measured from. They bias the scroll
  tracker's screen pair, and neither is the centre of a 336-pixel
  display
- WHETHER THE ORIGIN AND THE HEIGHT BASE ARE THE SAME BIAS, which is a
  lead rather than a finding. `+$10` is about `-$3F10` and five sites
  read it back as `(camera total - origin) >> 3`, which is the published-to-
  tile shift - so the origin is in published units. A reference word of
  `$4000` is a base height of `$3F80`. Two numbers within `$70` of each
  other, of opposite sign, in the same unit, both of them otherwise
  inexplicably large. If they cancel, that is one bias spelled twice
  and the `$4000` bullet above resolves with it
- the velocity scale, which is NOT uniform across movers and so is not
  in the table above. `sis_seqstep` plants `+-8 << 16`, a whole tile
  per tick, where another mover (`$19976`, unnamed - its role has not
  been traced) adds a step-table word shifted left 8 -
  three orders of magnitude apart, so either the fast one is paced by
  something or one of the two shifts is misread. Worth settling before
  anyone reasons about speed in tiles per second
- what a strip's `base` word means beyond the flag bits the painter
  takes out of it, and what `w3`'s direction and negate select
- whether two distinct codes can search to the same index. Level 1's
  160 entries are distinct, so nothing in this level forces it, and
  the question is whether another level's table repeats a value
- what the OTHER five levels' search tables hold. Level 1's is read
  and accounted for above; the rest are the same shape at the
  addresses their own `+$26` gives, and nothing has walked them
- `$2BE18`-`$2BEE1`, the 202 bytes between the directory and the
  first header, which nothing references
- the run of in-blob pointers from `+$2E`, whose stride differs per
  level so it is not an array
- what `$2FFB8` does with `$24994`'s per-level byte, and what the
  `$239A0`/`$239AC` words mean once it has them
- what `+$04` and `+$2A` point AT. Their reader is known, the
  playfield writer, but the data at the far end has not been read.
  `+$26` was in this bullet and is now out of the list entirely: it is
  the search table, and level 1's contents are read and accounted for

## How to extend this document

Derive a field from the instruction that reads it, not from the bytes.
The bytes will support several alignments and the wrong one reads
exactly like the right one - the same trap `tools/wirecheck.py` was
built for, and the one that cost a substitution in `212e44a`.
`sis_lvlrec`'s 33 readers are the worklist, and most are routines
already ported, so their field names can be cross-referenced against
the offsets they index.

Then NAME what you found. A heading or a table cell that reads as a
bare ROM address tells a reader where to look and nothing about what is
there, which is how three rows of the table above came to be called "a
byte table".

`reference/marble-love/docs/level-header-format.md` exists and is
thinner than this. Per `AGENTS.md` it is a source of QUESTIONS to
verify in Ghidra, never an answer to copy.
