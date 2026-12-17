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

It has already caught one. `$239A0` is indexed by the level word and
looks per-level at the call site, and it holds TWELVE words - so it is
level-selected rather than level-sized, and it is not in this list.
Count the entries, not just the index.

| what | where | per level |
|---|---|---|
| level directory | `$2BE00` | one long -> header address |
| level header | see below | `$66A`-`$972` bytes |
| spawn-point list | `$1EF1A` | one long -> `$FF`-terminated list |
| level slice | `$1FC10` | `$C3` words |
| a byte table | `$24994` | one byte, argument to `$2FFB8` |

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

### `$239A0`: indexed by the level, and NOT a six-entry table

Found while chasing the gap. `$16EC6` - the other writer of
`sis_lvlrec`, which performs the same `$2BE00 + level*4` load as
`$1A236` - then does:

```c
at_put16(0x400662u, at_u16(0x239A0u + (uint32_t)level * 2u));
```

A word, indexed by the level word, into the cell `$1A236` had cleared
and which then goes to `$2FFB8`. So far so per-level.

**But the table is twelve words, not six**: `0, 1, 1, 1, 1, 1, 1, 2,
2, 3, 3, 0`, after which the data at `$239B8` changes character
entirely. The six a level can reach are the first six - `0, 1, 1, 1,
1, 1` - and the other six are reached by something else, or belong to
a different table that abuts this one.

Which is the sanity check at the top of this document doing its job
rather than an exception to it. "A seventh entry means the table is
not per-level" was written to catch exactly this, and an earlier draft
of this section had listed `$239A0` with the six on the strength of
the INDEX alone, without counting the entries. Indexing by the level
makes a table level-SELECTED; it does not make it level-SIZED.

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
| `+$10` | word | `$C0F0` | `$C114` | - | UNKNOWN. `$C0`/`$C1` high byte in both |
| `+$12` | word | `$0168` | `$0380` | `$16FB8` | a count, taken as `(v >> 3) - 1`, on a LEVEL 5 ONLY path |
| `+$14` | 4 bytes | `11 11 10 12` | `7D 7C 7B 7E` | - | UNKNOWN. Four related-looking bytes |
| `+$18` | word | `$A0` | `$EE` | `$1A4AA`, `$17806` | the level's HEIGHT in rows, and one reference word per row |
| `+$1A` | word | `$42` | `$6E` | `$1A45A` | the STRIP count - one painter call each |
| `+$1C` | long | `$02BFD2` | `$02DF1A` | `$1A4D0` | a table of 8-byte strip records, `+$1A` of them |
| `+$20` | long | `$02BFA2` | `$02DEDE` | `$1AE44` | a table of stream pointers, indexed by a strip's `top & $1F` |
| `+$24` | word | `$A0` | `$3D6` | `$1A470` | a count, doubled and added to `$40065A` |
| `+$26` | long | `$081874` | `$08087E` | board.c | a pointer into the `$080000` ROM |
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

`+$12` is read only on a path gated by `cmp.w ($400394),D0` against 4,
so **level 5 alone** - and that gate is not an arbitrary special case.
Level 5 is the race the marble travels UPWARD; every other race runs
downward. So the one level-specific branch in the playfield writer is
the one level whose traversal is inverted, which is the reading to
start from rather than treating `== 4` as a magic number.

`(v >> 3) - 1` gives 111 there against a strip count of 110, which is
suggestive and not asserted. Level 1's `$168` would give 44 against 66
strips, and that path never runs for it anyway - so the two values are
not comparable and only level 5's is in use.

The level word is ZERO-BASED, which is what makes `== 4` the fifth
race: `$1A236` starts a run with `clr.w ($400394)`, and the directory
indexes from there.

### `+$00`: the tile-class key table, two loads deep

`$1AA44` and `$1AA4A` are `movea.l ($400474),A0` then
`move.l (A0),D6`, and `src/terrain.c` spells the pair as three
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

`$1AE44`'s `adda.l (0x20,A1),A0` is how the ROM spells the outer
addition, with A0 already holding the scaled index - so `+$20` is the
table's ADDRESS, and the earlier reading of it as a bias was the
`adda.l` seen without its other operand.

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

That displacement is a tile class. **The pixels are in the tile
graphics**, which the playfield hardware draws and which this format
never touches - so no amount of reading the level data will produce an
image, and looking for an encoding in it is looking for the wrong
thing.

So the division is: the cartridge carries the level's GEOMETRY - rows,
strips, spans, corner heights - the `$080000` ROM carries the height
STREAMS those strips tile from, and neither holds a pixel.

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
    uint16_t unknown_10;   /* +$10  $C0F0 / $C114                     */
    uint16_t pf_count;     /* +$12  used as (v >> 3) - 1, LEVEL 5     */
    uint8_t  unknown_14[4];/* +$14  11 11 10 12 / 7D 7C 7B 7E         */
    uint16_t rows;         /* +$18  height, and the reference count   */
    uint16_t strips;       /* +$1A  painter calls per band            */
    uint32_t strip_recs;   /* +$1C -> strips * sis_level_strip        */
    uint32_t stream_tab;   /* +$20 -> longs, indexed by top & $1F     */
    uint16_t search_count; /* +$24  doubled onto $40065A              */
    uint32_t pf_b;         /* +$26  $080000                           */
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
- what a reference word MEANS. The encoding is settled, the count is
  settled, and `src/phys.c`'s height query adds `sums[row]` to a
  per-cell delta - so a word is that row's BASE HEIGHT. What the two
  values level 1 uses mean, `$0080` and `$4000`, is not established;
  the array is also spelled `.refs`, `.extb` and `.lanes` by three
  other contexts, which `memmap.py` records as the duplication that
  named the cell
- what a strip's `base` word means beyond the flag bits `$1ADF2`
  takes out of it, and what `w3`'s direction and negate select
- how a tile class becomes a TILE: the key table's displacement is the
  classification, and what consumes it to pick graphics is the other
  side of this seam and not documented here
- `+$04`, `+$10` and `+$14`, now the only header fields with no
  reader traced. `+$04` looks like a `$080000` pointer and is
  conspicuously absent from board.c's list of the ones this port
  reads, so it may have none
- `$2BE18`-`$2BEE1`, the 202 bytes between the directory and the
  first header
- the key table `$1AA38` reaches through `sis_lvlrec`
- what `$2FFB8` does with `$24994`'s per-level byte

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
