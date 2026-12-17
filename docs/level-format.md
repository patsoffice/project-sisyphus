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
| `+$00` | long | `$0819B4` | - | UNKNOWN. Outside the cartridge window, in the `$08xxxx` region |
| `+$04` | long | `$08079C` | - | UNKNOWN, same region |
| `+$08` | long | `$02C1EA` | `$1A462` | a BITSTREAM, one bit per strip, sixteen to a word |
| `+$0C` | long | `$02C26E` | `$18FD2` | the run-length reference stream, expanded by `$18FD0` |
| `+$10` | long | `$C0F00168` | - | UNKNOWN. Not a pointer - the high byte rules it out |
| `+$14` | 4 bytes | `11 11 10 12` | - | UNKNOWN. Four bytes, not obviously a long |
| `+$18` | word | `$A0` | `$1A4AA`, `$17806` | the level's HEIGHT in rows, 160, and one reference word per row |
| `+$1A` | word | `$42` | `$1A45A` | the STRIP count, 66 - one painter call each |
| `+$1C` | long | `$02BFD2` | `$1A4D0` | a table of 8-byte strip records, `+$1A` of them |
| `+$20` | long | `$02BFA2` | `$1AE44` | the height streams, ADDED to a pointer rather than dereferenced |
| `+$24` | word | `$A0` | `$1A470` | a count, doubled and added to `$40065A` |

Past `+$24` the slicing is not settled. Reading the bytes alone
suggests a stride-`$14` pointer table starting near `+$2E`, which is
NOT asserted here: no consumer has been traced to it, and a plausible
alignment is exactly the kind of thing this document exists to avoid.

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

### `+$20` is a base, not a pointer

`$1AE44` is `adda.l (0x20,A1),A0` - the long is ADDED to a pointer the
painter has already built, so it biases a stream rather than naming
one. Worth separating from the `+$08`, `+$0C` and `+$1C` longs, which
are loaded with `movea.l` and are addresses outright.

### The shape of a level: bands of rows, strips across

`$1A444` is the level-entry setup and `src/terrain.c`'s `sis_1a444` is
our port of it. Between them the geometry falls out:

```c
rec   = at_u32(SIS_LVLREC_ADDR);     /* the header */
runs  = at_s16(rec + 0x1A);          /* strips across, 66 */
cur   = at_u32(rec + 0x08);          /* the bitstream */
top   = -0x18;

do {
    height = at_s16(rec + 0x18);     /* rows tall, 160 */
    rows   = 0x18;
    top   += 0x18;                   /* next band of 24 rows */
    if (top > height - 0x18)
        rows = height - top;         /* the last band is short */

    clear_longs(cells, 0x420);
    hdr = at_u32(rec + 0x1C);        /* strip records, 8 bytes each */

    for (i = 0; i < runs; i++) {
        if ((i & 15) == 0) {         /* $1A506: 16 strips per word */
            word = at_u16(cur);
            cur += 2;
        }
        bit = (word >> (i & 15)) & 1;
        sis_1ad54(hdr, top + 0x15, (top >> 1) + 0x15, rows, bit);
        hdr += 8;
    }
    ...
} while (...);
```

So a level is **`+$18` rows tall, walked in bands of `$18`**, and each
band paints **`+$1A` strips across**. Every strip takes one bit from
the `+$08` bitstream and one 8-byte record from the `+$1C` table, and
the painter gets the band's `top` twice - once whole and once halved,
each biased by `$15`, which is the isometric pair.

Two details the loop settles that the field table cannot. `hdr` is
re-read from `+$1C` at the top of EVERY band, so the same `+$1A`
strip records are painted at each height with `rows` clamping; the
strips describe column profiles rather than per-band content. `cur`
is read ONCE before the loop and advances through it, so the
bitstream is consumed continuously across bands - 7 bands of 66 is
462 bits, 29 words.

### `+$18` is the row count, and three things agree

Three independent readings land on 160, which is why this is the field
to trust:

1. `$1A4AA` reads `(0x18,A0)` as the band walk's bound, clamping the
   last band to `height - top`.
2. `$17806` - the guard at `$177F8`'s entry, which `src/phys.c` quotes
   as `moveal $400474,%a0` then `cmpw %a0@(24),%d2` - returns 0 when
   the index is not below it, and that same routine indexes the
   reference array by that index. So `+$18` bounds the array.
3. The `+$0C` stream EXPANDS to exactly that many words. Level 1's
   stream at `$2C26E` is three pairs - 5 copies of `$0080`, 125 of
   `$4000`, 30 of `$0080`, then the `$0000` terminator - and
   5 + 125 + 30 is 160.

So the level is 160 rows tall and carries **one reference word per
row**. `memmap.py`'s `sis_refs` entry had already measured the stream
at 160 words without knowing why that number; this is why.

### What `+$1A` is NOT

It is tempting to read `+$1A` as the run count of the `+$0C` stream,
and it is worth recording that the guess is wrong, because the
arithmetic nearly works: 66 runs averaging 2.4 words would reach 160.
The stream has **three** runs. `+$1A` is the strip count: `$1A45A`
takes it into a local - `move.w (0x1a,A0),(-0xe,A6)` - and the band
loop runs that many painter calls, one per strip.

Summing the actual stream is what refused the guess. The bytes
supported it; the data did not.

### What the level entry does with them

`$1A444` is the per-level setup and the densest reader of the header.
In order: it takes `+$1A` into a local, `+$08` into A4, points a local
at `sis_refs` (`$400478`), takes `+$24` and computes
`($400478 ... )` - specifically `(+$24)*2 + ($40065A) - 2` stored to
`$40065E`, so `+$24` bounds a search table rather than naming an
address. It then compares `+$18` against a running index, CLEARS
`$420` longs of `sis_cells` at `$400A9C` (`$1A4C4`, which is the clear
`memmap.py` already records), takes `+$1C`, and indexes `$24994` by
the level word to get a byte it hands to `$2FFB8`.

## Spawn points

Not in the header: a separate directory at `$1EF1A`, six longs, one
list per level. `$262B2` reads the level word, indexes that table,
and walks the list.

Each entry is **4 bytes**: a tile x, a tile y, a class byte, and a
pad. The list ends with `FF FF FF`. Coordinates are scaled `* 8 + 4`
at use, so they name tile centers.

| level | list | entries |
|---|---|---|
| 1 | `$1F1D8` | 59 |
| 2 | `$1F2C8` | 79 |
| 3 | `$1F408` | 87 |
| 4 | `$1F568` | 159 |
| 5 | `$1F7E8` | 104 |
| 6 | `$1F98C` | 144 |

632 in all. Each count is `(next start - this start) / 4` less the
terminator, and level 6's end was found by reading to its `FF FF FF`
at `$1FBCC`; `$1FBD0` immediately after is one of the data runs
`src/board.h` lists as blocking our own `$1464A`.

These are candidate points rather than a handful of pads, which is
what the counts imply and what the search confirms: `respawn.h` calls
`$262B2` a REVERSE table walk, and the port scans backward taking the
first entry that passes a `$180` proximity test. So the rule is
"nearest acceptable point", and the density is the point. The class
byte is what `$2637A` means by a nearest SAME-CLASS entry. Level 1
uses 0, 1, 3, 4 and 6; level 6 reaches at least `$1E`, so the class is
not a small enum shared across levels.

One shape worth recording because it says something about the
playfield: level 1's early entries come in mirrored pairs - `(0A,16)`
then `(16,0A)`, `(0C,1C)` then `(1C,0C)`, `(18,23)` then `(23,18)` -
symmetric about the diagonal, which is what an isometric field gives.

## Level slices

`$1FC10` holds six slices of `$C3` words each, which is `$186` bytes
apiece and exactly reaches the pointer table at `$20534`. `$26B2A`
copies one slice through that table: `$26B32` and `$26B36` derive the
stride, and `$26B4C` through `$26B5A` read a destination pointer,
store one word through it, and step the table by four until a counter
trips at `$C3`.

On the real cartridge those `$C3` destinations are palette addresses -
`$B00400`, `$B00402` and up - which is why `src/board.h` records that
our own image cannot run `$1464A` yet: at `$20534` our build has its
own code, so the first pointer read is rubbish and the write through
it faults.

## Terrain stepping

`sis_rstep0` (`$24B3A`) and `sis_rstep1` (`$24B4C`) are `$12` bytes
each: three words per corner, a sub-step, a cell step and an output
step. `$1CAF4` picks between them on the parity of the cell index, and
`$1CABA` walks the triples.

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
- the 8-byte strip record at `+$1C`, which is the next thing worth
  doing: `$1AD54` takes one per call and `diff_1ad54`'s 21 vectors
  already pin the painter's arithmetic around it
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
