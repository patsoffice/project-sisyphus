# The level format, as far as the ROM has been read

What a level IS, in data. Every claim here is tied to the instruction
it came from, because that is the only thing that makes a format
document better than a guess - and this one is incomplete on purpose:
the fields nobody has traced yet are listed as unknown rather than
filled in with a plausible name.

Addresses are image addresses. `atari-assets/marble_program.bin` is a
base-0 dump of the whole space, so `$2BE00` is at file offset
`$2BE00`; the 128K cartridge is the window at `$10000`.

## Six of everything

There are six races, and the ROM carries six of each per-level table.
That count is worth stating first because it is the sanity check on
every table below: a seventh entry means the table is not per-level.

| what | where | per level |
|---|---|---|
| level directory | `$2BE00` | one long -> header address |
| level header | see below | `$66A`-`$972` bytes |
| spawn-point list | `$1EF1A` | one long -> `$FF`-terminated list |
| level slice | `$1FC10` | `$C3` words |
| a byte table | `$24994` | one byte, argument to `$2FFB8` |
| a word table | `$239A0` | one word, into `$400662` |
| a word table | `$239AC` | one word, into `$400664` |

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

`src/dchain.c` has both forms, `src/slots.c` two more, and `$40000` -
half a tile - is the CENTRE offset that puts a planted object in the
middle of its cell rather than on a corner. The readback agrees:
`sis_acidstep` and `sis_acidmove` recover a tile index with
`(int32_t)rd_be32(rec->h.pos_x) >> 19` to compare against a waypoint's
tile bytes, and `src/collide.c` does the same on the saved pair.

So the fine long carries **19 bits of resolution per tile** - about
524,000 steps across one cell - of which the top 3 are the tile index
and the bottom 16 are below anything the rest of the game can see.

### The published coordinate is the high word, and it is eighths

Nothing outside the integrator uses the full long. The publish writes
the high word and the quantize splits it:

```c
/* $1BB08 and $1BAB2: pos -> published */
at_put16(... pub.pub_x, rd_be16(h->pos_x));

/* $1BB50: published -> tile plus sub-tile */
sub_x  = x & 7;
tile_x = x >> 3;
slope  = (x & 7) <= (y & 7) ? 1 : 0;
```

`>> 3` and `& 7` are what make it **eight published units per tile**,
and three more sites say the same from the other direction: `$1BB28`
publishes a row record as `(int8_t)tile_x << 3`, `sis_rsetup` plants a
respawn point as `(tile * 8 + 4) << 16` - the `+ 4` again the cell
centre - and `sis_quantize` in `src/phys.c` repeats the `>> 3`/`& 7`
pair for the ground query.

`slope` IS THE DIAMOND'S DIAGONAL. Comparing the two sub-tile offsets
splits the cell into two triangles, and the ground query below uses it
to pick which pair of corners forms the plane under the marble.

### The projection is 2:1 isometric: a cell is 16 by 8 pixels

`sis_rscroll` is the whole of it, in published units:

```c
d4  = wrap(pub_y - pub_x + 0x88);                    /* screen x */
avg = (pub_x + pub_y) >> 1;
d2  = wrap(h97e + ground_hi + 0x54 - avg);           /* screen y */
```

Read as basis vectors, one tile of movement is:

| step | screen x | screen y |
|---|---|---|
| `+1` tile in x | `-8` px | `-4` px |
| `+1` tile in y | `+8` px | `-4` px |
| `+1` published unit of height | `0` | `-1` px |

so **a cell draws as a diamond 16 pixels wide and 8 tall**, the classic
2:1 lattice, and ONE PUBLISHED UNIT OF ELEVATION IS ONE PIXEL - the
ground term enters `d2` unhalved where the x/y sum is shifted down one.

`$1C014` agrees on the shape from a different direction. It projects
the windrose's eight direction vectors around the slot's screen origin
with `hi` from `(b - a)` and `lo` from `(c - ((a + b) >> 1))`, which is
the same `y - x` horizontally and `z - (x + y)/2` vertically.

The grid width closes against the display. A row is 22 cells, 21 on an
odd diagonal; 22 cells of 16 pixels is 352, against a 336-pixel
screen - one screen wide plus a margin, which is what an isometric
scroller needs and what a 21/22 parity narrowing looks like in pixels.

`$88` and `$54` are BIASES AND NOTHING IS CLAIMED ABOUT THEM. They
place the origin in motion-object coordinates; neither is the centre
of a 336-pixel display, and what they are measured from has not been
traced.

### Height is the same unit, and `$10000` is the proof

`sis_ground` is where the level's corner heights become a world
coordinate:

```c
return (int32_t)((int32_t)st->g4 * (int32_t)st->fx +
                 (int32_t)st->g6 * (int32_t)st->fy) * 0x2000 +
       (int32_t)c[13] * 0x10000;
```

A corner height is multiplied by **`$10000`**, which is the published
unit exactly - so a height word out of the level data is one published
unit, one screen pixel, and one eighth of a tile. The interpolation
term settles the sub-tile: a step of 1 in `fx` is worth `$2000`, and
eight of those make `$10000`, one whole corner-height unit. `fx` only
reaches 7, which is the fencepost a lattice wants - the eighth step is
the NEXT cell's corner and that cell's own query supplies it.

Which pair of corners it uses is `slope`:

```c
if (!st->slope) { g4 = c[8] - c[13]; g6 = c[7] - c[8];  }
else            { g4 = c[7] - c[2];  g6 = c[2] - c[13]; }
```

THE FOUR INDICES COME ONE FROM EACH ROW. `sis_walk` fills a cache of
four rows by four corners, and 2, 7, 8 and 13 are `row0+2`, `row1+3`,
`row2+0` and `row3+1` - which is what a cell's four corners look like
on an isometric lattice, where they belong to four different diagonals
rather than to one row.

`sis_walk` also settles something the reference stream section leaves
open. The per-row value is applied as `sums[row] - 0x80`, so **a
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
`src/extents.c` carries the full dispatch; the sizes are:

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

So `$2BE00` is a directory of six longs and `$400474` - `sis_lvlrec` in
the map - holds the address of the current level's header. 33 routines
read that cell; it is the spine of the whole format.

The six it holds:

| level | header | size to the next |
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

### `$2BE18`-`$2BEE1`: 202 bytes nothing references

It begins exactly where the six-long directory ends, `$2BE00 + 6*4`,
and runs to the first header. What can be said about it:

**No instruction in the ROM names any address in it.** Checked at
`$2BE18`, `$2BE40`, `$2BEC0` and the directory base itself - the
latter has exactly two readers, `$1A260` and `$16EE6`, and both
compute `$2BE00 + level*4` with the level word, so neither reaches
past `$2BE17`. Either the region is dead, or it is reached through a
pointer no scan can attribute to it.

**Its shape is uniform but its unit is not settled.** Every second
byte is `$00`, `$10`, `$20` or `$30` - low nibble always zero - and
every other byte is small. The head reads `24 00 24 10 24 20 24 30
24 00 06 10 16 00 08 10` and the tail `15 20 0F 00 17 20 0D 00 19 20
0B 00 1B 20 09 00`, so the pattern holds across all 202 bytes. That
admits 2-byte units of (value, selector) or 4-byte units of two such
pairs, and nothing here separates them.

**202 bytes is 101 words, an odd count**, which argues against a clean
word table - or says a boundary is off by one unit. The first header's
start is not in doubt: `+$18` read from `$2BEE2` sums its own `+$0C`
stream exactly, so the directory's target is right and the gap's END
is right with it.

Recorded rather than sliced. A region with no reader is the one case
where reading the bytes CANNOT be checked against a consumer, which is
this document's whole method - so the shape above is an observation
and the unit is left open.

### `$239A0` and `$239AC`: two tables, not one

`$16EC6` - the other writer of `sis_lvlrec`, which performs the same
`$2BE00 + level*4` load as `$1A236` - fills both of the cells
`$1A236` had cleared and set:

```c
at_put16(0x400662u, at_u16(0x239A0u + (uint32_t)level * 2u));  /* $16F1E */
at_put16(0x400664u, at_u16(0x239ACu + (uint32_t)level * 2u));  /* $16F24 */
```

and hands each to `$2FFB8` and `$2FF28` in turn.

THIS TOOK TWO CORRECTIONS AND BOTH ARE WORTH KEEPING. The first draft
called `$239A0` a per-level table on the strength of its index alone,
without counting entries. The second read twelve words there -
`0, 1, 1, 1, 1, 1, 1, 2, 2, 3, 3, 0` - and concluded it was
level-selected rather than level-sized, which was the right caution
and the wrong answer. `$239AC` is `$239A0 + $C`, so the twelve are
**two six-entry tables that abut**:

| table | into | level 1-6 |
|---|---|---|
| `$239A0` | `$400662` | 0, 1, 1, 1, 1, 1 |
| `$239AC` | `$400664` | 1, 2, 2, 3, 3, 0 |

Both belong in the six-of-everything list. Counting the entries was
the right instinct; what it needed was the OTHER reader, and one
routine reading a table twice at two bases is exactly how a single
table of twice the length gets manufactured.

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
| `+$04` | long | `$08079C` | `$081C30` | `$16F98` | a `$080000` pointer the playfield writer walks |
| `+$08` | long | `$02C1EA` | `$02E28A` | `$1A462` | a BITSTREAM, one bit per strip, sixteen to a word |
| `+$0C` | long | `$02C26E` | `$02E32A` | `$18FD2` | the run-length reference stream, expanded by `$18FD0` |
| `+$10` | word | `$C0F0` | `$C114` | `$16F44`, `$13F2C` | the level's ORIGIN, signed, copied to `$40097C` |
| `+$12` | word | `$0168` | `$0380` | `$16F5A`, `$16FB8` | added to the origin on LEVEL 5 only - the upward race's displacement |
| `+$14` | 2 words | `$1111 $1012` | `$7D7C $7B7E` | `$259EE` | the marbles' START TILES, one word per player |
| `+$18` | word | `$A0` | `$EE` | `$1A4AA`, `$17806` | the level's HEIGHT in rows, and one reference word per row |
| `+$1A` | word | `$42` | `$6E` | `$1A45A` | the STRIP count - one painter call each |
| `+$1C` | long | `$02BFD2` | `$02DF1A` | `$1A4D0` | a table of 8-byte strip records, `+$1A` of them |
| `+$20` | long | `$02BFA2` | `$02DEDE` | `$1AE44` | a table of stream pointers, indexed by a strip's `top & $1F` |
| `+$24` | word | `$A0` | `$3D6` | `$1A470` | a count, doubled and added to `$40065A` |
| `+$26` | long | `$081874` | `$08087E` | `$16F34` | the search table's BASE, copied to `$40065A` |
| `+$2A` | long | `$080832` | `$081DCE` | `$16F9E` | a `$080000` pointer the playfield writer adds to |
| `+$2E` | long | `$02C27C` | `$02E358` | - | first of a run of in-blob pointers, stride PER LEVEL |

`src/board.c` settles which fields are pointers, and says so in those
words: "+$08, +$0C, +$1C and +$20 are in-blob, +$00 and +$26 are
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

### `$16F6C`, the playfield writer

The routine that closes `+$04`, `+$12` and `+$2A` is worth naming
because it also explains two cells the level entry sets. It passes
`$400664` to `$2FFB8` and `$400662` to `$2FF40` - the pair `$1A236`
clears and sets - then loads `#$A00006`, six into the playfield at
`$A00000`, and walks `+$04` and `+$2A` against it, stepping `$80` at a
time back toward `$A00000`.

`+$12` is read only on a path gated by
`rd_be16(SIS_AT(0x400394)) == 4`, so **level 5 alone** - and that gate is not an arbitrary special case.
Level 5 is the race the marble travels UPWARD; every other race runs
downward. So the one level-specific branch in the playfield writer is
the one level whose traversal is inverted, which is the reading to
start from rather than treating `== 4` as a magic number.

`$16FB8` takes it as `(v >> 3) - 1`, which is 111 against a strip
count of 110 - suggestive and not asserted. The section below has what
the field IS; this one is only about why the gate exists.

The level word is ZERO-BASED, which is what makes `== 4` the fifth
race: `$1A236` starts a run with `clr.w ($400394)`, and the directory
indexes from there.

### `+$10` and `+$12`: the origin, and the upward race's addend

`$16EC6` ends by setting `$40097C` from them, and the two are the same
kind of thing:

```c
at_put32(0x40097Cu, (int32_t)(int16_t)hdr->origin);      /* $16F4A */
if (at_s16(SIS_TILT_STATE_ADDR) == 4)                    /* level 5 */
    at_put32(0x40097Cu,
             at_s32(0x40097Cu) + (int32_t)(int16_t)hdr->origin_up);
```

`+$10` is SIGNED and large and negative - `$C0F0` is -16144, `$C114` is
-16108 - and `$40097C` is `.total` in `src/board.c`, whose own comment
already said "from lvlrec+$10".

**Five sites read `+$10` back the same way**: `$134A8`, `$13F2C`,
`$144F8`, `$1450F` and the write at `$16F44`, each doing
`($40097C) - (+$10)` and shifting right 3 or 4. So the field is the
reference point every position is measured from, and the difference is
what the game actually works in.

Which makes `+$12` legible too. For five races the difference is
exactly ZERO, because `$40097C` is just `+$10`. For level 5 it is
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
sis_publish(pu, t->pst, t->wt);
g = sis_ground(t->pst, 0, t->wt);
setup_put32(pu, 0x14, (uint32_t)g);      /* $259B4's Z */
```

So a level says WHERE on the lattice a marble starts and the height
field says how high that is - which is why `+$14` is two words and not
three, and why a start tile over a hole would drop the marble rather
than being rejected.

### `+$00`: the tile-class key table, two loads deep

`$1AA44` reads the long at `$400474`, and `$1AA4A` reads the long
that one points at - so `src/terrain.c` spells the pair as three
dereferences:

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

`$18FD0` is fifteen instructions and the whole encoding is in them:

```c
/* $18FD0: expand the header's +$0C stream into sis_refs. */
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

The 8-byte record at `+$1C` is what the painter is handed, and
`sis_1ad54` takes it apart into six fields, four of which are BYTES
inside the four words:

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

### `+$20`, and what the streams are

`top`'s low five bits index the `+$20` table, two dereferences deep:

```c
/* $1AD54, the stream the strip paints from. */
stream = at_u32(at_u32(at_u32(SIS_LVLREC_ADDR) + 0x20u)
                + (uint32_t)(top & 0x1Fu) * 4u);
```

`$1AE44` is the outer addition, and it adds the long at `+$20` to a
register ALREADY HOLDING the scaled index - so the shape is
`tab + idx * 4`, not `base + bias`, and `+$20` is the table's
ADDRESS. (This one keeps its mnemonic, `adda.l (0x20,A1),A0`, because
the mistake it records is specifically that instruction read without
its other operand. Everywhere else this document uses C.)

The table has **12 longs** for level 1, which is what the gap to
`+$1C`'s records allows: `$2BFA2` to `$2BFD2` is `$30`. `top & $1F`
would reach 32, so the mask is wider than the data.

**Every entry points into `$08xxxx`** - `$081FB0`, `$081F00`,
`$081F92`, `$081F2A`, `$081FAB`, `$080029`, `$080004`, `$080004`,
`$081F24`, `$080004`, `$081FB2`, `$080050`. That is the ROM at
`$080000`, outside the cartridge window and addressed like any other
ROM - the hardware and the emulator deal with that region, and nothing
in our code has to. Header `+$00` and `+$04` point there too.

## There are no pixels in the level data

Worth stating plainly, because two headings in an earlier draft of this
document promised them and the format does not have any.

What a level carries is a HEIGHT FIELD. The chain is:

1. the header names strips (`+$1C`) and streams (`+$20`)
2. a strip's `top & $1F` picks a stream out of the `$080000` ROM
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
strips, spans, corner heights - the `$080000` ROM carries the height
STREAMS those strips tile from, and neither holds a pixel.

### Where the classification goes

An earlier draft of this document listed "how a tile class becomes a
TILE" as the other side of a seam it did not cross. It is crossed, and
by code already in this tree: there is no further software stage.

`$1A5FE` calls `sis_1a9cc` once per PAIR of rows, handing it the band's
cell block and a playfield offset out of the row table:

```c
sis_1a9cc(b->playfield + off, b->cells + (uint32_t)i * 0x160u);
```

`$160` is 352 bytes, the 44 cells of two rows at 8 bytes each.
`sis_1a9cc` reads eight words at a stride of 8, so what it takes is
each cell's FIRST word: the one `sis_1aa38` wrote its answer over,
since that routine classifies twenty-two groups of four corner values
per row and writes each answer back over the group's first word. It
writes 54 bytes for those 44 cells.

AN EARLIER DRAFT OF THIS SECTION SAID THE DISPLACEMENT IS THE
PLAYFIELD ENTRY, AND IT IS NOT. The last line of `sis_1aa38` is the
one that settles it:

```c
wr_be16(at - 8, (uint16_t)sis_1abd4((int32_t)code));   /* $1AB70 */
```

So the classifier's `code` is not what gets stored. It is the KEY to a
search, and `sis_1abd4`'s answer - a word INDEX into a sorted table -
is what lands in the cell and then in the playfield. The error is worth
recording rather than quietly fixing, because it is the difference
between one table and two, and the tile budget rests on which.

That search closes `+$24` and `+$26` as well. `sis_1abd4` takes its
bounds from the longs at `$40065A` and `$40065E`, the first and last
entry's addresses, and `$16EC6` fills `$40065A` from the header's
`+$26` while `+$24` counts the entries. So the chain has two tables and
not one:

| step | from | to |
|---|---|---|
| classify | four corner heights, `ref`, parity | a `code` |
| search | `code` in the `+$26` table | a word index |
| pack | the index, eight cells at a time | the playfield |

The `code` is reached by several paths, only one of which touches the
key table at `+$00`, so a tile's identity is NOT a position in that
table. It is a position in the per-level `+$26` table, which is what
"the search table" has meant all along.

54 bytes for 44 cells is about TEN BITS an entry, which would bound the
index space at 1024. The classifier's band codes carry corner flags at
`$1000` through `$8000`, well above ten bits, and that is no longer a
contradiction once the search sits in between: the wide code is the
search KEY and the narrow index is the stored value. What a band code
means is still open, and so is whether distinct codes can search to the
same index. Anyone sizing a tile budget needs the `+$26` table read
first.

### The stream is signed height bytes, and it LOOPS

The streams `+$20` names are not pixels. `paint_cell` in
`src/terrain.c` is the decoder and it takes **one signed byte per cell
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
lands in range, which `src/terrain.c` records as the reason its bounds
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
4224 bytes, which is **`$420` longs** - exactly the count `$1A4C4`
clears at the top of every band. Three numbers derived separately, one
answer.

### `$24994` is per level, and that is as far as it goes

`$1A4D6` reads a signed byte from `$24994` indexed by the level word
and passes it to `$2FFB8`. What `$2FFB8` DOES is not established here,
and an earlier draft of this section guessed that it selected part of
the `$080000` ROM - which the tree contradicts. `src/board.c` records
that `$16EC6`, `$1A444` and `$1AD54` all stage through `$2FFB8` and
`$2FF28`, that `sis_stage_access` only WITNESSES the call, and that the
performing step is "a dispatch, not a model". So the byte is an
argument to a routine, and naming the routine's job needs the routine
read.

The six bytes are `02 02 01 02 00 00`: three distinct values across
the six races, two races sharing each. The port reads them through
`(int8_t)`, which these values do not exercise.

## The layout as C

Everything above, collected. **These are a DESCRIPTION and not usable
declarations**, and the distinction matters enough to put before them
rather than after:

- the fields are **big-endian**, so on a little-endian host a cast
  reads every multi-byte field backwards. The port never casts; it
  reads each field through `rd_be16`, `rd_be32`, `at_u16`, `at_u32`,
  which is why `src/terrain.c` says `rd_be16(h + 2)` where this says
  `cspan`.
- the ROM has no padding rules to honour, so a compiler is free to
  insert what the data does not have.
- `sis_level_header` is OPEN at the end: the run of pointers from
  `+$2E` has a per-level stride, so it cannot be an array of anything.

With that said, the shape:

```c
/* $2BE00. Six, one per race, each the address of a header. */
typedef uint32_t sis_level_dir[6];

/* The header a directory entry points at. Offsets verified against
 * the instruction that reads each field; see the table above. */
struct sis_level_header {
    uint32_t keytab_ptr;   /* +$00 -> a long -> the tile-class table */
    uint32_t pf_src;       /* +$04  $080000, the playfield writer's   */
    uint32_t strip_bits;   /* +$08  one bit per strip, 16 to a word   */
    uint32_t ref_stream;   /* +$0C  (count,value) pairs, 0-terminated */
    int16_t  origin;       /* +$10  the level's origin -> $40097C     */
    int16_t  origin_up;    /* +$12  added to origin on LEVEL 5 only   */
    uint16_t start[2];     /* +$14  per player: X high, Y low byte    */
    uint16_t rows;         /* +$18  height, and the reference count   */
    uint16_t strips;       /* +$1A  painter calls per band            */
    uint32_t strip_recs;   /* +$1C -> strips * sis_level_strip        */
    uint32_t stream_tab;   /* +$20 -> longs, indexed by top & $1F     */
    uint16_t search_count; /* +$24  entries in the +$26 table         */
    uint32_t search_tab;   /* +$26  -> $40065A; +$24 counts it        */
    uint32_t pf_c;         /* +$2A  $080000                           */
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

/* $1EF1A, and its lists. The terminator is an ENTRY, not a byte:
 * FF FF FF then a pad, so it occupies a whole record. */
typedef uint32_t sis_spawn_dir[6];

struct sis_spawn_point {
    uint8_t x;       /* tile, used as x * 8 + 4 */
    uint8_t y;       /* tile, used as y * 8 + 4 */
    uint8_t cls;     /* $2637A's "same class"; not `class`, which
                      * is legal C99 and a C++ keyword, and this
                      * block is the kind of thing that gets copied */
    uint8_t pad;
};

/* What the painter fills, at sis_cells. 22 per row, 21 on an odd
 * row, 24 rows to a band - which is the $420 longs $1A4C4 clears. */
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

## What is not here yet

- the header past `+$24`, and `+$00`, `+$04`, `+$10`, `+$14`
- `$2BE18`-`$2BEE1`, between the directory and the first header
- the height stream format at `+$20` - the painter reads it, so
  `$1AD54` and `diff_1ad54`'s 21 vectors are where to start
- what a reference word MEANS. Mostly closed now, in the coordinate
  section: `sis_walk` applies it as `sums[row] - 0x80`, so a word is
  that row's BASE HEIGHT in published units with an `$80` bias, which
  makes level 1's `$0080` a base of zero and its `$4000` a base of
  `$3F80`. WHY THE SECOND VALUE IS WHERE IT IS is still open - a base
  of 16256 is 2032 tiles up, which is not a height anything draws, so
  it reads as a second role for the same word rather than a tall row.
  The array is also spelled `.refs`, `.extb` and `.lanes` by three
  other contexts, which `memmap.py` records as the duplication that
  named the cell
- WHETHER THERE ARE TWO HEIGHT SOURCES OR ONE, which the coordinate
  section raises and does not settle. `paint_cell` decodes the
  `$080000` stream into a cell's four corner WORDS; `sis_walk` reads
  four BYTES at `terrain + u4`, where `u4` is chased out of the tile
  table. Both end up as corner heights for the same lattice, and
  nothing here says whether that is one pipeline read at two points or
  two arrays that have to agree. It matters: one is the level blob and
  the other is reached through the tile class, so editing a level
  might have to touch both
- what `$88` and `$54` are measured from. They bias `sis_rscroll`'s
  screen pair, and neither is the centre of a 336-pixel display
- WHETHER THE ORIGIN AND THE HEIGHT BASE ARE THE SAME BIAS, which is a
  lead rather than a finding. `+$10` is about `-$3F10` and five sites
  read it back as `($40097C) - (+$10) >> 3`, which is the published-to-
  tile shift - so the origin is in published units. A reference word of
  `$4000` is a base height of `$3F80`. Two numbers within `$70` of each
  other, of opposite sign, in the same unit, both of them otherwise
  inexplicably large. If they cancel, that is one bias spelled twice
  and the `$4000` bullet above resolves with it
- the velocity scale, which is NOT uniform across movers and so is not
  in the table above. `sis_seqstep` plants `+-8 << 16`, a whole tile
  per tick, where `$19976` adds a step-table word shifted left 8 -
  three orders of magnitude apart, so either the fast one is paced by
  something or one of the two shifts is misread. Worth settling before
  anyone reasons about speed in tiles per second
- what a strip's `base` word means beyond the flag bits `$1ADF2`
  takes out of it, and what `w3`'s direction and negate select
- what the `+$26` SEARCH TABLE holds. It is the one that turns a
  classifier code into the stored index, so it is the tile vocabulary
  itself, and reading it is the prerequisite for adding a tile. `+$24`
  counts it; `sis_1abd4` searches it; the entries are words, sorted
  unsigned, since the search compares that way
- how WIDE a playfield entry is. 54 bytes for 44 cells reads as ten
  bits, which is arithmetic off two byte counts rather than a
  measurement, and a tile budget needs it measured
- what a band code MEANS, and whether two distinct codes can search to
  the same index. The wide `$1000`-`$8000` corner flags are a search
  key rather than a stored value, so they no longer contradict a ten
  bit entry, but nothing says what the flags select
- `$2BE18`-`$2BEE1`, the 202 bytes between the directory and the
  first header, which nothing references
- the run of in-blob pointers from `+$2E`, whose stride differs per
  level so it is not an array
- what `$2FFB8` does with `$24994`'s per-level byte, and what the
  `$239A0`/`$239AC` words mean once it has them
- what `+$04` and `+$2A` point AT. Their reader is known, the
  playfield writer, but the data at the far end has not been read.
  `+$26` was in this bullet and has moved up: it is the search table,
  and what it is FOR is now settled even though its contents are not

## Method, for whoever extends this

Derive the field from the instruction that reads it, not from the
bytes. The bytes will support several alignments and the wrong one
reads exactly like the right one - which is the same trap
`tools/wirecheck.py` was built for and the same one that cost a
substitution in `212e44a`. `sis_lvlrec`'s 33 readers are the worklist,
and most are routines already ported, so their context field names can
be cross-referenced against the offsets they index.

`reference/marble-love/docs/level-header-format.md` exists and is
thinner than this. Per `AGENTS.md` it is a source of QUESTIONS to
verify in Ghidra, never an answer to copy.
