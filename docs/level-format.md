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

`$2BE18` through `$2BEE1` sits between the directory and the first
header and has not been identified.

## The header

Offsets below are from the header base. The "from" column cites the
instruction that reads the field, which is what makes the entry a fact
rather than a reading of the bytes; the "level 1" column is that
header's own value, included because a constant we understand is worth
writing down.

| off | width | level 1 | from | what |
|---|---|---|---|---|
| `+$00` | long | `$0819B4` | `$1AA4A` | a pointer TO a pointer: the tile-class key table |
| `+$04` | long | `$08079C` | - | UNKNOWN, same window |
| `+$08` | long | `$02C1EA` | `$1A462` | a BITSTREAM, one bit per strip, sixteen to a word |
| `+$0C` | long | `$02C26E` | `$18FD2` | the run-length reference stream, expanded by `$18FD0` |
| `+$10` | long | `$C0F00168` | - | UNKNOWN. Not a pointer - the high byte rules it out |
| `+$14` | 4 bytes | `11 11 10 12` | - | UNKNOWN. Four bytes, not obviously a long |
| `+$18` | word | `$A0` | `$1A4AA`, `$17806` | the level's HEIGHT in rows, 160, and one reference word per row |
| `+$1A` | word | `$42` | `$1A45A` | the STRIP count, 66 - one painter call each |
| `+$1C` | long | `$02BFD2` | `$1A4D0` | a table of 8-byte strip records, `+$1A` of them |
| `+$20` | long | `$02BFA2` | `$1AE44` | a table of 12 stream pointers, indexed by a strip's `top & $1F` |
| `+$24` | word | `$A0` | `$1A470` | a count, doubled and added to `$40065A` |
| `+$26` | long | `$081874` | board.c | a pointer into the `$080000` ROM |

`src/board.c` settles which fields are pointers, and says so in those
words: "+$08, +$0C, +$1C and +$20 are in-blob, +$00 and +$26 are
bank-window" - in-blob meaning inside the cartridge image the
relocator rewrites, and the other two outside it. That list is this
table's second source and it agrees with it, `+$26` included, which
the first draft of this document had refused to slice at all.

`+$04` is NOT in that list despite looking like a window pointer, so
either nothing in the port reads it or it is not a pointer. Past
`+$26` the slicing is still unsettled: the bytes suggest a stride-`$14`
table, no consumer has been traced to it, and a plausible alignment is
exactly what this document exists to avoid asserting.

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

## The strip record, and where the pixels live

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

### `+$20`, and where the pixels are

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

So the division is: the cartridge carries the level's GEOMETRY - rows,
strips, spans, heights - and the `$080000` ROM carries what fills
it.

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
- the stream format in the `$080000` ROM, which is where the actual
  pixels are and which nothing here has read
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
