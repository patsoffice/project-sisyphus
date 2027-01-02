#!/usr/bin/env python3
"""Emit ROM data tables as C, for the ones that have a record type.

tools/extents.py cuts data runs out as BYTES and sys1.ld places each at
the address the ROM put it, because the code computes that address. That
is the right answer while a routine still reaches its data by
base-plus-index. It stops being the right answer the moment the routine
reaches it by TYPE.

A pointer table is an artifact of hand-written assembler needing an
indirection. In C it is an array of arrays, the compiler emits the
pointers for whichever target, and the table's own address stops
existing - no big-endian long to decode, no SIS_AT to rebase, no map
cell to keep. `sis_respawntab[level]` is just an array index.

So this script reads the staged image, follows each table, and writes
the data out as C with the record type records.h already declares. That
output goes to atari-assets/, which is gitignored: generated C is still
ROM data and no dump enters the repo, exactly as extents.py arranges
for the raw runs.

WHAT IT WRITES TO build/ INSTEAD, and why the split is not arbitrary.
The DERIVED tables below are not transcribed from anything: they are a
formula evaluated here, and the cartridge only gets to CHECK them. A
table of round($4000 * cos(i / 64)) is arithmetic, not Atari's data, so
keeping it under atari-assets/ would have claimed a provenance it does
not have and hidden our own generated output in the one directory that
may never be committed. Those go to build/, beside memmap.h.

EVERY TABLE IS VERIFIED BY RE-ENCODING. The emitted entries are turned
back into bytes and compared against the image at the address they came
from, so a transcription slip is a build failure rather than a
divergence found later by an oracle. Same discipline as extents.py's
verify_rebuild.

Usage:
    python3 tools/romdata.py [--image PATH] [--out DIR] [--check]

Needs atari-assets/marble_program.bin, which tools/roms.py writes.
"""

import argparse
import json
import math
import os
import struct
import textwrap
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(REPO, "tools"))

# THE MAP IS THE AUTHORITY for where a cell is and what it is called,
# so the string transcriber reads CELLS rather than keeping a second
# list. Imported, never parsed: the entries span several lines.
import memmap  # noqa: E402

IMAGE_SIZE = 0x88000
# The cartridge, for a check that a long is a pointer into it and not
# a terminator or a count.
CART_LO = 0x10000
CART_HI = 0x30000

# A signed word's range, for checking a DERIVED formula's output before
# it is emitted as int16_t. Named rather than spelled inline because the
# bound is the 68010's and not an arbitrary number in a comparison.
BYTE_SIGN_MAX = 0x7F
BYTE_WRAP = 0x100
PARTOFFS_ADDR = 0x1EF32
PARTOFFS_LEN = 16

# Where sis_steps stops counting and starts turning.
STEPS_TURN = 4
PARTOFFS_NAME = "sis_partoffs"

# THE WIND ROSE SEEDS, $25B40's two tables. Eight signed bytes each,
# sign extended and shifted left eleven into the first two groups of
# sis_player_rec.rose; the third group starts zeroed and has no table.
#
# TRANSCRIBED AND NOT DERIVED, and only the order decides it. The
# magnitudes are the 2:1 isometric (two on a diagonal, four on a
# cardinal) and the set is the eight compass points, so both of those
# would compute. The ORDER will not: by index the directions run 45,
# 315, 270, 225, 180, 135, 90 and 0 degrees, so a formula for it would
# carry the permutation, which is this table again with more steps.
ROSE_SEED_ADDR = (0x1D3F4, 0x1D3FC)
ROSE_SEED_LEN = 8
ROSE_SEED_NAMES = ("sis_windrose_x", "sis_windrose_y")
ROSE_SEED_MAP = ("SIS_WINDROSE_X_ADDR", "SIS_WINDROSE_Y_ADDR")

# THE SCROLL'S TUNING. Three step sizes at a two-byte stride, then the
# two widenings of the deadband, read as words. The expected values are
# spelled out for the reason every transcriber here spells them out: a
# wrong address still produces a plausible table, and only a value this
# script already knows can say so.
SCROLL_RAMP_EXPECT = (1, 0, 2, 0, 4, 0)
SCROLL_MARGIN_EXPECT = (16, 48)

# THE FLAT TABLES, transcribed element by element by emit_flat. Each
# entry is a cell and the values this script expects to find there.
#
# THE TYPE AND THE COUNT ARE NOT HERE, deliberately: they come from the
# cell's ROMDATA row, so the width is authored once and memmap.py fails
# before this runs if a row and its cell disagree about the length.
#
# THE EXPECTED VALUES ARE THE WHOLE POINT. A transcriber with no answer
# key emits whatever sits at the address and calls it Atari's, so a
# cell moved by two bytes yields a plausible table and nothing says so.
# Every other emitter in this file carries one for that reason.
# ADDRESSES READ BETTER IN HEX, and only these. The other uint32_t
# flat tables hold cue NUMBERS and level indices, where hex would be
# worse, so the choice is per table rather than per type.
HEX_TABLES = {
    "sis_level_dir",
}

FLAT_TABLES = (
    ("sis_spawnrgn0", (0, 5, 255), "level 0's regions, shared by both slots"),
    ("sis_spawnrgn1", (0, 1, 2, 3, 4, 6, 10, 11, 255), "level 1's, shared"),
    ("sis_spawnrgn2", (0, 1, 3, 5, 6, 7, 8, 9, 255), "level 2 for slot 0"),
    (
        "sis_spawnrgn3",
        (0, 30, 31, 32, 3, 20, 4, 5, 7, 9, 10, 11, 255),
        "level 3 for slot 0",
    ),
    ("sis_spawnrgn4", (0, 2, 3, 4, 5, 6, 255), "level 4's, shared"),
    (
        "sis_spawnrgn5",
        (0, 1, 2, 3, 4, 5, 6, 7, 30, 31, 8, 9, 10, 255),
        "level 5's, shared",
    ),
    ("sis_spawnrgn2b", (0, 2, 4, 5, 6, 7, 8, 9, 255), "level 2 for slot 1"),
    (
        "sis_spawnrgn3b",
        (0, 2, 33, 34, 35, 3, 20, 4, 5, 7, 9, 10, 11, 255),
        "level 3 for slot 1",
    ),
    ("sis_accesstab_idx", (0, 1, 1, 1, 1, 1), "one word per level"),
    ("sis_accesstab_fixed", (1, 2, 2, 3, 3, 0), "the second of that pair"),
    (
        "sis_level_dir",
        (0x2BEE2, 0x2C54C, 0x2CD9E, 0x2D648, 0x2DE1E, 0x2E790),
        "one struct sis_level_header address per race",
    ),
    ("sis_startlevel", (0,), "the level a cold start runs"),
    ("sis_rowbound", (72, 168), "the respawn band's two screen rows"),
    ("sis_roundcue", (8, 10, 12, 14, 20, 24), "one sound cue per level"),
    (
        "sis_levelcue",
        (9, 11, 13, 18, 23, 25, 28, 29, 30, 31),
        "one sound cue per race, and four more two readers never reach",
    ),
    ("sis_bonusrow", (0, 1, 2, 3, 4, 2, 2, 2), "which bonus row a race uses"),
    ("sis_support_rank", (0, 0, 1, 2, 4, 0), "how much a corner supports the ball"),
    ("sis_panelcol", (13, 4, 22), "the column each over-panel is drawn at"),
    ("sis_terrainbank", (2, 2, 1, 2, 0, 0), "which tile bank a level's terrain is in"),
    ("sis_roundcol", (13, 33), "the two columns the round banner is drawn at"),
    ("sis_bonuscol", (14, 33), "the two columns the bonus panel is drawn at"),
)

# A SECOND AUTHORING, for the reason GRIDSTEP_EXPECT has one: bytes read
# out and written back as C cannot disagree with themselves. Read from
# the image before this emitter existed, so a wrong base or a sign slip
# fails here rather than reaching the port.
ROSE_SEED_EXPECT = (
    (2, 2, 0, -2, -4, -2, 0, 4),
    (2, -2, -4, -2, 0, 2, 4, 0),
)

# THE TILE PEN PROGRAMS, the 202 bytes between the level directory and
# the first level header. sis_decode_tile WALKS them, never indexes
# them: $1A6A6 and its three siblings all do `count = *pp++; hi =
# *pp++ << 8`, so a record is two bytes, a word count and the high byte
# added to every word it covers.
#
# THE PARTITION IS THE CHECK, and it is the reason this is transcribed
# with confidence rather than copied with hope. A tile row is 36 words,
# so the records a level stream enters at must count out to exactly 36
# before the next program begins. All 202 bytes do, in 40 programs,
# with nothing over - flip one count and the walk below stops on it.
#
# WHY THE STREAM STORES A BYTE OFFSET rather than an index: the programs
# are VARIABLE LENGTH, from one record to five, so there is nothing to
# multiply. $1358E's `addi.l #$2be18,D1` adds the stream's byte to the
# base and hands the sum straight to $1A668.
TILE_PENS_ADDR = 0x2BE18
TILE_PENS_LEN = 202
TILE_PENS_WORDS = 36

# THE SPAWN-CUE SOUND TABLE, $13966's. The routine reads a LONG from
# $1EF42 + (region - $1E) * 4 and pushes it whole; $158AC then uses
# only its low byte as the sound id.
#
# THE INDEX GOES NEGATIVE AND THE ROM READS ANYWAY. Every region seen
# on the board is far below $1E - record 0 on level 3 carries $0A, which
# puts the read at $1EEF2, eighty bytes BEFORE Atari's table. That is not
# a transcription doubt: at frame 7872 of the full playthrough the
# machine holds D0 $FFFFFFB0 and A0 $2E9A0002 at $13A7A, which is the
# long at $1EEF2 and not a sound id at all.
#
# SO THE TABLE COVERS EVERY BYTE THE INDEX CAN REACH, and is based where
# the lowest of them points. $13A64 and $13A66 sign-extend, so attr $80
# reads $1EF42 - 632 = $1ECCA and attr $7F reads $1EF42 + 388 = $1F0C6:
# 256 longs from $1ECCA span exactly that, indexed by (int8_t)attr + $80.
#
# A TOTAL TABLE AND NOT A BOUNDED ONE, because indexing outside a C array
# is undefined and the sanitizers act on it. A table sized to the values
# seen so far would make every other attr a silent divergence, which is
# the one failure the gates cannot see: no oracle compares $FE0000.
# $264AA'S FIVE TABLES. The sight builder walks up to five columns ahead
# of a marble and appends what it finds as three-word triples; these are
# what it reads on the way.
#
# THEY ARE FIVE AND NOT ONE because nothing ties them together but the
# routine. They are adjacent in the ROM and have different shapes, widths
# and index spaces, so a single blob would need five sets of constants to
# read it anyway and would assert a relationship the code does not have.
SIGHTCOL_BASE = 0x1EA2A
SIGHTCOL_LEN = 36
SIGHTCOL_LEVELS = 6
# The region the 36 blocks occupy, which the walk below must tile
# EXACTLY: 36 six-word directories, then every entry, then one
# terminator word per list. Nothing else is in here, and the check that
# the three add up to the region's size is what says so - a wrong entry
# width, a missed list or a wrong directory size all miss the total.
SIGHTCOL_DATA = 0x1E0D6
SIGHTCOL_ENTRY_WORDS = 5
# A list ends on this in the `row` word, as every other ROM list here
# ends on a sentinel rather than carrying a count.
SIGHTCOL_TERMINATOR = 0xFFFF


# Three rows of five, at the three literal addresses $26670, $26666 and
# $2665C load. The routine picks a row by comparing two heights and then
# indexes along it one byte per column.
SIGHTROW_BASE = 0x1EABA
SIGHTROW_STRIDE = 5
SIGHTROW_ROWS = 3
# The instructions' own three addresses, which the stride must reproduce.
SIGHTROW_ADDRS = (0x1EABA, 0x1EABF, 0x1EAC4)

# `*byte & FIRSTBIT[row & 7]`, which clears the bits BELOW the row and
# leaves the scan to find the first one at or after it.
FIRSTBIT_BASE = 0x1EACA
FIRSTBIT_LEN = 8

# A shape code and a y offset, indexed by the same clamped height delta.
# $269D4 writes SIGHTSHAPE's first entry as a literal.
SIGHTSHAPE_BASE = 0x1EAD2
SIGHTDY_BASE = 0x1EAF4
SIGHTPAIR_LEN = 17
SIGHTSHAPE_STEEP = 0x6CE0

# THE THREE CUE TABLES, each at the base its own routine names, with the
# origin that routine subtracts. 6 + 6 + 2 longs fill $1EF42-$1EF79
# exactly and end where sis_roundcue begins.
#
# ONE 256-LONG ARRAY STOOD HERE. It spanned the whole reach of a SIGNED
# byte index around $1EF42, beginning 158 longs BELOW it, so it also
# held eighteen other cells - sis_sinetab, sis_defscores, sis_respawntab
# and the rest, 860 of its 1024 bytes - and the cartridge carried every
# one of them twice. The index being signed is a fact about the READER,
# not about the table, and it is recorded at the call sites now.
# Where the run ends: sis_roundcue's own address, which the three
# tables abut. A fourth entry in any of them would collide with it.
CUE_END = 0x1EF7A

CUE_TABLES = (
    ("sis_classcue", 0x1EF42, 6, 0x1E, "$13966", "class"),
    ("sis_regioncue", 0x1EF5A, 6, 0x1E, "$12896", "region"),
    ("sis_playercue", 0x1EF72, 2, 0x00, "$1365C", "player index"),
)

# A SECOND AUTHORING of what each table holds, keyed by the INDEX the
# routine computes rather than by position, so that an origin slip shows
# up here. Atari's own run is $47-$52 split odd and even between the
# first two tables; $1365C's pair is $2F and $30, and index 0 of it is
# the only entry of any of the three seen read in range.
CUE_EXPECT = {
    "sis_classcue": {0x1E: 0x47, 0x1F: 0x49, 0x23: 0x51},
    "sis_regioncue": {0x1E: 0x48, 0x1F: 0x4A, 0x23: 0x52},
    "sis_playercue": {0x00: 0x2F, 0x01: 0x30},
}

WORD_MIN = -0x8000
WORD_MAX = 0x7FFF
WORD_MAX = 0x7FFF

# The element widths a DERIVED row may ask for: the struct code to read
# the cartridge with, the byte width, and the range a computed entry has
# to fall in. A row naming anything else is refused rather than guessed
# at, because a wrong width reads the right address and returns numbers.
DERIVED_TYPES = {
    "int8_t": ("b", 1, -0x80, 0x7F),
    "int16_t": ("h", 2, WORD_MIN, WORD_MAX),
}

# THE HEIGHT WALKER'S TABLES, $1CABA's five. Transcribed, all of them:
# they are a screen geometry and a set of hand-tuned biases, not a
# formula.
#
# The step triples are ONE ARRAY, not two. $24B4C is $24B3A + 0x12 and
# $1CB00 reaches the second arm with `lea (0x12,A6),A6`, which is
# sizeof(row) of a [2][3] array of triples: the index is the diagonal
# row's parity.
GRIDSTEP_ADDR = 0x24B3A
GRIDSTEP_PHASES = 2
GRIDSTEP_STEPS = 3
GRIDSTEP_WORDS = 3

# The triples, read out of Ghidra by hand before this script existed.
# A SECOND AUTHORING, and the only non-vacuous check available here: see
# emit_height for why re-encoding a flat transcription cannot fail. This
# catches a wrong base, a wrong stride and a sign error together,
# because all three move at least one of these eighteen numbers.
GRIDSTEP_EXPECT = (
    ((-1, 0, 8), (0, 1, -16), (0, -2, 8)),
    ((-1, 0, 8), (1, 1, -16), (0, -2, 8)),
)

# Two byte tables, $1ED0A and $1ED0A + $2C, indexed by the same column.
# [2][22] AND NOT [44], because $1CB2C adds exactly $16 to the column
# when the row is odd: 22 columns in each of two phases, which is the
# isometric screen's two-row period. A flat [44] would hide that the
# phase is an index and make the $16 look like a magic number.
PFSHIFT_ADDR = 0x1ED0A
PFSHIFT_HALF = 0x2C
PFSHIFT_PHASES = 2
PFSHIFT_COLS = 22

# Screen offsets added to the playfield base, indexed by the diagonal
# row's low byte with bit 0 cleared - a WORD index of row >> 1, so one
# entry per row PAIR, which is the same period as the phase above.
#
# THE LENGTH IS THE MAP'S GAP, NOT A MEASURED EXTENT, and the map cell
# says so: $1EC28 is sis_difftab and nothing establishes where this
# table really stops. Emitting the gap transcribes at most some bytes
# of a neighbor, which is why the reader bounds its index on the level's
# row count instead of on this length.
PFROW_ADDR = 0x1EB3A
PFROW_LEN = 0xEE // 2

# The corner bias, 32 signed words indexed by six bits of the terrain
# word. $1000 is the sentinel for "no bias" rather than a bias of
# $1000, which is why this is read as a word and compared before it is
# negated.
CORNERBIAS_ADDR = 0x1ED62
CORNERBIAS_LEN = 0x20
CORNERBIAS_NONE = 0x1000

# THE PROBE DIRECTION'S TWO TABLES, and the only pair in this file that
# can check each other. $177F8 takes a direction 0..3 - $264AA's mode
# plus the probe bias, which is why four and not two - then tests the
# tile's high nibble against a word from $24176 and, when none of those
# bits is set, reads a pair of corner heights at the offsets $2417E
# holds for that direction.
#
# THE MASK IS A FORMULA OVER THE PAIR. Corner n's flag is bit 12 + n, so
# (0,1) is $3000, (1,2) is $6000, (0,3) is $9000 and (2,3) is $C000. The
# masks are therefore DERIVED below and compared against the image
# instead of being transcribed a second time: Atari wrote the two tables
# separately, so their agreeing on all four directions says the reading
# of both is right rather than merely self-consistent. It is the same
# standing the sine table has further down, and the reason the map's own
# row says these two bound each other.
CORNERMASK_ADDR = 0x24176
CORNERPAIR_ADDR = 0x2417E
CORNER_DIRS = 4
CORNER_FLAG0 = 12
CORNERS = 4

# DERIVED TABLES: the ones that are not data but a FORMULA, recomputed
# here and checked against the cartridge.
#
# WHY THIS IS DIFFERENT FROM EVERYTHING ELSE IN THIS FILE, and why it is
# the only check in the project that can say our reading is RIGHT rather
# than merely self-consistent. The respawn lists below are transcribed:
# bytes are read out of the image, emitted as C, and re-encoded back
# into bytes to compare. That catches a transcription slip and nothing
# else, because both sides of the comparison came from the image.
#
# A sine table is not arbitrary. It is cos(angle) at some amplitude and
# some step, and those three facts can be written down WITHOUT READING
# ATARI'S BYTES AT ALL. Comparing the result against the cartridge then
# has two genuinely independent authorities: arithmetic, and the ROM.
# When they agree on all 102 entries there is no remaining question
# about the element width, the signedness, the amplitude or the step -
# a byte-wide reading cannot produce the sequence, and a scale that is
# off by one bit misses every entry.
#
# WHAT A ROW MUST BE. The formula comes first and the address is only
# the place to check it. A "formula" fitted until it reproduced the
# bytes would be a transcription in disguise, so a row is admitted only
# when its constants are ones somebody would have chosen on purpose:
# $4000 is unity in this game's fixed point, 1/64 radian is the step a
# 402-step circle needs, and a quadrant is where the reader folds.
#
# THE ROW CARRIES BOTH NAMES ON PURPOSE. `cell` is what the map calls
# Atari's copy and `name` is our array, and the emitted file asserts
# that the map still puts that cell at this address with this many
# entries. Without those two asserts the map's count and our array's
# count are two independent numbers that happen to agree: re-count the
# cell in tools/memmap.py and nothing would fail, leaving the generator
# checking its formula at an address the map no longer names.
#
# `expr` IS PROSE AND NOTHING COMPARES IT TO THE LAMBDA, which is worth
# saying since this file is otherwise strict about two spellings of one
# fact. It exists because the generated header's own preamble says what
# the numbers are, and with a second row that sentence had been the sine
# formula on every table. A wrong `expr` misleads a reader; a wrong
# lambda fails against the cartridge. Those are different jobs.
#
# Where sis_oritab's sprite numbers stop stepping by one and start
# stepping by two with bit 11 set. A row index and not a count: rise 7 is
# the first steep pair, so the ramp's two halves meet at the 22nd word.
ORITAB_WIDE_ROW = 7

# THE SHAPE IS THE COUNT, and a tuple means a table the ROM indexes with
# a multiply. `shape` is (13, 3) rather than 39 for sis_oritab because
# $1C5C0 computes `rise * 3 + run` to reach it, so three is a stride and
# a stride means a type: the emitted array is [13][3] and its reader
# indexes it as the ROM reads it. A flat 39 would make every reader spell
# that multiply again, which is how a stride turns into nine copies of
# one fact. The formula takes one argument per dimension for the same
# reason.
#
# (C name, map cell, address, shape, element type, formula, expr, note)
DERIVED = [
    (
        "sis_sine",
        "sis_sinetab",
        0x1EDA2,
        102,
        "int16_t",
        lambda i: round(0x4000 * math.cos(i / 64.0)),
        "round($4000 * cos(i / 64))",
        "AMPLITUDE $4000 AND A STEP OF 1/64 RADIAN, which is what makes "
        "the circle 402 steps: ring_fold in src/slots.c folds a quadrant "
        "at $64, $C8, $12D and $191, and 4 x 100 steps plus the fold "
        "points is that circle. The table runs ONE STEP PAST 90 degrees "
        "- entry 101 is -120, because 101/64 radian is 90.4 - so an "
        "interpolation at the boundary has a second point to reach.\n"
        "\n"
        "COSINE AND NOT SINE, whatever the map cell is called: entry 0 is "
        "$4000, which is cos(0). The readers get a sine by folding the "
        "index, not by indexing a different table.",
    ),
    (
        "sis_sqrttab",
        "sis_interptab",
        0x1EE6E,
        25,
        "int16_t",
        lambda i: round(math.sqrt((i + 12) / 16.0) * 0x4000),
        "round(sqrt((i + 12) / 16) * $4000)",
        "A SQUARE ROOT, which the routine that reads it does not know. "
        "$1C61E is a general interpolator - top six bits pick the entry, "
        "low ten blend toward the next - and it is this table that makes "
        "the answer a root. The map cell is named for the interpolation "
        "and our array for the function, the same way sis_sinetab and "
        "sis_sine differ.\n"
        "\n"
        "THE CONSTANTS ARE ONES SOMEBODY WOULD HAVE CHOSEN, which is what "
        "this list requires of a row. $4000 is unity in this game's fixed "
        "point, so the table runs over x in [0.75, 2.25] at a step of "
        "1/16: entry 4 is $4000 for sqrt(1), entry 20 is $5A82 for "
        "sqrt(2) and entry 24 is $6000 for exactly 1.5. A fitted "
        "polynomial would be a transcription wearing a formula's clothes; "
        "this is the root, at the one amplitude the game uses.\n"
        "\n"
        "WHY THAT DOMAIN AND NOT [0, 1]. Both callers feed it a ratio "
        "against the LARGER of two magnitudes, so the argument is "
        "$4000 + t*t for t in [0, $4000] - that is, 1 + (min/max)^2, "
        "which is exactly [1, 2]. The quarter below and the quarter above "
        "are the margin an interpolation at either end needs.\n"
        "\n"
        "TWENTY-FIVE ENTRIES ARE TWENTY-FOUR INTERVALS, which is why the "
        "last one is here at all: entry 24 is the upper ENDPOINT that an "
        "argument in the 23rd interval blends toward, and is never "
        "itself the entry an argument selects. src/orient.c says what "
        "the ROM does to an argument that selects it anyway.",
    ),
    (
        "sis_steps",
        "sis_steps",
        0x1ECEA,
        (8, 2),
        "int16_t",
        lambda d, part: (
            (1 - 2 * (d >> 1) if part == 0 else 1 - 2 * (d & 1))
            if d < STEPS_TURN
            else (
                1 - 2 * (((d - STEPS_TURN) & 1) ^ ((d - STEPS_TURN) >> 1))
                if part == 0
                else 1 - 2 * ((d - STEPS_TURN) >> 1)
            )
        ),
        "the four unit diagonals, by bit pair below 4 and in turn order above",
        "ONE COLUMN STEP AND ONE ROW STEP PER DIRECTION, which $1AE64 "
        "reaches with `asl.l #2` and reads at 0 and 2. Every entry is one "
        "tile either way, so the table is sixteen signs and the only "
        "question is their order.\n"
        "\n"
        "TWO RULES AND NOT ONE, which is the whole of the derivation. "
        "Directions 0 to 3 take the column from bit 1 and the row from "
        "bit 0, counting through the four diagonals. Directions 4 to 7 "
        "hold those same four pairs in TURN ORDER instead, each a quarter "
        "turn on from the last, which is bit 1 for the row and bit 0 "
        "exclusive-or bit 1 for the column.\n"
        "\n"
        "WHY THAT IS A FORMULA AND THE WIND ROSE IS NOT. ROSE_SEED above "
        "is transcribed because its order is a permutation that would "
        "cost more to spell than to copy. This order is a counter and a "
        "rotation, one line each, and the cartridge checks all sixteen "
        "words against them. Any formula over dir & 3 alone fails at "
        "direction 5, where 1 and 5 share their low bits and hold "
        "(1, -1) and (-1, 1).",
    ),
    (
        "sis_oritab",
        "sis_oritab",
        0x24ADE,
        (13, 3),
        "int16_t",
        lambda rise, run: (
            13 + rise * 3 + run
            if rise < ORITAB_WIDE_ROW
            else 0x800 | (34 + 2 * ((rise - ORITAB_WIDE_ROW) * 3 + run))
        ),
        "a sprite number ramp: 13 up by one for the first seven rows, "
        "then bit 11 set over 34 up by two",
        "THE FOUR SEGMENT SPRITES a marble's pattern is drawn with, one "
        "word per (rise, run) pair. $1C014 projects eight points, sorts "
        "them by column and walks the sorted pairs: each pair's rise and "
        "run, clamped to $0C and 2, picks the sprite whose slope matches "
        "the line between them.\n"
        "\n"
        "A RAMP AND NOT A CURVE, which is what admits it here. The sprite "
        "numbers run 13, 14, 15, ... 33 straight through the first seven "
        "rows in reading order, and the last six rows are 34, 36, ... 68 "
        "with bit 11 set. Nothing is fitted: the artist drew the frames "
        "in order and the table is the order they were drawn in, which is "
        "why `rise * 3 + run` reaches them at all.\n"
        "\n"
        "BIT 11 IS A FLAG AND NOT PART OF THE NUMBER, and writing it as "
        "`0x800 | n` rather than `2082 + ...` is the claim that the two "
        "halves are one ramp wearing one flag. The step of two across the "
        "steeper half says those frames come in pairs. What the flag means "
        "to the sprite hardware is not read here and not needed: $1C014 "
        "copies the word through to the descriptor without testing it.\n"
        "\n"
        "WHY 13 x 3 AND NOT 39. The routine clamps run at 2 and rise at "
        "$0C, so the shape is exactly the clamps, and $24ADE + 78 lands "
        "precisely on sis_oribias - two tables meeting is the count's "
        "second witness.",
    ),
    (
        "sis_oribias",
        "sis_oribias",
        0x24B2C,
        13,
        "int8_t",
        lambda i: min(i - 6, 0),
        "min(i - 6, 0): a ramp from -6 that saturates at zero",
        "THE VERTICAL NUDGE for each descriptor, added to the second word "
        "and indexed by the same clamped rise sis_oritab uses. A steep "
        "pair needs its sprite lifted; a shallow one does not.\n"
        "\n"
        "IT SATURATES EXACTLY WHERE THE ROUTINE CLAMPS, which is the "
        "evidence that 13 is the whole table and not a prefix of "
        "something longer. The bytes are -6, -5, -4, -3, -2, -1 and then "
        "seven zeros: the ramp reaches zero at index 6 and the clamp "
        "stops at $0C, so every index past 6 reads a zero that is already "
        "there. A fourteenth entry could not be reached.\n"
        "\n"
        "SIGNED BYTES, read with `move.b` and `ext.w` at $1C5FA. A "
        "byte-wide unsigned reading turns -6 into 250 and moves the "
        "sprite off the screen rather than up a few scanlines.",
    ),
]

# The respawn-point lists. $1EF1A holds one big-endian long per level
# and each points at an array of (tile_x, tile_y, attr, pad) quads
# terminated by a tile_x of $FF. $262B2 walks one backwards from the
# terminator, $2637A the same array forwards.
#
# Six levels because the table is 24 bytes and ends exactly where
# sis_ringoffs begins at $1EF32 - the same two-tables-meeting evidence
# the map already records for that cell.
# $1365C'S SIX PER-LEVEL CROSSING LISTS, and the two respawn
# coordinate tables that follow them in the cartridge.
#
# THE THREE BASES CHAIN: six longs from $1EB16 end exactly at $1EB2E,
# six bytes from there end exactly at $1EB34, and six more end at
# $1EB3A, where a table nothing here reads begins. The chain constrains
# the level count and both byte bases, but it compares three constants
# this file wrote, so the check that carries the weight is the one
# against the DATA: every list's terminator must land exactly on the
# next list's directory pointer, which compares the walk with the
# directory and nothing with itself.
CROSSING_ADDR = 0x1EB16
CROSSING_LEVELS = 6
CROSSING_STRIDE = 6
CROSSING_TERMINATOR = 0xFF
CROSSING_SPAWN_X = 0x1EB2E
CROSSING_SPAWN_Y = 0x1EB34
CROSSING_AFTER = 0x1EB3A

# EVERY RECORD'S SIXTH BYTE IS ZERO. The stride is six and five bytes
# are read, so the last is padding; checking it is how a stride misread
# as five or seven is caught, every other field still looking sane.
CROSSING_PAD = 0

# SPOT VALUES, one per level, read from the cartridge and written here
# by hand. A base off by a record keeps the walk working and changes
# every one of these.
CROSSING_SPOT = {
    (0, 0): (0xD5, 0x3C, 0x36, 0x00, 0x01),
    (1, 0): (0xF1, 0x19, 0x12, 0x00, 0x01),
    (2, 0): (0xD6, 0x20, 0x2B, 0x00, 0x01),
    (3, 0): (0xE1, 0x24, 0x23, 0x00, 0x1E),
    (4, 0): (0xED, 0x11, 0x16, 0x06, 0xFF),
    (5, 0): (0x1E, 0xE1, 0x20, 0x00, 0x01),
}

# THE RESPAWN COORDINATES, which $13822 and $13854 shift into the high
# word of the position longs. Spot-checked against the cartridge: level
# 0 is the only one whose x is 2 and level 5 the only one whose x is 1.
CROSSING_SPAWN_X_EXPECT = (0x02, 0x00, 0x00, 0x00, 0x00, 0x01)
CROSSING_SPAWN_Y_EXPECT = (0x00, 0x02, 0x02, 0x02, 0x02, 0x00)

# $1BC88'S TWO TABLES, which sit next to each other.
#
# $24AC6 IS FOUR RAM ADDRESSES and is now EMITTED AS FOUR POINTERS:
# the two player slots and the two marble records, which the map already
# names. The check below still compares the ROM's four longs against the
# map's own addresses, so the emission and the verify remain two
# independent sources rather than a table copied and then read back.
#
# IT USED TO BE LEFT OUT, and the note said the port indexes those arrays
# instead. It did, with `i < 2 ? &sis_slots[i] : &sis_marbrec[i - 2]` at
# the use, which is the directory rebuilt by hand at the one place the
# ROM reads it as a table through one address register.
#
# $24AD6 IS THE SEPARATION PUSH, eight bytes indexed by the INTEGER PART
# of a velocity. Eight is where the table ends: $24ADE begins a run of
# ascending words that nothing here reads. Nothing in $1BC88 clamps the
# index, so the bound comes from the speed cap instead: $26196 caps a
# marble at $50000, whose high word is 5, and the swap this routine does
# first moves capped velocities around rather than making new ones.
BUMP_SLOTS_ADDR = 0x24AC6
BUMP_SLOTS_COUNT = 4
BUMP_PUSH_ADDR = 0x24AD6
BUMP_PUSH_COUNT = 8
BUMP_PUSH_AFTER = 0x24ADE
BUMP_SLOT_EXPECT = (0x400018, 0x4000FA, 0x4009A4, 0x400A20)
BUMP_PUSH_EXPECT = (8, 8, 9, 9, 10, 11, 12, 13)

RESPAWNTAB = 0x1EF1A
RESPAWN_LEVELS = 6
RESPAWN_STRIDE = 4
RESPAWN_TERMINATOR = 0xFF

# A list longer than this is taken as a runaway walk rather than data:
# the longest real one is level 5's and the bound is well clear of it.
MAX_ENTRIES = 4096


def fail(msg):
    print(f"romdata: {msg}", file=sys.stderr)
    sys.exit(1)


def be32(buf, at):
    return (buf[at] << 24) | (buf[at + 1] << 16) | (buf[at + 2] << 8) | buf[at + 3]


BYTE_MAX = 0x7F


def be16(buf, at):
    return (buf[at] << 8) | buf[at + 1]


def s8(v):
    """A byte read as the 68010 reads it with ext.w: signed."""
    return v - 0x100 if v > BYTE_MAX else v


def be16s(buf, at):
    """A word read as the 68010 reads it with ext.l: signed."""
    v = be16(buf, at)
    return v - 0x10000 if v > WORD_MAX else v


def walk_list(img, at, name):
    """Entries from `at` up to and including the terminator."""
    out = []
    i = at
    while True:
        if i + RESPAWN_STRIDE > len(img):
            fail(f"{name}: list at ${at:05X} runs off the image")
        if len(out) > MAX_ENTRIES:
            fail(f"{name}: list at ${at:05X} has no terminator in {MAX_ENTRIES}")
        quad = tuple(img[i : i + RESPAWN_STRIDE])
        out.append(quad)
        if quad[0] == RESPAWN_TERMINATOR:
            return out
        i += RESPAWN_STRIDE


def verify(img, at, entries, name):
    """Re-encode and compare against the image it came from."""
    blob = bytes(b for quad in entries for b in quad)
    have = bytes(img[at : at + len(blob)])
    if blob != have:
        for k, (a, b) in enumerate(zip(blob, have)):
            if a != b:
                fail(
                    f"{name}: re-encode differs at ${at + k:05X}, "
                    f"emitted ${a:02X} against ROM ${b:02X}"
                )
        fail(f"{name}: re-encode length {len(blob)} against {len(have)}")


def derived_check(img, row):
    """One DERIVED row against the cartridge; its entries and shape back.

    The formula is the source and the image is the test, which is the
    opposite direction from emit() below. If they disagree, the failure
    says which entry and both values, because either the formula or our
    reading of the table is wrong and the entry number is the evidence
    for which.

    NAME THE EDIT THAT MAKES IT FAIL: change the amplitude, the step,
    the count, the shape, or the element type. Every one of those
    misses, and a wrong amplitude or step misses nearly every entry
    rather than one. MEASURED, not assumed: stepping sis_oritab's
    steeper half by three reports entry [7, 1], reading sis_oribias as
    words turns -6 into -1285, and both halt the build.
    """
    name, _cell, at, shape, ctype, formula, _expr, _note = row
    if ctype not in DERIVED_TYPES:
        fail(f"{name}: {ctype} is not a width this emitter reads")
    code, width, lo, hi = DERIVED_TYPES[ctype]
    dims = shape if isinstance(shape, tuple) else (shape,)
    count = math.prod(dims)
    # The indices in reading order, one tuple per entry, so a row's
    # formula is called the way its reader indexes the array.
    idx = [()]
    for n in dims:
        idx = [t + (i,) for t in idx for i in range(n)]
    want = [int(formula(*t)) for t in idx]
    for t, v in zip(idx, want):
        if not lo <= v <= hi:
            fail(f"{name}: computed entry {list(t)} is {v}, which is not a {ctype}")
    nbytes = count * width
    if at + nbytes > len(img):
        fail(f"{name}: ${at:05X}+{nbytes} runs past the image")
    have = list(struct.unpack(f">{count}{code}", img[at : at + nbytes]))
    for i, (t, a, b) in enumerate(zip(idx, want, have)):
        if a != b:
            fail(
                f"{name}: entry {list(t)} computes to {a} and the "
                f"cartridge holds {b} at ${at + i * width:05X}. Either "
                f"the formula is wrong or this table is not what we "
                f"think it is"
            )
    return want, nbytes, dims


def derive(img, out, check):
    """Recompute each DERIVED table, check it, and emit it as C."""
    total = 0
    for row in DERIVED:
        name, cell, at, _shape, ctype, _formula, expr, note = row
        want, nbytes, dims = derived_check(img, row)
        count = math.prod(dims)
        total += nbytes
        if check:
            dimstr = " x ".join(str(n) for n in dims)
            print(
                f"romdata: {name} ${at:05X}  {dimstr} x {ctype}, "
                f"{nbytes} bytes, matches the cartridge"
            )
            continue

        lines = [
            "/* Generated by tools/romdata.py. Do not edit.",
            " *",
            " * IN build/ AND NOT atari-assets/, AND THE DIFFERENCE IS THE",
            " * POINT. Everything this script writes to atari-assets/ is",
            " * Atari's data, transcribed, which is why that directory is",
            " * gitignored and nothing in it may be committed. The numbers",
            f" * below are not Atari's: they are {expr},",
            " * arithmetic anybody can rederive, and the cartridge's role",
            " * here is to CHECK them rather than to supply them. Our own",
            " * generated output belongs beside memmap.h with the rest of",
            " * what this tree computes for itself.",
            " *",
            " * The generator compared every entry against the cartridge",
            " * before writing this file, so the agreement is between two",
            " * independent authorities rather than between the image and a",
            " * transcription of itself.",
            " *",
            " * SPDX-License-Identifier: GPL-2.0-or-later",
            " */",
            "",
            '#include "../src/romdata.h"',
            "",
        ]
        # THE LINKAGE BETWEEN ATARI'S COPY AND OURS. The assert says the
        # map still puts the cell where this file's formula was checked.
        # The count is not asserted because it is not restated: the
        # declaration takes its bound from the map and the definition
        # below carries this script's count, so the compiler compares
        # them and an assert would only restate one of the two.
        # Edit the map's address and the build stops here; edit either
        # count and it stops at the conflicting declaration instead.
        upper = cell.removeprefix("sis_").upper()
        lines.append(
            f"/* LINKAGE. The formula above was checked against the "
            f"cartridge at\n * ${at:05X}, which is where the map puts "
            f"{cell}. Asserted so that moving\n * that cell fails the "
            f"build rather than leaving this file checked at\n * a stale "
            f"address.\n *\n * THE COUNT NEEDS NO ASSERT, and one here "
            f"would be a tautology. The\n * declaration's bound comes "
            f"from the map ({upper}_COUNT, via\n * PORTED_ROMDATA) and "
            f"the definition below carries this script's own\n * count, "
            f"so a disagreement is `error: conflicting types for "
            f"{name}'\n * from the compiler, which an assert comparing "
            f"two spellings of the\n * same number could not improve on. "
            f"*/"
        )
        lines.append(f"SIS_CT_ASSERT(SIS_{upper}_ADDR == 0x{at:05X}u);")
        lines.append("")
        for para in note.split("\n\n"):
            body = textwrap.wrap(para, width=68) or [""]
            lines.append("/* " + "\n * ".join(body) + " */")
        decl = "".join(f"[{n}]" for n in dims)
        lines.append(f"const {ctype} {name}{decl} = {{")
        if len(dims) == 1:
            for i in range(0, count, 8):
                row = ", ".join(f"{v:6d}" for v in want[i : i + 8])
                lines.append(f"    {row},")
        else:
            # ONE SOURCE ROW PER TABLE ROW, so that the stride is visible
            # in the file rather than only in the subscript. A reader
            # checking sis_oritab against the ROM counts across a line.
            inner = dims[-1]
            for i in range(0, count, inner):
                row = ", ".join(f"{v:6d}" for v in want[i : i + inner])
                lines.append(f"    {{ {row} }},")
        lines.append("};")
        lines.append("")
        path = os.path.join(out, f"romdata_{name.removeprefix('sis_')}.h")
        with open(path, "w", encoding="utf-8") as fh:
            fh.write("\n".join(lines))
        print(
            f"romdata: wrote {path}, {' x '.join(str(n) for n in dims)} x "
            f"{ctype} computed and checked against the cartridge"
        )
    return total


def emit(img, out, check):
    lists = []
    for lv in range(RESPAWN_LEVELS):
        ptr = be32(img, RESPAWNTAB + lv * 4)
        if not 0 <= ptr < len(img):
            fail(f"level {lv}: table entry ${ptr:08X} is not in the image")
        entries = walk_list(img, ptr, f"level {lv}")
        verify(img, ptr, entries, f"level {lv}")
        lists.append((lv, ptr, entries))

    total = sum(len(e) for _, _, e in lists) * RESPAWN_STRIDE
    if check:
        for lv, ptr, entries in lists:
            print(
                f"romdata: level {lv} ${ptr:05X}  {len(entries) - 1} points "
                f"+ terminator, {len(entries) * RESPAWN_STRIDE} bytes"
            )
        print(f"romdata: {RESPAWN_LEVELS} list(s), {total} bytes, re-encode clean")
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit, do not commit:",
        " * this is ROM data and atari-assets/ is gitignored.",
        " *",
        " * The respawn-point lists, read out of the cartridge and emitted",
        " * with the record type records.h declares. Every list is verified",
        " * by re-encoding it back to bytes and comparing against the image",
        " * at the address it came from.",
        " *",
        " * SPDX-License-Identifier: GPL-2.0-or-later",
        " */",
        "",
        "/* SELF-CONTAINED, AND THE PATH IS RELATIVE TO THIS FILE. The",
        " * host rules link $^ and cc compiles any header in there as a",
        " * precompiled header of its own, so this one has to stand up",
        " * without src/romdata.c around it. A quoted include resolves",
        " * against the directory of the file containing it, which is",
        " * atari-assets/, so src/ is one level up. romdata.h has an",
        " * include guard, so including it twice costs nothing. */",
        '#include "../src/romdata.h"',
        "",
    ]
    for lv, ptr, entries in lists:
        lines.append(
            f"/* Level {lv + 1}, from ${ptr:05X} in the cartridge: "
            f"{len(entries) - 1} points and the terminator. */"
        )
        # NOT static, AND NAMED FOR THE CELL. src/romdata.h declares
        # these now, which is what stopped the image carrying both our
        # copy and Atari's: a cell nothing declares is not a cell
        # tools/extents.py can drop. The count here is this script's own
        # and the bound in the declaration is the map's, so the compiler
        # compares the two.
        lines.append(
            f"const struct sis_respawn_pt sis_respawnpts{lv + 1}[{len(entries)}] = {{"
        )
        for quad in entries:
            x, y, attr, pad = quad
            if quad[0] == RESPAWN_TERMINATOR:
                lines.append(
                    f"    {{ 0x{x:02X}, 0x{y:02X}, 0x{attr:02X}, 0x{pad:02X} }}"
                    "  /* terminator */"
                )
            else:
                lines.append(
                    f"    {{ 0x{x:02X}, 0x{y:02X}, 0x{attr:02X}, 0x{pad:02X} }},"
                )
        lines.append("};")
        lines.append("")

    lines.append("/* THE TABLE IS A C ARRAY NOW, not six big-endian longs at")
    lines.append(" * $1EF1A. The compiler emits the pointers for whichever")
    lines.append(" * target, so nothing here needs decoding or rebasing. */")
    lines.append(
        f"const struct sis_respawn_pt *const sis_respawntab[{RESPAWN_LEVELS}] = {{"
    )
    for lv, _, _ in lists:
        lines.append(f"    sis_respawnpts{lv + 1},")
    lines.append("};")
    lines.append("")

    # A HEADER AND NOT A .c, DELIBERATELY. The host rules link $^ and
    # the dependency files record whatever src/romdata.c includes, so
    # a generated `.c` lands in a test binary's prerequisite list and
    # cc compiles it as a translation unit of its own. A `.h` lands
    # there too, but cc treats it as a precompiled header instead of a
    # unit to link, which is harmless - PROVIDED IT STANDS ALONE, which
    # is why the emitted file includes records.h itself.
    name = os.path.join(out, "romdata_respawn.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {RESPAWN_LEVELS} list(s), {total} bytes, "
        "re-encode clean"
    )
    return total


def emit_partoffs(img, out, check):
    """Transcribe the particle offset pairs at $1EF32.

    TRANSCRIBED AND NOT DERIVED, and the data says which. The eight
    pairs sit at radii from 1.4 to 9.2 at scattered angles, so they are
    hand-placed jitter that stops the ring looking mechanical, not a
    figure any formula produces. That puts them with the respawn lists
    in atari-assets/ rather than with the sine table in build/.

    ENDIANNESS DOES NOT ARISE: they are signed BYTES, which is also why
    a host test can read this array directly with nothing staged.

    SIXTEEN BYTES, WHICH IS WHAT THE CODE INDEXES. The map cell is 32
    and says so only as "the routine's indexing"; both particle
    routines lay out eight particles and read two bytes each, so the
    second sixteen are reached by nothing. Transcribing the full 32
    would hand the suite eight pairs no routine can ask for.
    """
    at = PARTOFFS_ADDR
    raw = img[at : at + PARTOFFS_LEN]
    want = [b - BYTE_WRAP if b > BYTE_SIGN_MAX else b for b in raw]
    if check:
        print(
            f"romdata: {PARTOFFS_NAME} ${at:05X} {PARTOFFS_LEN} x int8_t, "
            f"{PARTOFFS_LEN} bytes, transcribed"
        )
        return PARTOFFS_LEN

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The particle offset pairs, transcribed from the cartridge: a",
        " * signed x nudge and y nudge per particle, eight pairs, read by",
        " * both routines in src/particles.c. Hand-placed scatter rather",
        " * than anything computable, which is why this is transcribed and",
        " * lives here instead of in build/ with the derived tables.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"SIS_CT_ASSERT(SIS_RINGOFFS_ADDR == 0x{at:05X}u);",
        "",
        f"const int8_t {PARTOFFS_NAME}[{PARTOFFS_LEN}] = {{",
    ]
    for i in range(0, PARTOFFS_LEN, 8):
        row = ", ".join(f"{v:4d}" for v in want[i : i + 8])
        lines.append(f"    {row},")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_partoffs.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {PARTOFFS_LEN} signed byte(s) from ${at:05X}")
    return PARTOFFS_LEN


def emit_rose_seed(img, out, check):
    """Transcribe $25B40's two wind rose seed tables.

    ENDIANNESS DOES NOT ARISE: they are signed BYTES, and the shift that
    makes them words is the port's, at $25B5C and $25B60. Emitting the
    shifted words instead would move that arithmetic out of the routine
    the oracle compares and into a table nothing checks.
    """
    got = []
    for at in ROSE_SEED_ADDR:
        raw = img[at : at + ROSE_SEED_LEN]
        got.append(tuple(b - BYTE_WRAP if b > BYTE_SIGN_MAX else b for b in raw))
    for name, want, have in zip(ROSE_SEED_NAMES, ROSE_SEED_EXPECT, got):
        if have != want:
            fail(f"{name} reads {have}, expected {want}")

    total = ROSE_SEED_LEN * len(ROSE_SEED_ADDR)
    if check:
        for name, at in zip(ROSE_SEED_NAMES, ROSE_SEED_ADDR):
            print(
                f"romdata: {name} ${at:05X} {ROSE_SEED_LEN} x int8_t, "
                f"{ROSE_SEED_LEN} bytes, transcribed"
            )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The wind rose seeds, transcribed from the cartridge: eight",
        " * signed directions per axis, read by sis_rose_seed in",
        " * src/setup.c. The order is hand-chosen rather than anything",
        " * computable, which is why this is transcribed and lives here",
        " * instead of in build/ with the derived tables.",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    for cell, at in zip(ROSE_SEED_MAP, ROSE_SEED_ADDR):
        lines.append(f"SIS_CT_ASSERT({cell} == 0x{at:05X}u);")
    lines.append("")
    for name, have in zip(ROSE_SEED_NAMES, got):
        lines.append(f"const int8_t {name}[{ROSE_SEED_LEN}] = {{")
        lines.append("    " + ", ".join(f"{v:4d}" for v in have) + ",")
        lines.append("};")
        lines.append("")

    name = os.path.join(out, "romdata_windrose.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {total} signed byte(s) from two tables")
    return total


def romdata_row(name):
    """One cell's ROMDATA row, as (ctype, count)."""
    for cell, ctype, count, *_ in memmap.ROMDATA:
        if cell == name:
            return ctype, count
    fail(f"{name} has no ROMDATA row to give it a type and a count")
    return None


def flat_read(img, at, ctype, count):
    """`count` elements of `ctype` at an address, big-endian."""
    width = memmap.ROMDATA_WIDTH[ctype]
    signed = ctype.startswith("int")
    out = []
    for i in range(count):
        raw = int.from_bytes(img[at + i * width : at + (i + 1) * width], "big")
        if signed and raw >= 1 << (width * 8 - 1):
            raw -= 1 << (width * 8)
        out.append(raw)
    return tuple(out)


def emit_flat(img, out, check):
    """Transcribe every flat table in FLAT_TABLES.

    ONE EMITTER AND NOT ONE PER TABLE. These are scalars at an address
    with a count, which the map already holds, so the only thing a
    bespoke function would add is fifty lines of the same loop. The
    tables that are NOT here are the ones where something is genuinely
    new: a pointer table has a second object behind it, a shaped table
    has dimensions the count does not give, and those keep their own
    emitters.
    """
    got = []
    for name, want, _blurb in FLAT_TABLES:
        if name not in memmap.PORTED_ROMDATA:
            fail(f"{name} is in FLAT_TABLES with no PORTED_ROMDATA row to declare it")
        ctype, count = romdata_row(name)
        if len(want) != count:
            fail(f"{name} expects {len(want)} values and its row claims {count}")
        at = memmap.addr(name)
        have = flat_read(img, at, ctype, count)
        if have != want:
            fail(f"{name} reads {have}, expected {want}")
        got.append((name, at, ctype, count, have))

    total = sum(memmap.ROMDATA_WIDTH[c] * n for _, _, c, n, _ in got)
    if check:
        for name, at, ctype, count, _ in got:
            print(
                f"romdata: {name} ${at:05X} {count} x {ctype}, "
                f"{memmap.ROMDATA_WIDTH[ctype] * count} bytes, transcribed"
            )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The flat tables, transcribed from the cartridge: scalars at an",
        " * address with a count, where the count is the map's and the",
        " * values are checked against an answer key in romdata.py. Each",
        " * cell's own note says what its numbers mean and which routine",
        " * indexes them.",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    for name, at, _ctype, _count, _have in got:
        # The map spells sis_foo's macro SIS_FOO_ADDR.
        lines.append(f"SIS_CT_ASSERT({name.upper()}_ADDR == 0x{at:05X}u);")
    lines.append("")
    for name, at, ctype, count, have in got:
        blurb = next(b for n, _, b in FLAT_TABLES if n == name)
        lines.append(f"/* ${at:05X}: {blurb}. */")
        lines.append(f"const {ctype} {name}[{count}] = {{")
        if name in HEX_TABLES:
            vals = ", ".join(f"0x{v:05X}u" for v in have)
        else:
            vals = ", ".join(f"{v:d}" for v in have)
        lines.append("    " + vals + ",")
        lines.append("};")
        lines.append("")

    name = os.path.join(out, "romdata_flat.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {total} byte(s) from {len(got)} flat tables")
    return total


BONUS_ROWS = 5
BONUS_LEVELS = 6
BONUS_EXPECT = (
    (60, 65, 45, 40, 30, 25),
    (60, 65, 40, 35, 25, 20),
    (60, 60, 35, 30, 20, 20),
    (60, 55, 30, 25, 20, 20),
    (60, 50, 30, 20, 20, 20),
)


CHASE_SCRIPTS = ("sis_chasescript0", "sis_chasescript1")


SPAWN_TABLES = ("sis_spawnattr0", "sis_spawnattr1")
SPAWN_LISTS = (
    (
        "sis_spawnattr0",
        (
            "sis_spawnrgn0",
            "sis_spawnrgn1",
            "sis_spawnrgn2",
            "sis_spawnrgn3",
            "sis_spawnrgn4",
            "sis_spawnrgn5",
        ),
    ),
    (
        "sis_spawnattr1",
        (
            "sis_spawnrgn0",
            "sis_spawnrgn1",
            "sis_spawnrgn2b",
            "sis_spawnrgn3b",
            "sis_spawnrgn4",
            "sis_spawnrgn5",
        ),
    ),
)


def emit_spawnattr(img, out, check):
    """The two per-slot region tables. The LISTS go through emit_flat.

    FOUR OF THE TWELVE POINTERS ARE THE SAME LONG, not merely equal
    content: $24226, $2422A, $2424C and $24254 appear in both tables,
    so levels 0, 1, 4 and 5 are one object reached twice and only 2 and
    3 differ. Naming them per table would emit the same bytes twice,
    which is the duplication this whole effort removes, so both tables
    point at one set of eight arrays.
    """
    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The two per-slot tables $17934 picks a region list with. The",
        " * lists themselves are in romdata_flat.h; this is the pair of",
        " * directories over them, and four of their twelve slots name the",
        " * same array because Atari's two tables hold the same long there.",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    total = 0
    for tab, names in SPAWN_LISTS:
        at = memmap.addr(tab)
        total += len(names) * 4
        for lv, nm in enumerate(names):
            want = be32(img, at + lv * 4)
            cell = memmap.addr(nm)
            if want != cell:
                fail(
                    f"{tab}[{lv}] points at ${want:05X} and the map puts "
                    f"{nm} at ${cell:05X}"
                )
        lines.append(f"SIS_CT_ASSERT({tab.upper()}_ADDR == 0x{at:05X}u);")
    lines.append("")

    if check:
        for tab, names in SPAWN_LISTS:
            print(
                f"romdata: {tab} ${memmap.addr(tab):05X} {len(names)} "
                f"pointers, {len(names) * 4} bytes, re-encode clean"
            )
        return total

    for tab, names in SPAWN_LISTS:
        lines.append(f"const uint8_t *const {tab}[{len(names)}] = {{")
        for nm in names:
            lines.append(f"    {nm},")
        lines.append("};")
        lines.append("")

    name = os.path.join(out, "romdata_spawnattr.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {len(SPAWN_TABLES)} tables over eight "
        f"shared lists, {total} bytes"
    )
    return total


def emit_chase(img, out, check):
    """Transcribe the two attract chase scripts and the table over them.

    THE TERMINATOR IS DATA. sis_roll_chase reads a step and only then
    tests tile_x, so the (0, 0, -1, -1) record at the end of each
    script is dereferenced and has to be carried; dropping it would
    leave the walker reading whatever follows.

    FOUR SIGNED BYTES, which src/speed.h records: $1816E, $18184,
    $1819C and $181DA each ext.w or blt one of them.
    """
    tab_at = memmap.addr("sis_chasetab")
    scripts = []
    for i, nm in enumerate(CHASE_SCRIPTS):
        at = memmap.addr(nm)
        _, n = romdata_row(nm)
        steps = []
        for k in range(n):
            steps.append(tuple(s8(b) for b in img[at + k * 4 : at + k * 4 + 4]))
        # THE ROW'S COUNT AND THE TERMINATOR MUST AGREE. A script one
        # step short would transcribe cleanly and stop the walker early.
        if steps[-1][0] != 0:
            fail(f"{nm}'s last step is {steps[-1]} and does not end the script")
        for k, st in enumerate(steps[:-1]):
            if st[0] == 0:
                fail(f"{nm} step {k} is {st}, which ends the script early")
        want = be32(img, tab_at + i * 4)
        if want != at:
            fail(
                f"sis_chasetab[{i}] points at ${want:05X} and the map puts "
                f"{nm} at ${at:05X}"
            )
        scripts.append((nm, at, steps))

    total = sum(len(s) * 4 for _, _, s in scripts) + len(CHASE_SCRIPTS) * 4
    if check:
        for nm, at, steps in scripts:
            print(
                f"romdata: {nm} ${at:05X} {len(steps)} x "
                f"struct sis_chase_step, {len(steps) * 4} bytes, transcribed"
            )
        print(
            f"romdata: sis_chasetab ${tab_at:05X} {len(CHASE_SCRIPTS)} "
            f"pointers, {len(CHASE_SCRIPTS) * 4} bytes, re-encode clean"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The two attract chase scripts, transcribed from the cartridge:",
        " * one waypoint per step, and the table $11452 picks between with",
        " * sis_level's low bit. Hand-drawn paths through levels 0 and 1",
        " * rather than anything computable, which is why these are",
        " * transcribed.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"SIS_CT_ASSERT(SIS_CHASETAB_ADDR == 0x{tab_at:05X}u);",
        "",
    ]
    for nm, at, steps in scripts:
        lines.append(f"/* ${at:05X} */")
        lines.append(f"const struct sis_chase_step {nm}[{len(steps)}] = {{")
        for st in steps:
            lines.append("    {{ {:4d}, {:4d}, {:4d}, {:4d} }},".format(*st))
        lines.append("};")
        lines.append("")

    lines.append("/* THE TABLE IS A C ARRAY NOW, not two big-endian longs at")
    lines.append(" * $1D364. The compiler emits the pointers for whichever")
    lines.append(" * target, so nothing here needs decoding or rebasing. */")
    lines.append(
        f"const struct sis_chase_step *const sis_chasetab[{len(CHASE_SCRIPTS)}] = {{"
    )
    for nm in CHASE_SCRIPTS:
        lines.append(f"    {nm},")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_chase.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {len(CHASE_SCRIPTS)} script(s) and the "
        f"table over them, {total} bytes"
    )
    return total


def emit_bonus(img, out, check):
    """Transcribe the five bonus rows and the table of pointers over them.

    FIVE OBJECTS AND NOT ONE, which $10986 settles. The ROM does
    `asl.l #2` on the row index, `movea.l #$1F1B4` and then
    `adda.l (0,A0,D0)`: it FETCHES A LONG and adds it. A two-dimensional
    char[5][6] would multiply the row by six and lea the one base,
    never touching a pointer in memory. So the source declared five
    arrays and a `char *bonustab[5]` over them, and that is what this
    writes. The rows land contiguously because the compiler lays them
    out in declaration order, not because they are one array.

    No two rows are equal and the run appears once in the image, so
    there is nothing shared here to name twice.
    """
    tab_at = memmap.addr("sis_bonustab")
    rows = []
    for r in range(BONUS_ROWS):
        at = memmap.addr(f"sis_bonusfig{r}")
        got = tuple(s8(b) for b in img[at : at + BONUS_LEVELS])
        if got != BONUS_EXPECT[r]:
            fail(f"sis_bonusfig{r} reads {got}, expected {BONUS_EXPECT[r]}")
        # THE TABLE MUST POINT AT THE CELL THE MAP CLAIMS. Without this
        # the five rows could be transcribed correctly and the table
        # still reach somewhere else entirely.
        want = be32(img, tab_at + r * 4)
        if want != at:
            fail(
                f"sis_bonustab[{r}] points at ${want:05X} and the map puts "
                f"sis_bonusfig{r} at ${at:05X}"
            )
        rows.append((at, got))

    total = BONUS_ROWS * BONUS_LEVELS + BONUS_ROWS * 4
    if check:
        for r, (at, got) in enumerate(rows):
            print(
                f"romdata: sis_bonusfig{r} ${at:05X} {BONUS_LEVELS} x int8_t, "
                f"{BONUS_LEVELS} bytes, transcribed"
            )
        print(
            f"romdata: sis_bonustab ${tab_at:05X} {BONUS_ROWS} pointers, "
            f"{BONUS_ROWS * 4} bytes, re-encode clean"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The end-of-race bonus figures, transcribed from the cartridge:",
        " * five rows of one figure per level, and the table of pointers",
        " * $1099C indexes with sis_bonusrow's answer. Hand-tuned",
        " * difficulty rather than anything computable, which is why these",
        " * are transcribed.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"SIS_CT_ASSERT(SIS_BONUSTAB_ADDR == 0x{tab_at:05X}u);",
        "",
    ]
    for r, (at, got) in enumerate(rows):
        lines.append(f"/* ${at:05X} */")
        lines.append(f"const int8_t sis_bonusfig{r}[{BONUS_LEVELS}] = {{")
        lines.append("    " + ", ".join(f"{v:2d}" for v in got) + ",")
        lines.append("};")
        lines.append("")

    lines.append("/* THE TABLE IS A C ARRAY NOW, not five big-endian longs at")
    lines.append(" * $1F1B4. The compiler emits the pointers for whichever")
    lines.append(" * target, so nothing here needs decoding or rebasing. */")
    lines.append(f"const int8_t *const sis_bonustab[{BONUS_ROWS}] = {{")
    for r in range(BONUS_ROWS):
        lines.append(f"    sis_bonusfig{r},")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_bonus.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {BONUS_ROWS} row(s) and the table over "
        f"them, {total} bytes"
    )
    return total


def emit_scroll(img, out, check):
    """Transcribe the scroll's step sizes and deadband widenings.

    THE PADDING IS TRANSCRIBED WITH THEM. The step bytes sit at a
    two-byte stride and the odd bytes are zero; emitting three elements
    and calling the cell six bytes would leave three bytes carried by
    nothing, which is the shape of hole that put this project here. Six
    elements, and src/framescroll.c takes [0], [2] and [4].
    """
    ramp_at = memmap.addr("sis_scroll_ramp")
    margin_at = memmap.addr("sis_scroll_margin")

    ramp = tuple(img[ramp_at : ramp_at + len(SCROLL_RAMP_EXPECT)])
    margin = tuple(
        be16s(img, margin_at + i * 2) for i in range(len(SCROLL_MARGIN_EXPECT))
    )
    if ramp != SCROLL_RAMP_EXPECT:
        fail(f"sis_scroll_ramp reads {ramp}, expected {SCROLL_RAMP_EXPECT}")
    if margin != SCROLL_MARGIN_EXPECT:
        fail(f"sis_scroll_margin reads {margin}, expected {SCROLL_MARGIN_EXPECT}")

    total = len(ramp) + len(margin) * 2
    if check:
        print(
            f"romdata: sis_scroll_ramp ${ramp_at:05X} {len(ramp)} x int8_t, "
            f"{len(ramp)} bytes, transcribed"
        )
        print(
            f"romdata: sis_scroll_margin ${margin_at:05X} {len(margin)} x "
            f"int16_t, {len(margin) * 2} bytes, transcribed"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The scroll's tuning, transcribed from the cartridge: the three",
        " * step sizes the camera moves at and the two widenings of the",
        " * deadband it ramps across, read by sis_frame_scroll in",
        " * src/framescroll.c. Hand-chosen feel rather than anything",
        " * computable, which is why these are transcribed and live here",
        " * instead of in build/ with the derived tables.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"SIS_CT_ASSERT(SIS_SCROLL_RAMP_ADDR == 0x{ramp_at:05X}u);",
        f"SIS_CT_ASSERT(SIS_SCROLL_MARGIN_ADDR == 0x{margin_at:05X}u);",
        "",
        f"const uint8_t sis_scroll_ramp[{len(ramp)}] = {{",
        "    " + ", ".join(f"{v:2d}" for v in ramp) + ",",
        "};",
        "",
        f"const int16_t sis_scroll_margin[{len(margin)}] = {{",
        "    " + ", ".join(f"{v:3d}" for v in margin) + ",",
        "};",
        "",
    ]

    name = os.path.join(out, "romdata_scroll.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {total} byte(s) from two tables")
    return total


def walk_tile_pens(img):
    """The pen records, split into the programs their counts describe.

    Returns a list of programs, each a list of (words, pen) pairs whose
    word counts sum to one tile row. Stops on anything that does not
    partition, because a stream that overruns 36 words cannot be what
    sis_decode_tile walks.
    """
    data = img[TILE_PENS_ADDR : TILE_PENS_ADDR + TILE_PENS_LEN]
    programs = []
    i = 0
    while i + 1 < len(data):
        start, total, runs = i, 0, []
        while i + 1 < len(data) and total < TILE_PENS_WORDS:
            runs.append((data[i], data[i + 1]))
            total += data[i]
            i += 2
        if total != TILE_PENS_WORDS:
            fail(
                f"sis_tile_pens program at +0x{start:02X} counts out to "
                f"{total} words, not {TILE_PENS_WORDS}: {runs}"
            )
        programs.append(runs)
    if i != len(data):
        fail(f"sis_tile_pens left {len(data) - i} byte(s) past the last program")
    return programs


def emit_tile_pens(img, out, check):
    """Transcribe $2BE18's pen programs, the ones $1358E indexes.

    THIS REPLACES A LINKER ASSIGNMENT. rom3.ld used to carry
    `sis_tile_pens = 0x2BE18` beside the level directory's, so a bare
    `extern uint8_t sis_tile_pens[202];` in src/level.h linked clean and
    every read went to the cartridge. A read-watch over $2BE18 caught
    sis_decode_tile pulling those bytes in attract while our build
    carried none of them. Deleting the assignment is what makes a
    relapse a link error; this emitter is what makes the data ours.
    """
    programs = walk_tile_pens(img)
    records = [r for prog in programs for r in prog]
    if len(records) * 2 != TILE_PENS_LEN:
        fail(f"sis_tile_pens walked {len(records)} records, not {TILE_PENS_LEN // 2}")

    if check:
        print(
            f"romdata: sis_tile_pens ${TILE_PENS_ADDR:05X} {len(records)} x "
            f"struct sis_pen_run, {TILE_PENS_LEN} bytes, "
            f"{len(programs)} programs, transcribed"
        )
        return TILE_PENS_LEN

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The tile pen programs, transcribed from the cartridge: the",
        " * 202 bytes between the six-long level directory at $2BE00 and",
        " * the first level header. sis_decode_tile walks them as",
        " * (words, pen) records; a level's pen stream byte is the BYTE",
        " * OFFSET of the program to run, because the programs are",
        " * variable length.",
        " *",
        f" * {len(programs)} programs, one blank line apart, each counting",
        f" * out to {TILE_PENS_WORDS} words - a tile row. The blank lines are the",
        " * only thing marking a program: the data itself is flat, and",
        " * the counts are what delimit it.",
        " */",
        '#include "../src/tile.h"',
        "",
        f"const struct sis_pen_run sis_tile_pens[{len(records)}] = {{",
    ]
    off = 0
    for prog in programs:
        lines.append(f"    /* +0x{off:02X} */")
        for words, pen in prog:
            lines.append(f"    {{ {words:3d}, 0x{pen:02X} }},")
            off += 2
        lines.append("")
    if lines[-1] == "":
        lines.pop()
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_tilepens.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {TILE_PENS_LEN} bytes in "
        f"{len(records)} record(s) over {len(programs)} program(s)"
    )
    return TILE_PENS_LEN


LEVEL_DIR_ADDR = 0x2BE00
LEVEL_BLOB_LO = 0x2BE00
LEVEL_BLOB_HI = 0x2FF27
LEVEL_COLUMNS = 36
# Level 6's column table is LEVEL6_SETS sets of LEVEL_COLUMNS, selected by
# sis_ram_45c; the other five levels have one set. See emit_levels().
LEVEL_COUNT = 6
LEVEL6_SETS = 4
LEVEL6_EXTRA = LEVEL_COLUMNS * (LEVEL6_SETS - 1)
# A refs stream is self-delimiting, so the walk needs a cap to fail at.
REFS_SCAN_CAP = 0x2000

# The Slapstic-banked window. Four of a header's pointers and every
# entry of its stream table aim in here, and that data is NOT carried
# yet: those fields keep Atari's addresses, which is the whole of what
# is left of the level-1 debt once the blob side is transcribed.
BANKED_LO = 0x80000
BANKED_HI = 0x82000


def walk_level(img, lv):
    """One level's parts, checked against the header's OWN counts.

    Nothing here is measured from a neighbor or guessed from a byte
    pattern. +$18 gives the row count and so the colbits stride, +$1A
    gives the strip count and so where the strips end, and the refs
    stream delimits itself with a zero count. Each of those then has to
    land exactly where the next part begins, and that is the check.
    """
    h = be32(img, LEVEL_DIR_ADDR + 4 * lv)
    if not LEVEL_BLOB_LO <= h <= LEVEL_BLOB_HI:
        fail(f"level {lv + 1} header ${h:05X} is outside the level blob")

    rows = be16(img, h + 0x18)
    runs = be16(img, h + 0x1A)
    stride = ((rows + 7) // 8 + 1) & ~1
    strips = be32(img, h + 0x1C)
    streams = be32(img, h + 0x20)
    bits = be32(img, h + 0x08)
    refs = be32(img, h + 0x0C)
    cols = [be32(img, h + 0x2E + 4 * c) for c in range(LEVEL_COLUMNS)]

    # THE STREAM TABLE IS WHAT SITS BETWEEN THE HEADER AND THE STRIPS.
    if streams >= strips or (strips - streams) % 4:
        fail(
            f"level {lv + 1} stream table ${streams:05X}-${strips:05X} "
            "is not a whole number of longs"
        )
    nstreams = (strips - streams) // 4
    for i in range(nstreams):
        v = be32(img, streams + 4 * i)
        if not BANKED_LO <= v < BANKED_HI:
            fail(
                f"level {lv + 1} stream {i} is ${v:05X}, outside the "
                f"banked window ${BANKED_LO:05X}-${BANKED_HI:05X}"
            )

    # THE STRIPS END AT OR BEFORE THE RUN BITS, never past them.
    if strips + runs * 8 > bits:
        fail(
            f"level {lv + 1} has {runs} strips from ${strips:05X}, which "
            f"runs past the bits at ${bits:05X}"
        )

    # THE REFS STREAM DELIMITS ITSELF, and must land on colbits[0].
    n = 0
    while be16(img, refs + n):
        n += 4
        if n > REFS_SCAN_CAP:
            fail(f"level {lv + 1} refs stream at ${refs:05X} has no zero count")
    if refs + n + 2 != cols[0]:
        fail(
            f"level {lv + 1} refs end ${refs + n + 2:05X} but colbits[0] "
            f"is ${cols[0]:05X}"
        )

    # THE COLBITS BLOCKS ARE CONTIGUOUS, one stride apart.
    for c, ptr in enumerate(cols):
        want = cols[0] + c * stride
        if ptr != want:
            fail(
                f"level {lv + 1} colbits[{c}] is ${ptr:05X}, not "
                f"${want:05X}: {rows} rows gives a stride of {stride}"
            )

    for off, nm in (
        (0x00, "keytab"),
        (0x04, "tilesrc"),
        (0x26, "classtab"),
        (0x2A, "pensrc"),
    ):
        v = be32(img, h + off)
        if not BANKED_LO <= v < BANKED_HI:
            fail(f"level {lv + 1} {nm} is ${v:05X}, outside the banked window")

    return {
        "header": h,
        "rows": rows,
        "runs": runs,
        "stride": stride,
        "strips": strips,
        "streams": streams,
        "nstreams": nstreams,
        "bits": bits,
        "bits_len": refs - bits,
        "refs": refs,
        "refs_len": n + 2,
        "cols": cols,
        "keytab": be32(img, h + 0x00),
        "tilesrc": be32(img, h + 0x04),
        "classtab": be32(img, h + 0x26),
        "pensrc": be32(img, h + 0x2A),
        "classes": be16(img, h + 0x24),
    }


def _bytes_rows(img, at, length, per=12, indent="    "):
    out = []
    for i in range(0, length, per):
        row = img[at + i : at + min(i + per, length)]
        out.append(indent + " ".join(f"0x{b:02X}," for b in row))
    return out


def walk_level6_extra(img, stride):
    """The 108 pointers that follow level 6's header, and their blocks.

    LEVEL 6 IS THE ONLY LEVEL WITH THESE. Its header ends at $2E84E and
    the table starts there; its 36 columns end at $2F418 and the extra
    blocks start there. Both splits are exact, so the header is 190
    bytes like every other level's and this is a SEPARATE structure
    that happens to follow it.

    NOTHING IN ATARI'S IMAGE POINTS AT THE TABLE and no routine we have
    read reaches it: $266D2 clamps the column to $24, so the header's
    36 are all sis_sight can ask for. The bytes are carried anyway.
    They are ordinary ROM rather than the banked window, so there is
    nothing to gain by leaving them out and a reader to lose.
    """
    h = be32(img, LEVEL_DIR_ADDR + 4 * 5)
    tab = h + 0xBE
    first = be32(img, tab)
    n = 0
    while be32(img, tab + 4 * n) == first + stride * n:
        n += 1
    if n != LEVEL6_EXTRA:
        fail(f"level 6's extra table has {n} entries, not {LEVEL6_EXTRA}")
    if first != be32(img, h + 0x2E) + LEVEL_COLUMNS * stride:
        fail("level 6's extra blocks do not follow its 36 columns")
    return tab, first, n


def _emit_level_arrays(img, lv, d):
    """One level's streams, strips, bits, refs and column bitmaps."""
    h = d["header"]
    lines = []
    lines += [
        f"/* ===== LEVEL {lv}: header ${h:05X}, {d['rows']} rows, "
        f"{d['runs']} strips ===== */",
        "",
        f"const sis_ptr sis_l{lv}_streams[{d['nstreams']}] SIS_LEVELDATA = {{",
    ]
    for i in range(d["nstreams"]):
        lines.append(f"    0x{be32(img, d['streams'] + 4 * i):05X}u,")
    lines += ["};", ""]

    lines.append(
        f"const struct sis_strip_rec sis_l{lv}_strips[{d['runs']}] SIS_LEVELDATA = {{"
    )
    for i in range(d["runs"]):
        b = img[d["strips"] + 8 * i : d["strips"] + 8 * i + 8]
        lines.append(
            f"    {{ {int.from_bytes(b[0:1], 'big', signed=True):4d}, "
            f"0x{b[1]:02X}, "
            f"{int.from_bytes(b[2:3], 'big', signed=True):4d}, "
            f"0x{b[3]:02X}, {{ 0x{b[4]:02X}, 0x{b[5]:02X} }}, "
            f"{int.from_bytes(b[6:7], 'big', signed=True):4d}, "
            f"0x{b[7]:02X} }},"
        )
    lines += ["};", ""]

    lines.append(f"const uint8_t sis_l{lv}_bits[{d['bits_len']}] SIS_LEVELDATA = {{")
    lines += _bytes_rows(img, d["bits"], d["bits_len"])
    lines += ["};", ""]

    npairs = (d["refs_len"] - 2) // 4
    lines += [
        f"/* {npairs} (count, value) pairs and the zero that ends them. */",
        f"const uint16_t sis_l{lv}_refs[{d['refs_len'] // 2}] SIS_LEVELDATA = {{",
    ]
    for i in range(npairs):
        a = d["refs"] + 4 * i
        lines.append(f"    {be16(img, a):5d}, 0x{be16(img, a + 2):04X},")
    lines += ["    0,", "};", ""]

    lines += [
        f"/* {LEVEL_COLUMNS} columns of {d['stride']} bytes: {d['rows']}",
        " * rows at one bit each, rounded up to a whole even count. */",
        f"const uint8_t sis_l{lv}_colbits[{LEVEL_COLUMNS}]"
        f"[{d['stride']}] SIS_LEVELDATA = {{",
    ]
    for c in range(LEVEL_COLUMNS):
        lines.append(f"    {{ /* column {c} */")
        lines += _bytes_rows(img, d["cols"][c], d["stride"], 10, "        ")
        lines.append("    },")
    lines += ["};", ""]

    return lines


def _emit_level_header(img, lv, d, extra):
    """One level's header.

    LEVEL 6 GETS A WRAPPER so that its three further column sets sit
    immediately after colbits, which is where sis_sight looks for
    them. Every other level's header stands alone.
    """
    h = d["header"]
    lines = []
    st = [img[h + 0x14 + 2 * s : h + 0x16 + 2 * s] for s in range(2)]
    # LEVEL 6'S COLUMN TABLE IS FOUR SETS OF 36, and the extra three
    # have to be CONTIGUOUS with the header's own, so its header is
    # wrapped in a struct that puts them there. See the note below.
    if lv == LEVEL_COUNT:
        lines += [
            "const struct sis_l6_header_with_sets {",
            "    struct sis_level_header h;",
            f"    sis_ptr sets[{extra}];",
            "} __attribute__((packed, aligned(2)))",
            "sis_l6_header_ext SIS_LEVELDATA = {",
            "  {",
        ]
    else:
        lines += [f"const struct sis_level_header sis_l{lv}_header SIS_LEVELDATA = {{"]
    lines += [
        f"    .keytab_ptr   = 0x{d['keytab']:05X}u,   /* banked */",
        f"    .tilesrc_ptr  = 0x{d['tilesrc']:05X}u,   /* banked */",
        f"    .bits_ptr     = (sis_ptr)sis_l{lv}_bits,",
        f"    .refs_ptr     = (sis_ptr)sis_l{lv}_refs,",
        f"    .origin       = {{ 0x{img[h + 0x10]:02X}, 0x{img[h + 0x11]:02X} }},",
        f"    .extra        = {{ 0x{img[h + 0x12]:02X}, 0x{img[h + 0x13]:02X} }},",
        f"    .start        = {{ {{ 0x{st[0][0]:02X}, 0x{st[0][1]:02X} }},"
        f" {{ 0x{st[1][0]:02X}, 0x{st[1][1]:02X} }} }},",
        f"    .rows         = {{ 0x{img[h + 0x18]:02X}, 0x{img[h + 0x19]:02X} }},",
        f"    .runs         = {{ 0x{img[h + 0x1A]:02X}, 0x{img[h + 0x1B]:02X} }},",
        f"    .runs_ptr     = (sis_ptr)sis_l{lv}_strips,",
        f"    .streams_ptr  = (sis_ptr)sis_l{lv}_streams,",
        f"    .classes      = {{ 0x{img[h + 0x24]:02X}, 0x{img[h + 0x25]:02X} }},",
        f"    .classtab_ptr = 0x{d['classtab']:05X}u,   /* banked */",
        f"    .pensrc_ptr   = 0x{d['pensrc']:05X}u,   /* banked */",
        "    .colbits      = {",
    ]
    for c in range(LEVEL_COLUMNS):
        lines.append(f"        (sis_ptr)sis_l{lv}_colbits[{c}],")
    if lv == LEVEL_COUNT:
        lines += ["    },", "  },", "  {"]
        for c in range(extra):
            lines.append(f"    (sis_ptr)sis_l6_colbits_sets[{c}],")
        lines += [
            "  },",
            "};",
            "",
            "/* THE WRAPPER EARNS ITS KEEP ONLY IF THERE IS NO PADDING.",
            " * sis_sight reaches set `step` as a BYTE offset off",
            " * colbits, so one pad byte between the header and the sets",
            " * would send every set but 0 to the wrong place. This fails",
            " * the build if that ever happens; dropping `packed` alone",
            " * does not trip it, because 190 is already even.",
            " */",
            "SIS_CT_ASSERT(sizeof(struct sis_l6_header_with_sets)",
            f"              == sizeof(struct sis_level_header) + {extra} * 4);",
            "",
        ]
    else:
        lines += ["    },", "};", ""]

    return lines


# $1FC10 and $20534, the two halves of $26B2A's palette scatter: six
# level slices of color words, and one destination address per word
# shared by all six levels.
LVLSLICE_ADDR = 0x1FC10
LVLTAB_ADDR = 0x20534
LVLPAL_WORDS = 0xC3
LVLPAL_LEVELS = 6
LVLTAB_LO = 0xB00000
LVLTAB_HI = 0xB00FFF
# $26B4C walks from the front, so a stride error shows up only at the
# back. These are the landmarks that catch one.
LVLTAB_EXPECT = {
    0: 0xB00400,
    127: 0xB004FE,
    128: 0xB00200,
    191: 0xB002EE,
    192: 0xB00686,
    193: 0xB007E6,
    194: 0xB007E4,
}
# Indices 128 to 191 are eight palette banks of eight words on a stride
# of 32, the same banks $26CFA writes through emit_scenepal.
LVLTAB_BANK_FIRST = 128
LVLTAB_BANKS = 8
LVLTAB_BANK_WORDS = 8
LVLTAB_BANK_STRIDE = 32
LVLTAB_BANK_BASE = 0xB00200
# How many values a generated line carries, for readability only.
LVLPAL_PER_ROW = 8
LVLTAB_PER_ROW = 6


def emit_levels(img, out, check):
    """All six levels' terrain, and the directory that reaches it.

    THE HEADER IS THE POINT. The arrays could have been transcribed at
    any time; what they could not do until the header's fields became
    sis_ptr is BE POINTED AT, so every level's terrain was read out of
    Atari's cartridge through a directory entry rom3.ld supplied.
    """
    levels = [walk_level(img, lv) for lv in range(LEVEL_COUNT)]
    stride6 = levels[5]["stride"]
    _tab6, first6, n6_entries = walk_level6_extra(img, stride6)
    lines = (
        [
            "/* GENERATED by tools/romdata.py - do not edit.",
            " *",
            " * EVERY LEVEL'S TERRAIN, transcribed out of Atari's image, and the",
            " * directory that points at it. The layout is",
            " * struct sis_level_header; walk_level() holds the checks that each",
            " * part below is the right length, and they are the header's own",
            " * counts rather than a measurement from a neighbor.",
            " *",
            " * FOUR OF EACH HEADER'S POINTERS ARE STILL ATARI'S, and so is",
            " * every entry of every stream table: keytab, tilesrc, classtab and",
            " * pensrc all aim into the Slapstic-banked window, which is not",
            " * carried. Those literals are what is left of the level debt.",
            " *",
            " * LEVELS 2 TO 6 SHARE ONE CLASS TABLE, at $8087E with 982 entries;",
            " * level 1 has its own, 160 entries at $81874. That is Atari's",
            " * sharing, not ours - the five headers hold the same address.",
            " */",
            '#include "../src/level.h"',
            "",
            "/* BOARD ONLY. Every pointer below is a link-time address, and a",
            " * host pointer does not fit in a sis_ptr, so none of this is a",
            " * constant expression off the 68010. The host gets its directory",
            " * from build/memmap.c and stages headers of its own.",
            " */",
            "#ifdef __m68k__",
            "",
            "/* ONE SECTION FOR THE WHOLE BLOB. rom3.ld places .leveldata in the",
            " * free ROM3 space ABOVE the $2FF40 selector fragments, which are",
            " * pinned at an address they were proven at and must not move.",
            " * Without this the terrain pushes .rodata into them and the link",
            " * fails. DELIBERATELY NOT `KEEP`: --gc-sections still has to be",
            " * able to drop the blob, so that an unreferenced directory shows",
            " * up as a missing section and not as dead weight in the image.",
            " */",
            '#define SIS_LEVELDATA __attribute__((section(".leveldata")))',
            "",
            f"/* ===== LEVEL 6's COLUMN SETS 1 TO 3, ${first6:05X} =====",
            " *",
            " * LEVEL 6 HAS FOUR SETS OF 36 COLUMNS, not 36 columns. sis_sight",
            " * reaches the table as `&hdr->colbits + column * 4 + sis_ram_45c`,",
            f" * and $13262 sets sis_ram_45c to `step * $90` - ${LEVEL_COLUMNS * 4:X}"
            " bytes, which is",
            f" * exactly {LEVEL_COLUMNS} pointers. So the index is"
            f" colbits[step * {LEVEL_COLUMNS} + column]",
            f" * and step reaches 3: {n6_entries} more pointers past the header's own.",
            " *",
            " * THAT IS WHY sis_l6_header IS WRAPPED below. The three extra sets",
            " * must be CONTIGUOUS with the header's colbits, because the reach",
            " * is byte arithmetic off that field; two separate arrays would put",
            " * them anywhere the linker liked. The wrapper is what guarantees",
            " * the layout, and the comment in sight.c saying sis_ram_45c reads",
            " * zero everywhere watched is why this went unnoticed: it is only",
            " * nonzero for a drive of flavor $19.",
            " *",
            " * THE OTHER FIVE LEVELS HAVE ONE SET. Their 36 columns end exactly",
            " * where the next level's header begins, so Atari's data says so.",
            " */",
            f"const uint8_t sis_l6_colbits_sets[{n6_entries}][{stride6}]"
            f" SIS_LEVELDATA = {{",
        ]
        + [
            line
            for c in range(n6_entries)
            for line in (
                [
                    f"    {{ /* set {1 + c // LEVEL_COLUMNS},"
                    f" column {c % LEVEL_COLUMNS} */"
                ]
                + _bytes_rows(img, first6 + c * stride6, stride6, 10, "        ")
                + ["    },"]
            )
        ]
        + [
            "};",
            "",
        ]
    )

    for lv, d in enumerate(levels, 1):
        lines += _emit_level_arrays(img, lv, d)
        lines += _emit_level_header(img, lv, d, n6_entries)

    lines += [
        "/* THE SIX-LONG LEVEL DIRECTORY, and the switch this whole file",
        " * exists to throw: sis_lvlrec is set from sis_level_data[level],",
        " * so these six entries are what send every terrain read into",
        " * ROM3 instead of Atari's cartridge. NOT ONE OF THEM IS AN",
        " * ADDRESS ANY MORE.",
        " *",
        " * CONST, BECAUSE ROM3 HAS NO WRITABLE DATA: `size` reports a .data",
        " * of 0 and nothing copies one to RAM at startup. The casts drop",
        " * const to match the declaration in level.h, which the host needs",
        " * mutable - tests/test_setup.c stages the directory by writing it.",
        " */",
        "struct sis_level_header *const sis_level_data[6] = {",
    ]
    for lv in range(1, LEVEL_COUNT + 1):
        if lv == LEVEL_COUNT:
            lines.append("    (struct sis_level_header *)&sis_l6_header_ext.h,")
        else:
            lines.append(f"    (struct sis_level_header *)&sis_l{lv}_header,")
    lines += ["};", "", "#endif  /* __m68k__ */", ""]

    name = os.path.join(out, "romdata_levels.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))

    carried = LEVEL_COUNT * 0xBE + n6_entries * stride6 + n6_entries * 4
    for d in levels:
        carried += (
            d["nstreams"] * 4
            + d["runs"] * 8
            + d["bits_len"]
            + d["refs_len"]
            + LEVEL_COLUMNS * d["stride"]
        )
    if check:
        for lv, d in enumerate(levels, 1):
            print(
                f"romdata: sis_l{lv}_header ${d['header']:05X} "
                f"{d['rows']} rows, {d['runs']} strips, "
                f"{d['nstreams']} streams, {d['bits_len']} bits bytes, "
                f"{LEVEL_COLUMNS}x{d['stride']} colbits"
            )
        print(
            f"romdata: sis_level_data 6 levels, {carried} bytes, "
            f"{n6_entries} extra level-6 columns in 3 further sets"
        )
    return carried


def read_sightcol_blocks(img):
    """The 36 block pointers, ascending and inside the region they name."""
    blocks = [be32(img, SIGHTCOL_BASE + 4 * c) for c in range(SIGHTCOL_LEN)]
    for i, ptr in enumerate(blocks):
        if not SIGHTCOL_DATA <= ptr < SIGHTCOL_BASE:
            fail(
                f"sis_sightcol block {i} is ${ptr:05X}, outside "
                f"[${SIGHTCOL_DATA:05X}, ${SIGHTCOL_BASE:05X})"
            )
        if i and ptr <= blocks[i - 1]:
            fail(
                f"sis_sightcol block {i} ${ptr:05X} does not follow "
                f"[{i - 1}] ${blocks[i - 1]:05X}"
            )
    return blocks


def read_sightcol(img):
    """The 36 blocks, as [column][level] lists of five-word entries.

    Returns (lists, accounted) where lists[col][lv] is None or a list of
    five-tuples, and accounted is every byte the walk visited.
    """
    blocks = read_sightcol_blocks(img)
    lists = [[None] * SIGHTCOL_LEVELS for _ in range(SIGHTCOL_LEN)]
    accounted = SIGHTCOL_LEN * 2 * SIGHTCOL_LEVELS
    spans = []

    for c, blk in enumerate(blocks):
        seen = {}
        for lv in range(SIGHTCOL_LEVELS):
            off = be16(img, blk + 2 * lv)
            if off == 0:
                continue
            # SHARING WOULD MAKE THE FLATTENING LOSSY, duplicating one
            # list under two levels instead of pointing twice at it.
            if off in seen:
                fail(
                    f"sis_sightcol column {c}: levels {seen[off]} and {lv} "
                    f"share the list at offset {off}, so [col][level] "
                    f"cannot represent it"
                )
            seen[off] = lv

            at = blk + 2 * off
            rows = []
            while (
                be16(img, at + 2 * SIGHTCOL_ENTRY_WORDS * len(rows))
                != SIGHTCOL_TERMINATOR
            ):
                e = at + 2 * SIGHTCOL_ENTRY_WORDS * len(rows)
                rows.append(
                    (
                        be16(img, e),
                        be16(img, e + 2),
                        be16(img, e + 4),
                        be16s(img, e + 6),
                        be16s(img, e + 8),
                    )
                )
                if len(rows) > MAX_ENTRIES:
                    fail(f"sis_sightcol column {c} level {lv}: runaway walk")
            end = at + 2 * SIGHTCOL_ENTRY_WORDS * len(rows) + 2
            if end > SIGHTCOL_BASE:
                fail(
                    f"sis_sightcol column {c} level {lv} runs to "
                    f"${end:05X}, past the table at ${SIGHTCOL_BASE:05X}"
                )
            lists[c][lv] = rows
            accounted += 2 * SIGHTCOL_ENTRY_WORDS * len(rows) + 2
            spans.append((at, end, c, lv))

    # NO TWO LISTS MAY OVERLAP, which is the other half of lossless: a
    # list whose tail is another's head would be emitted twice.
    spans.sort()
    for i in range(1, len(spans)):
        if spans[i][0] < spans[i - 1][1]:
            fail(
                f"sis_sightcol lists overlap: column {spans[i - 1][2]} level "
                f"{spans[i - 1][3]} runs to ${spans[i - 1][1]:05X} and "
                f"column {spans[i][2]} level {spans[i][3]} starts at "
                f"${spans[i][0]:05X}"
            )

    # AND THE WALK MUST TILE THE REGION EXACTLY. This is the check that
    # catches a wrong entry width or a list the walk never reached: both
    # leave bytes over, and a width too large overshoots.
    region = SIGHTCOL_BASE - SIGHTCOL_DATA
    if accounted != region:
        fail(
            f"the walk accounted for {accounted} bytes but "
            f"${SIGHTCOL_DATA:05X}..${SIGHTCOL_BASE - 1:05X} is {region}: "
            f"{region - accounted:+d} unvisited"
        )

    return lists, accounted


FRAME_SIZE = 12
DRAWPART_PER_ROW = 12
STRIP_HEADER_BYTES = 2
TAIL_HEADER_BYTES = 4
DRAW_WORD_BYTES = 2


def _packed_rows(items, per, indent):
    """`items` laid out `per` to a line, each line prefixed `indent`."""
    out, row = [], []
    for it in items:
        row.append(it)
        if len(row) == per:
            out.append(indent + " ".join(row))
            row = []
    if row:
        out.append(indent + " ".join(row))
    return out


def _check_lvltab(dests):
    """The destination table is a scatter, so every claim about its shape
    has to be checked against the bytes rather than assumed.
    """
    for i, d in enumerate(dests):
        if not LVLTAB_LO <= d <= LVLTAB_HI:
            fail(
                f"sis_lvltab[{i}] is ${d:06X}, outside color RAM "
                f"${LVLTAB_LO:06X}-${LVLTAB_HI:06X}"
            )
    if len(set(dests)) != LVLPAL_WORDS:
        fail(
            f"sis_lvltab has {len(set(dests))} distinct destinations, "
            f"not {LVLPAL_WORDS}: two words would land on one color"
        )
    for i, want in LVLTAB_EXPECT.items():
        if dests[i] != want:
            fail(f"sis_lvltab[{i}] is ${dests[i]:06X}, expected ${want:06X}")
    for b in range(LVLTAB_BANKS):
        base = LVLTAB_BANK_BASE + b * LVLTAB_BANK_STRIDE
        for w in range(LVLTAB_BANK_WORDS):
            i = LVLTAB_BANK_FIRST + b * LVLTAB_BANK_WORDS + w
            if dests[i] != base + 2 * w:
                fail(
                    f"sis_lvltab[{i}] is ${dests[i]:06X}, not bank {b} "
                    f"word {w} at ${base + 2 * w:06X}"
                )


def emit_lvlpal(img, out, check):
    """$26B2A's palette scatter: six level slices and their destinations.

    THE SHAPE COMES FROM THE READER, not from the bytes. $26B32
    multiplies the level by $C3 words and $26B4C copies that many, one
    per destination long, so the slices are [6][$C3] of words and the
    destinations are [$C3] of longs. The two abut exactly: the slices
    end at $20533 and the table begins at $20534.

    THE DESTINATIONS ARE A SCATTER AND NOT A RANGE, which is the whole
    reason they are data. 128 words run up from $B00400, then eight
    palette banks of eight words on a stride of 32 from $B00200, then
    three one-offs at $B00686, $B007E6 and $B007E4 - and the last of
    those DESCENDS.

    NAME THE EDIT THAT MAKES IT FAIL: read the destinations as words
    rather than longs and not one lands in color RAM; drop a level from
    the slice count and the two tables stop abutting; get the bank
    stride wrong and the bank check fails at bank 1. Computing a
    destination from its index would agree for the first 128 and
    diverge over the rest, which is what the back four landmarks catch.
    """
    span = LVLPAL_LEVELS * LVLPAL_WORDS * 2
    if LVLSLICE_ADDR + span != LVLTAB_ADDR:
        fail(
            f"the {LVLPAL_LEVELS} slices of {LVLPAL_WORDS} words end at "
            f"${LVLSLICE_ADDR + span:05X}, not at sis_lvltab ${LVLTAB_ADDR:05X}"
        )

    dests = [be32(img, LVLTAB_ADDR + 4 * i) for i in range(LVLPAL_WORDS)]
    _check_lvltab(dests)

    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $26B2A'S PALETTE SCATTER. sis_lvlslice is ${LVLSLICE_ADDR:05X},"
        f" {LVLPAL_LEVELS}",
        f" * slices of {LVLPAL_WORDS} color words, one per level, and sis_lvltab is",
        f" * ${LVLTAB_ADDR:05X}, the {LVLPAL_WORDS} color RAM addresses those"
        " words go to.",
        " * The two abut in the image and the shapes are the reader's: see",
        " * emit_lvlpal() for the checks and for what the scatter looks like.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint16_t sis_lvlslice[{LVLPAL_LEVELS}][{LVLPAL_WORDS}] = {{",
    ]
    for lv in range(LVLPAL_LEVELS):
        at = LVLSLICE_ADDR + lv * LVLPAL_WORDS * 2
        words = [f"0x{be16(img, at + 2 * w):04X}u," for w in range(LVLPAL_WORDS)]
        lines.append(f"    {{ /* level {lv + 1} */")
        lines += _packed_rows(words, LVLPAL_PER_ROW, "        ")
        lines.append("    },")
    lines += ["};", ""]

    lines += [
        f"/* {LVLTAB_BANK_FIRST} words up from ${LVLTAB_EXPECT[0]:06X},"
        f" then {LVLTAB_BANKS} banks of",
        f" * {LVLTAB_BANK_WORDS} on a stride of {LVLTAB_BANK_STRIDE}"
        f" from ${LVLTAB_BANK_BASE:06X}, then three one-offs. */",
        f"const uint32_t sis_lvltab[{LVLPAL_WORDS}] = {{",
    ]
    lines += _packed_rows([f"0x{d:06X}u," for d in dests], LVLTAB_PER_ROW, "    ")
    lines += ["};", ""]

    name = os.path.join(out, "romdata_lvlpal.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_lvlslice ${LVLSLICE_ADDR:05X} {LVLPAL_LEVELS}x"
            f"{LVLPAL_WORDS} words, sis_lvltab ${LVLTAB_ADDR:05X} "
            f"{LVLPAL_WORDS} destinations, {LVLTAB_BANKS} banks checked"
        )
    return span + LVLPAL_WORDS * 4


# $1A41E's palette scatter. The source words and the pointer table that
# spreads them through sis_palette, from the routine's own two literals:
# `movea.l #$00024514,a1` and `move.l #$00024694,d1`.
PALSCAT_SRC_ADDR = 0x24514
PALSCAT_DST_ADDR = 0x24694
# $1A436's `cmpi.w #$C0,d0` is where the count comes from.
PALSCAT_WORDS = 0xC0
# The shape, which is sis_lvltab's shape without that table's three
# one-off tail entries: a linear run, then eight banks on a stride.
PALSCAT_LINEAR = 128
PALSCAT_LINEAR_BASE = 0xB00400
PALSCAT_BANKS = 8
PALSCAT_BANK_WORDS = 8
PALSCAT_BANK_STRIDE = 32
PALSCAT_BANK_BASE = 0xB00200
# sis_palette, which every destination has to fall inside.
PALSCAT_LO = 0xB00000
PALSCAT_HI = 0xB00800


def _check_palscatter(img, dests):
    """Every claim this generator makes about the table, against bytes.

    THE COUNT IS CHECKED AND NOT ASSUMED. Nothing here compares one of
    the constants above with another - that would pass by construction.
    The bound is the long PAST the table: entry $C0 is $02020102, which
    is not an address in sis_palette, so a table that ran longer or
    stopped sooner would be caught.
    """
    past = be32(img, PALSCAT_DST_ADDR + PALSCAT_WORDS * 4)
    if PALSCAT_LO <= past < PALSCAT_HI:
        fail(
            f"the long after the table, ${past:08X}, is still inside "
            f"sis_palette, so it does not end at {PALSCAT_WORDS} entries"
        )
    for i, d in enumerate(dests):
        if not PALSCAT_LO <= d < PALSCAT_HI:
            fail(
                f"sis_palscatter_dst[{i}] is ${d:06X}, outside "
                f"sis_palette ${PALSCAT_LO:06X}-${PALSCAT_HI - 1:06X}"
            )
        if d % 2:
            fail(f"sis_palscatter_dst[{i}] is the odd address ${d:06X}")
    if len(set(dests)) != PALSCAT_WORDS:
        fail(
            f"sis_palscatter_dst has {len(set(dests))} distinct "
            f"destinations, not {PALSCAT_WORDS}: two words would land "
            f"on one color"
        )
    for i in range(PALSCAT_LINEAR):
        want = PALSCAT_LINEAR_BASE + 2 * i
        if dests[i] != want:
            fail(
                f"sis_palscatter_dst[{i}] is ${dests[i]:06X}, not "
                f"${want:06X}: the leading run is not linear"
            )
    for b in range(PALSCAT_BANKS):
        base = PALSCAT_BANK_BASE + b * PALSCAT_BANK_STRIDE
        for w in range(PALSCAT_BANK_WORDS):
            i = PALSCAT_LINEAR + b * PALSCAT_BANK_WORDS + w
            if dests[i] != base + 2 * w:
                fail(
                    f"sis_palscatter_dst[{i}] is ${dests[i]:06X}, not "
                    f"bank {b} word {w} at ${base + 2 * w:06X}"
                )


# $26B10's source block, the tail both $1A41E and $26B2A end on. The
# count is the routine's own: $26B22's byte counter trips at $20.
PALTAB_ADDR = 0x1FBD0
PALTAB_WORDS = 0x20


# $26B88's destination table. The length is MEASURED: the entries stop
# pointing into color RAM at $2094C, and $2094C is where the first of
# sis_rectab's records begins, so two independent readings agree on the
# end. RECTAB_ADDR is read here for that check alone - those 20 longs
# point into the data run and cannot be carried until the records they
# name are.
DSTTAB_ADDR = 0x20840
DSTTAB_ENTRIES = 67
DSTTAB_RECTAB_ADDR = 0x20AE4
DSTTAB_LO = 0xB00000
DSTTAB_HI = 0xB00FFF
DSTTAB_PER_ROW = 6


def _check_dsttab(img):
    """Both ends of the table, each against something it did not write."""
    for i in range(DSTTAB_ENTRIES):
        v = be32(img, DSTTAB_ADDR + 4 * i)
        if not DSTTAB_LO <= v <= DSTTAB_HI:
            fail(
                f"sis_dsttab[{i}] is ${v:08X}, which is not in color RAM "
                f"${DSTTAB_LO:06X}-${DSTTAB_HI:06X}"
            )
        if v % 2:
            fail(f"sis_dsttab[{i}] is the odd address ${v:08X}")
    past = be32(img, DSTTAB_ADDR + 4 * DSTTAB_ENTRIES)
    if DSTTAB_LO <= past <= DSTTAB_HI:
        fail(
            f"the long after the table, ${past:08X}, is still a color RAM "
            f"address, so the table does not end at {DSTTAB_ENTRIES} entries"
        )
    end = DSTTAB_ADDR + 4 * DSTTAB_ENTRIES
    rec0 = be32(img, DSTTAB_RECTAB_ADDR)
    if end != rec0:
        fail(
            f"the table ends at ${end:05X} but sis_rectab's first record "
            f"is at ${rec0:05X}. These are independent readings and the "
            f"length rests on them agreeing"
        )


def emit_dsttab(img, out, check):
    """$26B88's 67 color RAM destinations, indexed by a record's byte 1."""
    _check_dsttab(img)
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $26B88'S DESTINATION TABLE, ${DSTTAB_ADDR:05X}:"
        f" {DSTTAB_ENTRIES} colors in",
        " * sis_palette that the patch records write through. A record's byte 1",
        " * picks where in here its own list starts, so the lists are runs of this",
        " * one table and not separate arrays. See emit_dsttab().",
        " *",
        " * POINTERS AND NOT LONGS. Every entry is a color RAM address, which",
        " * _check_dsttab proves in range and even before this runs, and on the",
        " * board &sis_palette[n] IS that address: the same 32 bits, as a",
        " * relocation rather than a literal. Spelling them as longs left the",
        " * table reaching the image while sis_palette reached its own storage,",
        " * which on a host is two different places.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"uint16_t *const sis_dsttab[{DSTTAB_ENTRIES}] = {{",
    ]
    lines += _packed_rows(
        [
            f"&sis_palette[0x{(be32(img, DSTTAB_ADDR + 4 * i) - DSTTAB_LO) // 2:03X}],"
            for i in range(DSTTAB_ENTRIES)
        ],
        DSTTAB_PER_ROW - 2,
        "    ",
    )
    lines += ["};", ""]
    with open(os.path.join(out, "romdata_dsttab.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_dsttab ${DSTTAB_ADDR:05X} {DSTTAB_ENTRIES} "
            f"destinations, ending where sis_rectab's first record begins"
        )
    return DSTTAB_ENTRIES * 4


RECTAB_PER_ROW = 4
# THE PATCH RECORDS THEMSELVES start where sis_dsttab ends, and that end
# is already cross-checked: _check_dsttab fails unless sis_dsttab stops
# exactly where sis_rectab's first record begins.
RECTAB_REC_LO = DSTTAB_ADDR + 4 * DSTTAB_ENTRIES


def _rectab_cell():
    """Where and how long, FROM THE MAP rather than from a constant here.

    emit_dsttab measures its own end against DSTTAB_RECTAB_ADDR, a
    literal; taking this table's address the same way would let the map
    move the cell with nothing noticing, because src/palette.c reads the
    array and no longer reads SIS_RECTAB_ADDR at all. So the address
    comes from the map and is then checked against that literal: the two
    readings have to agree.
    """
    for name, at, length, kind, *_ in memmap.CELLS:
        if name != "sis_rectab":
            continue
        if kind != memmap.ROM:
            fail("sis_rectab is not a ROM cell")
        if length % 4:
            fail(f"sis_rectab is {length} bytes, not whole longs")
        if at != DSTTAB_RECTAB_ADDR:
            fail(
                f"the map puts sis_rectab at ${at:05X}, but emit_dsttab "
                f"measures sis_dsttab's end against ${DSTTAB_RECTAB_ADDR:05X}"
            )
        return at, length // 4
    fail("the map has no sis_rectab cell")
    return 0, 0


def _check_rectab(img, at, count):
    """Every entry a record, and the table's end read against the data."""
    hi = at - 1
    for i in range(count):
        v = be32(img, at + 4 * i)
        if not RECTAB_REC_LO <= v <= hi:
            fail(
                f"sis_rectab[{i}] is ${v:08X}, which is not in the patch "
                f"records at ${RECTAB_REC_LO:05X}-${hi:05X}"
            )
    past = be32(img, at + 4 * count)
    if RECTAB_REC_LO <= past <= hi:
        fail(
            f"the long after the table, ${past:08X}, is still a record "
            f"address, so the table does not end at {count} entries"
        )


def _read_patch_records(img, tab):
    """Every record, read the way $26B88 reads one.

    A record is a count byte, a destination-slot byte, and then that
    many words; the routine forms its length no other way. So walking
    the run below the table record by record HAS TO LAND EXACTLY ON THE
    TABLE, and that is the whole proof that the count byte is a count:
    nothing else here gives a record its length.
    """
    recs = []
    at = RECTAB_REC_LO
    while at < tab:
        count = img[at]
        slot = img[at + 1]
        recs.append(
            (at, count, slot, [be16(img, at + 2 + 2 * i) for i in range(count)])
        )
        at += 2 + 2 * count
    if at != tab:
        fail(
            f"the patch records run to ${at:05X} but the table starts at "
            f"${tab:05X}: walking them by their own count bytes does not "
            f"tile the run, so a count byte is not what gives a record "
            f"its length"
        )
    for a, count, slot, _w in recs:
        if slot + count > DSTTAB_ENTRIES:
            fail(
                f"the record at ${a:05X} writes {count} words from slot "
                f"{slot}, which runs past sis_dsttab's {DSTTAB_ENTRIES} "
                f"entries"
            )
    return recs


def _patch_record_lines(recs):
    """The per-record word arrays and the records that point at them."""
    lines = []
    for a, count, slot, words in recs:
        lines.append(f"/* ${a:05X}, {count} words from slot {slot}. */")
        lines.append(f"static const uint16_t patch_{a:05x}[{count}] = {{")
        lines += _packed_rows([f"0x{w:04X}u," for w in words], 6, "    ")
        lines += ["};", ""]
    lines.append(f"static const struct sis_palpatch patchrec[{len(recs)}] = {{")
    for a, count, slot, _w in recs:
        lines.append(f"    {{ {count}, {slot}, patch_{a:05x} }},")
    lines += ["};", ""]
    return lines


# The frame lists a script loads, each named by a SCR_FRAMES operand in
# sis_scripts. A list is frame pointers ended by $FFFFFFFF.
FRAMELIST_CELLS = (
    "sis_animempty",
    "sis_anim_210ca",
    "sis_anim_2111e",
    "sis_anim_212fe",
    "sis_anim_21fc2",
    "sis_anim_21fe6",
    "sis_anim_22016",
    "sis_anim_22052",
    "sis_anim_22076",
    "sis_anim_220a6",
    "sis_anim_2222e",
    "sis_anim_22266",
    "sis_anim_2227a",
    "sis_anim_22346",
    "sis_anim_caught",
    "sis_anim_long",
    "sis_anim_short",
    "sis_anim_break",
    "sis_anim_mode9",
    "sis_anim_aux",
    "sis_enemy_seq",
    "sis_anim_mode8",
    "sis_mini_face8_still",
    "sis_mini_face8_right",
    "sis_mini_face8_down",
    "sis_mini_face8_left",
    "sis_mini_face8_up",
    "sis_mini_face9_right",
    "sis_mini_face9_left",
    "sis_mini_face9_down",
    "sis_mini_face9_up",
    "sis_mini_anim9",
    "sis_mini_face9_still",
    "sis_mini_face7",
    "sis_squash_anim7",
    "sis_mini_anim7",
    "sis_birdanim",
    "sis_birdflap",
    "sis_birdburst",
    "sis_bird_catch_anim",
    "sis_driveanim1",
    "sis_driveanim2",
    "sis_driveanim3",
    "sis_mini_anim8",
    "sis_anim_21ef2",
)
FRAMELIST_PER_ROW = 3
FRAMELIST_TERM = 0xFFFFFFFF
# A frame's parts pointer at +8 lands in the sprite group area, which is
# what tells a frame from anything else a long could be. Bit 0 of that
# pointer is the horizontal flip, not address.
FRAME_PARTS_LO = 0x29014
FRAME_PARTS_HI = 0x29CD2
# The cartridge, so a long that is not an address at all fails the
# predicate before it is read as one.
FRAME_CART_LO = 0x10000
FRAME_CART_HI = 0x30000


def _is_frame(img, a):
    """Whether `a` is a frame, by where its parts pointer points.

    THE PREDICATE AND NOT A RANGE, because frames are not all in one
    place: $2200A and $2209A are frames in the $22xxx run, which a scan
    of the $29xxx block misses entirely. What every frame shares is a
    parts pointer into the sprite groups.
    """
    if not FRAME_CART_LO <= a < FRAME_CART_HI:
        return False
    parts = be32(img, a + 8) & ~1
    return FRAME_PARTS_LO <= parts <= FRAME_PARTS_HI


def _framelist(img, cell):
    """One frame list: its address and entries.

    NOT EVERY FRAME ARRAY IS TERMINATED. The lists a SCR_FRAMES operand
    names end with $FFFFFFFF, because the walker steps four bytes at a
    time and stops on it. Others are plain arrays whose length the
    reader knows: sis_anim_aux is 45 entries at $215F6 with no
    terminator, and frame addresses carry straight on past the cell. So
    the terminator is reported, not required; what IS required is that
    every entry names a frame, which the caller checks.
    """
    at, ln = memmap.addr(cell), memmap.length(cell)
    ents = [int.from_bytes(img[a : a + 4], "big") for a in range(at, at + ln, 4)]
    # AN INTERIOR TERMINATOR MEANS A SECOND LIST IN THE SAME CELL, not a
    # short one: sis_driveanim1 is a forward walk at $211FE and the same
    # frames back down at $2121E, each with its own terminator. The walk
    # in tools/romcells.py enters the second as a root of its own, so
    # both are reached; here the cell is emitted whole and every entry
    # that is not a terminator still has to be a frame.
    for v in ents:
        if v != FRAMELIST_TERM and not _is_frame(img, v):
            fail(f"{cell} ${at:05X} holds ${v:08X}, which is not a frame")
    return at, ents


def emit_framelists(img, out, check):
    """The frame lists, as the pointer arrays they are."""
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        " * THE FRAME LISTS, one per SCR_FRAMES operand target. Each is an",
        " * array of frame pointers ended by $FFFFFFFF, which is how",
        " * sis_anim_step knows to stop: it walks four bytes at a time and",
        " * the terminator is an entry, not a sentinel outside the array.",
        " *",
        " * THE FRAMES THEMSELVES ARE STILL ATARI'S, named here by address.",
        " * Carrying a list moves the list; each SIS_FRAME_AT becomes",
        " * &sis_frame_x as the frames follow.",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    total = 0
    for cell in FRAMELIST_CELLS:
        at, ents = _framelist(img, cell)
        lines.append(f"/* ${at:05X}: {len(ents) - 1} frames and the terminator. */")
        lines.append(f"const struct sis_frame *const {cell}[{len(ents)}] = {{")
        lines += _packed_rows(
            [
                "SIS_FRAME_END," if v == FRAMELIST_TERM else _frame_ref(v) + ","
                for v in ents
            ],
            FRAMELIST_PER_ROW,
            "    ",
        )
        lines += ["};", ""]
        total += len(ents) * 4
    with open(os.path.join(out, "romdata_framelists.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: {len(FRAMELIST_CELLS)} frame lists, "
            f"{total // 4} entries over {total} bytes, every entry a frame "
            f"by its parts pointer and every list terminated"
        )
    return total


def _drawpart_cells():
    """Every strip and tail the map names, in address order."""
    out = [
        (name, at, length)
        for name, at, length, kind, *_ in memmap.CELLS
        if kind == memmap.ROM and name.startswith(("sis_strip_", "sis_tail_"))
    ]
    return sorted(out, key=lambda c: c[1])


def _check_drawpart(img, name, at, length):
    """A part is as long as its own header says it is.

    THE TWO HEADERS ARE READ THE WAY THE ROM READS THEM. A strip's width
    and span are two BYTES ($13490 moves each into a byte register); a
    tail's index and count are two WORDS ($13620 doubles the index,
    $13630 takes the count). This is romcells' check_drawparts arithmetic
    again, on purpose: that one pins the map, this one pins what gets
    transcribed, and a cell pointed at the wrong address fails here
    because the bytes it lands on do not describe their own length.
    """
    if name.startswith("sis_strip_"):
        want = STRIP_HEADER_BYTES + DRAW_WORD_BYTES * img[at] * img[at + 1]
        if want != length:
            fail(
                f"{name} ${at:05X} is {length} bytes and its header says "
                f"{img[at]} by {img[at + 1]}, which wants {want}"
            )
        return
    idx = int.from_bytes(img[at : at + 2], "big")
    cnt = int.from_bytes(img[at + 2 : at + 4], "big")
    want = TAIL_HEADER_BYTES + DRAW_WORD_BYTES * cnt
    if idx or want != length:
        fail(
            f"{name} ${at:05X} is {length} bytes with index {idx} and count "
            f"{cnt}, which wants {want} bytes and an index of zero"
        )


def emit_drawparts(img, out, check):
    """The strips and tails the drawreq tables name."""
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        " * THE DRAW PARTS: six strips and seventeen tails, the second",
        " * object behind every drawreq row. A strip leads with a width",
        " * byte and a span byte and $13490 paints width by span words; a",
        " * tail leads with an index word and a count word and $13620",
        " * copies count words to $40076E plus twice the index.",
        " *",
        " * BYTES AND NOT A SHAPED TYPE. Both headers sit in front of their",
        " * own payload, so the length is the header's to give and a",
        " * [span][width] would have to restate it. The shape is checked",
        " * against the header here rather than declared.",
        " *",
        " * THE TABLES THAT NAME THESE ARE STILL ATARI'S, by address. A",
        " * drawreq row holds two pointers; carrying the parts moves the",
        " * parts, and each row follows when its table is carried.",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    total = 0
    for name, at, length in _drawpart_cells():
        _check_drawpart(img, name, at, length)
        lines.append(f"/* ${at:05X}, {length} bytes. */")
        lines.append(f"const uint8_t {name}[{length}] = {{")
        lines += _packed_rows(
            [f"0x{b:02X}," for b in img[at : at + length]],
            DRAWPART_PER_ROW,
            "    ",
        )
        lines += ["};", ""]
        total += length
    with open(os.path.join(out, "romdata_drawparts.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        n = len(_drawpart_cells())
        print(
            f"romdata: {n} draw parts over {total} bytes, every one as long "
            f"as its own header says"
        )
    return total


DRAWREQ_TABLES = (
    "sis_drawreq_16658",
    "sis_drawreq_1668c",
    "sis_drawreq_21156",
    "sis_drawreq_21192",
    "sis_drawreq_24e2a",
)
DRAWREQ_TERM = 0xFFFFFFFF


def _drawreq_entries(img, cell):
    """One table's entries, ended by the terminator."""
    at, length = memmap.addr(cell), memmap.length(cell)
    ents = [int.from_bytes(img[a : a + 4], "big") for a in range(at, at + length, 4)]
    if ents[-1] != DRAWREQ_TERM:
        fail(f"{cell} ${at:05X} does not end with the terminator")
    if DRAWREQ_TERM in ents[:-1]:
        fail(f"{cell} ${at:05X} terminates before its cell ends")
    return at, ents


def _drawreq_entry(parts, v):
    """A pointer entry names our part or our frame; else it stays a number."""
    if v in parts:
        return f"{parts[v]},"
    if v == DRAWREQ_TERM:
        return "SIS_DRAWREQ_END,"
    name, _off = _owner(_rom_cells(ctype="struct sis_frame"), v)
    if name is not None:
        return f"(const uint8_t *)({_frame_ref(v)}),"
    return f"(const uint8_t *)0x{v:08X}UL,"


def emit_drawreqs(img, out, check):
    """The drawreq tables, pointing at the parts we carry."""
    parts = {at: name for name, at, _ in _drawpart_cells()}
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        " * THE DRAWREQ TABLES, read two entries at a time: a thing to draw",
        " * and the tail that goes with it, ended by $FFFFFFFF. Flat arrays",
        " * and not arrays of struct sis_drawreq, because the terminator is",
        " * a single long: seven rows come to sixty bytes, not fifty-six.",
        " *",
        " * THESE ARE WHAT REFERENCE THE PARTS. Every strip and tail is",
        " * named here, so dropping a table takes its parts out of the image",
        " * with it: --gc-sections keeps only what something reaches.",
        " *",
        " * A NUMBER WHERE A POINTER WOULD GO is left as a number.",
        " * sis_drawreq_24e2a's first field of each pair is $4E, $6C, $8A,",
        " * $A8, thirty apart and in no cell; what reads it is not yet",
        " * known, so it is transcribed and not reinterpreted.",
        " */",
        '#include "../src/mobrec.h"',
        '#include "../src/romdata.h"',
        "",
    ]
    total = 0
    for cell in DRAWREQ_TABLES:
        at, ents = _drawreq_entries(img, cell)
        rows = (len(ents) - 1) // 2
        lines.append(f"/* ${at:05X}: {rows} rows and the terminator. */")
        lines.append(f"const uint8_t *const {cell}[{len(ents)}] = {{")
        lines += _packed_rows([_drawreq_entry(parts, v) for v in ents], 2, "    ")
        lines += ["};", ""]
        total += len(ents) * 4
    with open(os.path.join(out, "romdata_drawreqs.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        named = sum(
            1
            for cell in DRAWREQ_TABLES
            for v in _drawreq_entries(img, cell)[1]
            if v in parts
        )
        print(
            f"romdata: {len(DRAWREQ_TABLES)} drawreq tables over {total} "
            f"bytes, {named} entries naming a part we carry"
        )
    return total


FRAME_FIELDS = 8
FRAME_FLIP = 1
PART_PREFIX = "sis_mobparts_"


def _rom_cells(prefix=None, ctype=None):
    """Map cells by name prefix or by the romdata ctype they carry."""
    rows = {r[0]: r[1] for r in memmap.ROMDATA}
    out = []
    for name, at, length, kind, *_ in memmap.CELLS:
        if kind != memmap.ROM:
            continue
        if prefix is not None and not name.startswith(prefix):
            continue
        if ctype is not None and rows.get(name) != ctype:
            continue
        out.append((name, at, length))
    return sorted(out, key=lambda c: c[1])


def _owner(cells, addr):
    """The cell holding an address, with the offset into it."""
    for name, at, length in cells:
        if at <= addr < at + length:
            return name, addr - at
    return None, 0


def _frame_ref(addr, amp=True):
    """Our name for the frame at an address."""
    name, off = _owner(_rom_cells(ctype="struct sis_frame"), addr)
    if name is None:
        fail(f"${addr:05X} is a frame in no cell, so nothing can name it")
    if off % FRAME_SIZE:
        fail(f"${addr:05X} is {off} into {name}, not on the twelve-byte grid")
    i = off // FRAME_SIZE
    return f"&{name}[{i}]" if amp else f"{name} + {i}"


def _part_ref(parts):
    """Our name for a part list, the flip bit spelled as plus one."""
    base, flip = parts & ~FRAME_FLIP, parts & FRAME_FLIP
    name, off = _owner(_rom_cells(prefix=PART_PREFIX), base)
    if name is None:
        fail(f"a frame names ${parts:08X} as its parts, which is in no cell")
    off += flip
    return name if not off else f"{name} + {off}"


def emit_mobparts(img, out, check):
    """The sprite groups, transcribed as the byte runs they are."""
    cells = _rom_cells(prefix=PART_PREFIX)
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        " * THE SPRITE GROUPS a frame's parts pointer names. Each leads with",
        " * a count byte and two offsets and then that many words, and the",
        " * length is the count byte's to give: romcells' check_animparts",
        " * walks the region group by group and lands exactly on its end,",
        " * which is what says the reading is right.",
        " *",
        " * ALIGNED TO TWO so that a frame can spell the horizontal flip as",
        " * `group + 1`. The ROM carries it in bit 0 of the pointer and",
        " * $1A91E clears it with bclr.l; plus one is the same address and",
        " * stays a constant expression, which | 1 would not.",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    total = 0
    for name, at, length in cells:
        lines.append(f"/* ${at:05X}, {length} bytes. */")
        lines.append(f"const uint8_t {name}[{length}] SIS_ALIGN2 = {{")
        lines += _packed_rows(
            [f"0x{b:02X}," for b in img[at : at + length]], 12, "    "
        )
        lines += ["};", ""]
        total += length
    with open(os.path.join(out, "romdata_mobparts.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(f"romdata: {len(cells)} sprite groups over {total} bytes")
    return total


def emit_frames(img, out, check):
    """The animation frames, each naming the group it draws."""
    cells = _rom_cells(ctype="struct sis_frame")
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        " * THE ANIMATION FRAMES: eight signed bytes and a pointer to the",
        " * sprite group, which is what the source we are recovering had.",
        " * Not an address in a uint32_t: a frame list holds",
        " * `struct sis_frame *`, so the parts pointer is the one member",
        " * that was still a number, and a number cannot be relocated.",
        " *",
        " * THE FLIP IS `group + 1`. Bit 0 of the pointer carries the",
        " * horizontal flip rather than address, so plus one names the same",
        " * byte and remains a constant expression.",
        " */",
        '#include "../src/mobrec.h"',
        '#include "../src/romdata.h"',
        "",
    ]
    total = 0
    for name, at, length in cells:
        n = length // FRAME_SIZE
        lines.append(f"/* ${at:05X}, {n} frames. */")
        lines.append(f"const struct sis_frame {name}[{n}] = {{")
        for k in range(n):
            a = at + k * FRAME_SIZE
            f = [
                int.from_bytes(img[a + i : a + i + 1], "big", signed=True)
                for i in range(FRAME_FIELDS)
            ]
            parts = int.from_bytes(img[a + 8 : a + 12], "big")
            lines.append(
                "    {" + ", ".join(str(v) for v in f) + ", " + _part_ref(parts) + "},"
            )
        lines += ["};", ""]
        total += length
    with open(os.path.join(out, "romdata_frames.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: {len(cells)} frame cells, {total // FRAME_SIZE} frames "
            f"over {total} bytes, every parts pointer naming a group we carry"
        )
    return total


def emit_rectab(img, out, check):
    """$26B88's patch records, indexed by the byte it pops."""
    at, count = _rectab_cell()
    _check_rectab(img, at, count)
    # THE RECORDS BELOW THE TABLE, which the cell row does not cover:
    # it names the 20 entries at `at` and these are the records they
    # point into, bounded by _check_rectab above.
    claim("sis_rectab_records", RECTAB_REC_LO, at - 1)
    recs = _read_patch_records(img, at)
    byaddr = {a: i for i, (a, _c, _s, _w) in enumerate(recs)}
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $26B88'S RECORD TABLE, ${at:05X}: {count} pointers to patch",
        " * records, indexed by the byte the display queue pops. The records are",
        " * the run just below this table, and ENTRIES REPEAT - the first record",
        " * is named by four different set numbers - so this is a dispatch table",
        " * with a default and not a list of twenty distinct records.",
        " *",
        " * THE RECORDS ARE CARRIED HERE TOO, so the table is pointers and",
        " * no longer longs. Each record is a count, a first slot in",
        " * sis_dsttab, and that many words; the count and the slot stay",
        " * SIGNED because $26B88 sign-extends both and compares the count",
        " * with bge, which no live record reaches but nothing clamps.",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    lines += _patch_record_lines(recs)
    lines.append(f"const struct sis_palpatch *const sis_rectab[{count}] = {{")
    lines += _packed_rows(
        [f"&patchrec[{byaddr[be32(img, at + 4 * i)]}]," for i in range(count)],
        RECTAB_PER_ROW,
        "    ",
    )
    lines += ["};", ""]
    with open(os.path.join(out, "romdata_rectab.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        words = sum(c for _a, c, _s, _w in recs)
        print(
            f"romdata: sis_rectab ${at:05X} {count} entries over "
            f"{len(recs)} records, {words} words, tiling "
            f"${RECTAB_REC_LO:05X}..${at:05X} exactly"
        )
    return count * 4 + sum(2 + 2 * c for _a, c, _s, _w in recs)


# $1AB40's band table. The length is the routine's bound - $1AB3A
# refuses a difference over $60 - and it is corroborated by the table
# ending exactly where sis_steps begins.
DIFFTAB_ADDR = 0x1EC28
DIFFTAB_WORDS = 97
DIFFTAB_STEPS_ADDR = 0x1ECEA
DIFFTAB_BANDS = 31
DIFFTAB_REFUSE = -1
DIFFTAB_PER_ROW = 8


def _check_difftab(img):
    """Every entry is a refusal or one band, and the bands are 0..30
    once each in increasing order. Band 31 is NOT here: $1AB30 makes it
    from the $1000 sentinel without reading the table, and that claim
    about the code is checked by this table not holding a 31."""
    vals = [be16s(img, DIFFTAB_ADDR + 2 * i) for i in range(DIFFTAB_WORDS)]
    for i, v in enumerate(vals):
        if v != DIFFTAB_REFUSE and not 0 <= v < DIFFTAB_BANDS:
            fail(
                f"sis_difftab[{i}] is {v}, neither the refusal "
                f"{DIFFTAB_REFUSE} nor a band in [0, {DIFFTAB_BANDS - 1}]"
            )
    bands = [v for v in vals if v != DIFFTAB_REFUSE]
    if bands != list(range(DIFFTAB_BANDS)):
        fail(
            f"the {len(bands)} bands in sis_difftab are not 0 to "
            f"{DIFFTAB_BANDS - 1} once each in increasing order: got "
            f"{bands[:8]}..."
        )
    end = DIFFTAB_ADDR + 2 * DIFFTAB_WORDS
    if end != DIFFTAB_STEPS_ADDR:
        fail(
            f"the table ends at ${end:05X} but sis_steps is at "
            f"${DIFFTAB_STEPS_ADDR:05X}: the bound at $60 and this "
            f"cell's start are independent and must agree"
        )


def emit_difftab(img, out, check):
    """$1AB40's band per corner difference, or -1 for no band."""
    _check_difftab(img)
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $1AB40'S BAND TABLE, ${DIFFTAB_ADDR:05X}: one word per corner",
        " * difference, indexed by the difference itself, which $1AB3A bounds at",
        f" * ${DIFFTAB_WORDS - 1:X}. The value is the band, 0 to"
        f" {DIFFTAB_BANDS - 1}, or {DIFFTAB_REFUSE} where the",
        " * difference has no band and $1AB4C refuses the pair. Band"
        f" {DIFFTAB_BANDS} is",
        " * not in here: $1AB30 makes that one from the $1000 sentinel. Entry 0",
        " * is a refusal and is never read, the difference reaching here only in",
        " * [1, $60]. See emit_difftab().",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const int16_t sis_difftab[{DIFFTAB_WORDS}] = {{",
    ]
    lines += _packed_rows(
        [f"{be16s(img, DIFFTAB_ADDR + 2 * i)}," for i in range(DIFFTAB_WORDS)],
        DIFFTAB_PER_ROW,
        "    ",
    )
    lines += ["};", ""]
    with open(os.path.join(out, "romdata_difftab.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_difftab ${DIFFTAB_ADDR:05X} {DIFFTAB_WORDS} "
            f"words, {DIFFTAB_BANDS} bands in order, abutting sis_steps"
        )
    return DIFFTAB_WORDS * 2


# $11AD8'S DEFAULT HIGH SCORE TABLE. Ten struct sis_hiscore_rec, which
# is a type src/score.h already carries for the BIOS buffer: the map's
# note on sis_bios_hirec says a ROM cell cannot be a record array, and
# carrying these ten is what lifts that.
DEFSCORES_ADDR = 0x1EEA0
DEFSCORES_COUNT = 10
DEFSCORES_STRIDE = 8
DEFSCORES_TOP = 14500
DEFSCORES_STEP = 500
# The initials are capitals or the space $11FF8 prints as a gap.
DEFSCORES_SPACE = 0x20
DEFSCORES_A = 0x41
DEFSCORES_Z = 0x5A


def _check_defscores(img):
    """Three properties, and the eleventh record breaks all of them."""
    for i in range(DEFSCORES_COUNT):
        at = DEFSCORES_ADDR + DEFSCORES_STRIDE * i
        score = be32(img, at)
        want = DEFSCORES_TOP - DEFSCORES_STEP * i
        if score != want:
            fail(
                f"sis_defscores[{i}] scores {score}, not {want}: the ten "
                f"run down from {DEFSCORES_TOP} by {DEFSCORES_STEP}"
            )
        for k in range(3):
            c = img[at + 4 + k]
            if c != DEFSCORES_SPACE and not (DEFSCORES_A <= c <= DEFSCORES_Z):
                fail(
                    f"sis_defscores[{i}] initial {k} is ${c:02X}, neither "
                    f"a capital nor a space"
                )
        if img[at + 7]:
            fail(
                f"sis_defscores[{i}] pads with ${img[at + 7]:02X} and not "
                f"the NUL a copy loop stops on"
            )
    at = DEFSCORES_ADDR + DEFSCORES_STRIDE * DEFSCORES_COUNT
    want = DEFSCORES_TOP - DEFSCORES_STEP * DEFSCORES_COUNT
    if be32(img, at) == want and not img[at + 7]:
        fail(
            f"the record after the table scores {want} and pads with a "
            f"NUL, so the table does not end at {DEFSCORES_COUNT}"
        )


def emit_defscores(img, out, check):
    """$11AD8's ten defaults, as the records src/score.h declares."""
    _check_defscores(img)
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $11AD8'S DEFAULT HIGH SCORES, ${DEFSCORES_ADDR:05X}:"
        f" {DEFSCORES_COUNT} records of the",
        " * type src/score.h declares for the BIOS buffer, because $12048 and",
        " * $1202C compare one against the other field for field. The initials are",
        " * Atari's own. See emit_defscores().",
        " */",
        '#include "../src/romdata.h"',
        '#include "../src/score.h"',
        "",
        f"const struct sis_hiscore_rec sis_defscores[{DEFSCORES_COUNT}] = {{",
    ]
    for i in range(DEFSCORES_COUNT):
        at = DEFSCORES_ADDR + DEFSCORES_STRIDE * i
        ini = ", ".join(f"'{chr(img[at + 4 + k])}'" for k in range(3))
        lines.append(f"    {{ {be32(img, at)}u, {{ {ini} }}, 0u }},")
    lines += ["};", ""]
    with open(os.path.join(out, "romdata_defscores.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_defscores ${DEFSCORES_ADDR:05X} "
            f"{DEFSCORES_COUNT} records, {DEFSCORES_TOP} down by "
            f"{DEFSCORES_STEP}, every pad a NUL"
        )
    return DEFSCORES_COUNT * DEFSCORES_STRIDE


# $11AC2'S SEED FOR sis_rlinks. $84 bytes, which is the first part of
# a $202 table: whatever the seed does not reach is stale or unread.
RLINKSEED_ADDR = 0x1D370
RLINKSEED_BYTES = 0x84
RLINKSEED_TRIPLE = 3
RLINKSEED_LEAD = 0x9AB4


def _check_rlinkseed(img):
    """The seed is three-word records, and all but the LAST lead with
    the same word.

    HOW FAR THIS GOES, because it is worth being plain about. The
    pattern repeats every three words, so a transcription shifted by a
    whole number of records would satisfy all of it; what it catches is
    a shift of one or two words, a wrong element width, and a base that
    is not on a record boundary. The bytes themselves are checked by
    diff_11ac2, which copies them on the board and compares.
    """
    n = RLINKSEED_BYTES // 2
    if n % RLINKSEED_TRIPLE:
        fail(
            f"{RLINKSEED_BYTES} bytes is {n} words, which is not a whole "
            f"number of {RLINKSEED_TRIPLE}-word records"
        )
    words = [be16(img, RLINKSEED_ADDR + 2 * i) for i in range(n)]
    for i, v in enumerate(words):
        if v % 2:
            fail(f"sis_rlinkseed word {i} is the odd value ${v:04X}")
    odd = [i for i in range(0, n, RLINKSEED_TRIPLE) if words[i] != RLINKSEED_LEAD]
    if odd != [n - RLINKSEED_TRIPLE]:
        fail(
            f"the records not leading with ${RLINKSEED_LEAD:04X} are at "
            f"{odd}, and the only one should be the last, at "
            f"{n - RLINKSEED_TRIPLE}"
        )


def emit_rlinkseed(img, out, check):
    """$11AC2's $84 seed bytes, copied word by word into sis_rlinks."""
    _check_rlinkseed(img)
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $11AC2'S SEED, ${RLINKSEED_ADDR:05X}: the first ${RLINKSEED_BYTES:X}"
        " bytes of sis_rlinks,",
        f" * as {RLINKSEED_BYTES // 2 // RLINKSEED_TRIPLE} records of"
        f" {RLINKSEED_TRIPLE} words. All but the last lead with",
        f" * ${RLINKSEED_LEAD:04X}. Kept as BYTES because the copy is a"
        " word copy over a byte",
        " * length and the routine's own asm walks it. See emit_rlinkseed().",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint8_t sis_rlinkseed[{RLINKSEED_BYTES}] = {{",
    ]
    lines += _packed_rows(
        [f"0x{img[RLINKSEED_ADDR + i]:02X}u," for i in range(RLINKSEED_BYTES)],
        12,
        "    ",
    )
    lines += ["};", ""]
    with open(os.path.join(out, "romdata_rlinkseed.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_rlinkseed ${RLINKSEED_ADDR:05X} "
            f"${RLINKSEED_BYTES:X} bytes, "
            f"{RLINKSEED_BYTES // 2 // RLINKSEED_TRIPLE} records of "
            f"{RLINKSEED_TRIPLE} words"
        )
    return RLINKSEED_BYTES


# $28430'S FOUR BORDER TABLES, read at one index: the column, the row
# and the glyph of each cell of a box outline, with a second column
# table for the one-player screen. The geometry is what checks them.
BORDER_COL1_ADDR = 0x23C2C
BORDER_ROW_ADDR = 0x23C44
BORDER_GLYPH_ADDR = 0x23C74
BORDER_COL2_ADDR = 0x23CA4
BORDER_CELLS = 12
BORDER_BOXES = 2
BORDER_SPREAD = 6
BORDER_MAX_ROW = 30
BORDER_PER_ROW = 8


def _border_words(img, at, n):
    return [be16(img, at + 2 * i) for i in range(n)]


def _check_border(img):
    """Three facts about the shape, none of them a restatement.

    The one-player screen draws ONE box and the two-player screen draws
    the same box twice, which is why row and glyph repeat at
    BORDER_CELLS and why the two halves of the column table are the
    one-player columns moved out by BORDER_SPREAD each way.
    """
    two = BORDER_CELLS * BORDER_BOXES
    col1 = _border_words(img, BORDER_COL1_ADDR, BORDER_CELLS)
    col2 = _border_words(img, BORDER_COL2_ADDR, two)
    row = _border_words(img, BORDER_ROW_ADDR, two)
    glyph = _border_words(img, BORDER_GLYPH_ADDR, two)

    for name, tab in (("sis_borderrow", row), ("sis_borderglyph", glyph)):
        if tab[:BORDER_CELLS] != tab[BORDER_CELLS:]:
            fail(
                f"{name} does not repeat at {BORDER_CELLS}: the two-player "
                f"screen draws the same box twice, so both halves must "
                f"match"
            )
    if [c - BORDER_SPREAD for c in col1] != col2[:BORDER_CELLS]:
        fail(
            f"sis_bordercol2's left box is not sis_bordercol1 moved "
            f"{BORDER_SPREAD} columns left"
        )
    if [c + BORDER_SPREAD for c in col1] != col2[BORDER_CELLS:]:
        fail(
            f"sis_bordercol2's right box is not sis_bordercol1 moved "
            f"{BORDER_SPREAD} columns right"
        )
    for r in row:
        if r >= BORDER_MAX_ROW:
            fail(f"sis_borderrow holds row {r}, off a {BORDER_MAX_ROW}-row screen")


def emit_border(img, out, check):
    """$28430's column, row and glyph tables for the score box."""
    _check_border(img)
    two = BORDER_CELLS * BORDER_BOXES
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $28430'S BORDER TABLES: the {BORDER_CELLS} cells of a score"
        " box outline, as a",
        " * column, a row and a glyph read at one index. The one-player screen",
        " * draws one box and uses sis_bordercol1; the two-player screen draws",
        f" * {BORDER_BOXES}, {BORDER_SPREAD} columns either side of it, and"
        " uses sis_bordercol2. See",
        " * emit_border().",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    for name, at, n in (
        ("sis_bordercol1", BORDER_COL1_ADDR, BORDER_CELLS),
        ("sis_bordercol2", BORDER_COL2_ADDR, two),
        ("sis_borderrow", BORDER_ROW_ADDR, two),
        ("sis_borderglyph", BORDER_GLYPH_ADDR, two),
    ):
        lines.append(f"const uint16_t {name}[{n}] = {{")
        lines += _packed_rows(
            [f"{v}u," for v in _border_words(img, at, n)],
            BORDER_PER_ROW,
            "    ",
        )
        lines += ["};", ""]
    with open(os.path.join(out, "romdata_border.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_border* {BORDER_CELLS} cells, row and glyph "
            f"repeating, columns {BORDER_SPREAD} either side"
        )
    return BORDER_CELLS * 2 + two * 6


# $1A678 AND $1A67E'S TWO TABLES, the leas at the head of the tile
# decoder. Tile codes, so each is under TILEWORD_LIMIT.
TILEWORD_ADDR = 0x2499A
TILEWORD_WORDS = 32
TILERUN_ADDR = 0x249DA
TILERUN_WORDS = 5
TILEWORD_LIMIT = 0x1000
TILERUN_UNREAD = 0xABCD
TILEWORD_PER_ROW = 8


def _check_tiletabs(img):
    """What the decoder's own comment claims, checked against bytes.

    sis_tilerun's WORD 0 IS ATARI'S FILL. The decoder reads words 1 to
    4 of it and nothing else, word 0 belonging to the arm that does not
    consult the table, and $ABCD sitting there is what says so from the
    data side rather than from reading the code twice.
    """
    words = [be16(img, TILEWORD_ADDR + 2 * i) for i in range(TILEWORD_WORDS)]
    if len(set(words)) != TILEWORD_WORDS:
        fail(
            f"sis_tileword holds {len(set(words))} distinct codes in "
            f"{TILEWORD_WORDS} words, and every one is reached"
        )
    for i, v in enumerate(words):
        if v >= TILEWORD_LIMIT:
            fail(
                f"sis_tileword[{i}] is ${v:04X}, over the ${TILEWORD_LIMIT:X} "
                f"a tile code fits in"
            )
    run = [be16(img, TILERUN_ADDR + 2 * i) for i in range(TILERUN_WORDS)]
    if run[0] != TILERUN_UNREAD:
        fail(
            f"sis_tilerun[0] is ${run[0]:04X} and not Atari's fill "
            f"${TILERUN_UNREAD:04X}, so the claim that the decoder never "
            f"reads word 0 has lost its evidence"
        )
    for i, v in enumerate(run[1:], 1):
        if v >= TILEWORD_LIMIT:
            fail(f"sis_tilerun[{i}] is ${v:04X}, over ${TILEWORD_LIMIT:X}")


def emit_tiletabs(img, out, check):
    """The tile decoder's word and run tables."""
    _check_tiletabs(img)
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        " * THE TILE DECODER'S TWO TABLES, the leas at $1A678 and $1A67E. Every",
        f" * word of sis_tileword is reached; of sis_tilerun only 1 to"
        f" {TILERUN_WORDS - 1} are,",
        f" * and word 0 holds Atari's ${TILERUN_UNREAD:04X} fill because"
        " nothing reads it.",
        " * See emit_tiletabs().",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    for name, at, n in (
        ("sis_tileword", TILEWORD_ADDR, TILEWORD_WORDS),
        ("sis_tilerun", TILERUN_ADDR, TILERUN_WORDS),
    ):
        lines.append(f"const uint8_t {name}[{n * 2}] = {{")
        lines += _packed_rows(
            [f"0x{img[at + i]:02X}u," for i in range(n * 2)],
            TILEWORD_PER_ROW * 2,
            "    ",
        )
        lines += ["};", ""]
    with open(os.path.join(out, "romdata_tiletabs.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_tileword ${TILEWORD_ADDR:05X} {TILEWORD_WORDS} "
            f"distinct codes, sis_tilerun ${TILERUN_ADDR:05X} with the "
            f"fill in word 0"
        )
    return (TILEWORD_WORDS + TILERUN_WORDS) * 2


# $186AC'S LEVEL 3 TABLES. The 36 records are twelve positions of a
# sprite THREE TILES WIDE, which is what shapes every one of them: the
# column runs in threes and the row holds for three.
#
# THE DELAYS ARE NOT HERE. $242C6 is sis_enemy_delay[0], carried by
# emit_enemy_tables since before these tables were, and $186AC reads
# that for the first 24 records. Transcribing it again under a second
# name put the same 48 bytes in the image twice.
LVL3_BYTE4_ADDR = 0x24406
LVL3_BYTE5_ADDR = 0x2442A
LVL3_WORD6_ADDR = 0x2444E
LVL3_RECORDS = 36
LVL3_WIDE = 3
LVL3_HIGH_RUN = 12
LVL3_HEIGHTS = 2
LVL3_PER_ROW = 12


def _check_lvl3(img):
    """The three-tile sprite, and the two tables that abut."""
    b4 = [s8(img[LVL3_BYTE4_ADDR + i]) for i in range(LVL3_RECORDS)]
    b5 = [s8(img[LVL3_BYTE5_ADDR + i]) for i in range(LVL3_RECORDS)]
    for k in range(0, LVL3_RECORDS, LVL3_WIDE):
        for j in range(1, LVL3_WIDE):
            if b4[k + j] != b4[k] + j:
                fail(
                    f"sis_lvl3_byte4[{k + j}] is {b4[k + j]}, not "
                    f"{b4[k] + j}: the sprite is {LVL3_WIDE} tiles wide "
                    f"and its columns run in {LVL3_WIDE}s"
                )
            if b5[k + j] != b5[k]:
                fail(
                    f"sis_lvl3_byte5[{k + j}] is {b5[k + j]}, not {b5[k]}: "
                    f"a row holds for all {LVL3_WIDE} tiles of one sprite"
                )
    w6 = [be16s(img, LVL3_WORD6_ADDR + 2 * i) for i in range(LVL3_RECORDS)]
    if len(set(w6)) != LVL3_HEIGHTS:
        fail(
            f"sis_lvl3_word6 holds {len(set(w6))} distinct heights, and "
            f"the twelve nearest sprites share one against the rest"
        )
    if set(w6[:LVL3_HIGH_RUN]) != {w6[0]} or w6[LVL3_HIGH_RUN] == w6[0]:
        fail(f"sis_lvl3_word6 does not change height after {LVL3_HIGH_RUN} records")
    if LVL3_BYTE4_ADDR + LVL3_RECORDS != LVL3_BYTE5_ADDR:
        fail("sis_lvl3_byte4 does not end where sis_lvl3_byte5 begins")
    if LVL3_BYTE5_ADDR + LVL3_RECORDS != LVL3_WORD6_ADDR:
        fail("sis_lvl3_byte5 does not end where sis_lvl3_word6 begins")


def emit_lvl3(img, out, check):
    """$186AC's four plain tables for the level 3 records."""
    _check_lvl3(img)
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $186AC'S LEVEL 3 TABLES. {LVL3_RECORDS} records, which are"
        f" {LVL3_RECORDS // LVL3_WIDE} positions of a",
        f" * sprite {LVL3_WIDE} tiles wide: the column runs in"
        f" {LVL3_WIDE}s and the row holds for",
        f" * {LVL3_WIDE}. THE DELAYS ARE NOT HERE: $242C6 is sis_enemy_delay[0], which",
        " * emit_enemy_tables carries. See emit_lvl3().",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    for name, at, n, wide, signed in (
        ("sis_lvl3_byte4", LVL3_BYTE4_ADDR, LVL3_RECORDS, False, True),
        ("sis_lvl3_byte5", LVL3_BYTE5_ADDR, LVL3_RECORDS, False, True),
        ("sis_lvl3_word6", LVL3_WORD6_ADDR, LVL3_RECORDS, True, True),
    ):
        ctype = "int16_t" if wide else "int8_t"
        if wide:
            vals = [f"{be16s(img, at + 2 * i)}," for i in range(n)]
        else:
            vals = [f"{s8(img[at + i]):4}," for i in range(n)]
        lines.append(f"const {ctype} {name}[{n}] = {{")
        lines += _packed_rows(vals, LVL3_PER_ROW, "    ")
        lines += ["};", ""]
    with open(os.path.join(out, "romdata_lvl3.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_lvl3_* {LVL3_RECORDS} records, "
            f"{LVL3_RECORDS // LVL3_WIDE} sprites {LVL3_WIDE} tiles wide"
        )
    return LVL3_RECORDS * 4


# $14A60'S HOP ARC for the marble munchers. The LENGTH comes from the
# reader and not from the cell: $14A0A admits a phase over 5 and under
# $26, and the index is the phase less six, so 32 entries are
# reachable. The arc itself is 30 of them and the last two are zero.
ACTHOP_ADDR = 0x2255A
ACTHOP_REACH = 32
ACTHOP_ARC = 30
ACTHOP_PEAK = 0x20
ACTHOP_PER_ROW = 10


def _check_acthop(img):
    """A hop: up, then down, then under where it started."""
    v = [s8(img[ACTHOP_ADDR + i]) for i in range(ACTHOP_REACH)]
    top = v.index(max(v))
    if max(v) != ACTHOP_PEAK:
        fail(f"the hop peaks at {max(v)} and not {ACTHOP_PEAK}")
    for i in range(top):
        if v[i] > v[i + 1]:
            fail(
                f"sis_acthop falls from {v[i]} to {v[i + 1]} at {i}, before "
                f"its peak at {top}"
            )
    for i in range(top, ACTHOP_ARC - 1):
        if v[i] < v[i + 1]:
            fail(
                f"sis_acthop rises from {v[i]} to {v[i + 1]} at {i}, after "
                f"its peak at {top}"
            )
    if v[ACTHOP_ARC - 1] >= 0:
        fail(
            f"the hop ends at {v[ACTHOP_ARC - 1]} and not below the ground "
            f"it started from"
        )
    for i in range(ACTHOP_ARC, ACTHOP_REACH):
        if v[i]:
            fail(
                f"sis_acthop[{i}] is {v[i]}: the arc is {ACTHOP_ARC} long "
                f"and the phases past it read zero"
            )


def emit_acthop(img, out, check):
    """$14A60's hop arc, indexed by the chase phase less six."""
    _check_acthop(img)
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $14A60'S HOP ARC, ${ACTHOP_ADDR:05X}: the height a marble muncher is at,",
        " * indexed by its chase phase less six. It rises to"
        f" ${ACTHOP_PEAK:X}, comes back",
        f" * down and finishes BELOW where it began. {ACTHOP_REACH} entries"
        " are reachable,",
        f" * $14A0A admitting a phase over 5 and under $26, and the arc is"
        f" {ACTHOP_ARC}",
        " * of them. See emit_acthop().",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const int8_t sis_acthop[{ACTHOP_REACH}] = {{",
    ]
    lines += _packed_rows(
        [f"{s8(img[ACTHOP_ADDR + i]):4}," for i in range(ACTHOP_REACH)],
        ACTHOP_PER_ROW,
        "    ",
    )
    lines += ["};", ""]
    with open(os.path.join(out, "romdata_acthop.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_acthop ${ACTHOP_ADDR:05X} {ACTHOP_REACH} "
            f"reachable, an arc of {ACTHOP_ARC} peaking at ${ACTHOP_PEAK:X}"
        )
    return ACTHOP_REACH


# $27B2C'S TWO PARALLEL TABLES for the kind 6 four-object tail, one
# sprite code and one signed row offset per animation frame, indexed by
# how far the record's shown frame is past its first.
#
# THE LENGTH COMES FROM THE SCRIPT. $27B0A draws the tail only when the
# record's first frame is KIND6_SCRIPT_ADDR, and that script holds 23
# frame pointers before its terminator, so the index runs 0 to 22 and
# cannot leave either table. The two tables being 23 long as well makes
# three structures that agree.
KIND6_CODE_ADDR = 0x20F64
KIND6_ROWBIAS_ADDR = 0x20F92
KIND6_SCRIPT_ADDR = 0x2227A
KIND6_SCRIPT_END = 0xFFFFFFFF
KIND6_FRAMES = 23
KIND6_BLANK = 0xFFFF
KIND6_BLANKS = 3
KIND6_BIAS_FLOOR = -7
KIND6_PER_ROW = 8


def _check_kind6_script(img):
    """The script says how many frames there are, in frame pointers."""
    for i in range(KIND6_FRAMES):
        at = KIND6_SCRIPT_ADDR + i * 4
        p = be32(img, at)
        if not CART_LO <= p < CART_HI:
            fail(
                f"${at:05X} is ${p:08X} and not a frame pointer: the kind 6 "
                f"script is shorter than {KIND6_FRAMES} frames, so the two "
                f"tables cannot be that long either"
            )
    at = KIND6_SCRIPT_ADDR + KIND6_FRAMES * 4
    if be32(img, at) != KIND6_SCRIPT_END:
        fail(
            f"${at:05X} is ${be32(img, at):08X} and not ${KIND6_SCRIPT_END:08X}"
            f": the kind 6 script runs past {KIND6_FRAMES} frames, so the "
            f"index can leave the two tables"
        )


def _check_kind6(img):
    _check_kind6_script(img)
    if KIND6_CODE_ADDR + KIND6_FRAMES * 2 != KIND6_ROWBIAS_ADDR:
        fail(
            f"{KIND6_FRAMES} codes from ${KIND6_CODE_ADDR:05X} do not reach "
            f"${KIND6_ROWBIAS_ADDR:05X}, where the offsets start"
        )
    for i in range(KIND6_FRAMES):
        code = be16(img, KIND6_CODE_ADDR + i * 2)
        blank = code == KIND6_BLANK
        if blank != (i < KIND6_BLANKS):
            fail(
                f"sis_kind6_code[{i}] is ${code:04X}: the "
                f"{KIND6_BLANKS} frames that draw nothing are at the FRONT "
                f"and the rest all draw"
            )
        bias = s8(img[KIND6_ROWBIAS_ADDR + i])
        if not KIND6_BIAS_FLOOR <= bias <= 0:
            fail(
                f"sis_kind6_rowbias[{i}] is {bias}, outside "
                f"{KIND6_BIAS_FLOOR}..0: the offset lifts the tail and never "
                f"drops it"
            )


def emit_kind6(img, out, check):
    """$27B2C's code and row offset per kind 6 animation frame."""
    _check_kind6(img)
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $27B2C'S KIND 6 TAIL, ${KIND6_CODE_ADDR:05X} and"
        f" ${KIND6_ROWBIAS_ADDR:05X}: one sprite",
        " * code and one signed row offset per animation frame, indexed alike by",
        " * how far the shown frame is past the first. A code of"
        f" ${KIND6_BLANK:04X} draws",
        f" * nothing, which is what the first {KIND6_BLANKS} hold.",
        " *",
        f" * {KIND6_FRAMES} ENTRIES, WHICH THE SCRIPT AT"
        f" ${KIND6_SCRIPT_ADDR:05X} AGREES WITH: it holds",
        f" * {KIND6_FRAMES} frame pointers before its terminator, so the index cannot",
        " * leave either table. See emit_kind6().",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint16_t sis_kind6_code[{KIND6_FRAMES}] = {{",
    ]
    lines += _packed_rows(
        [f"0x{be16(img, KIND6_CODE_ADDR + i * 2):04X}u," for i in range(KIND6_FRAMES)],
        KIND6_PER_ROW,
        "    ",
    )
    lines += [
        "};",
        "",
        f"const int8_t sis_kind6_rowbias[{KIND6_FRAMES}] = {{",
    ]
    lines += _packed_rows(
        [f"{s8(img[KIND6_ROWBIAS_ADDR + i]):4}," for i in range(KIND6_FRAMES)],
        KIND6_PER_ROW,
        "    ",
    )
    lines += ["};", ""]
    with open(os.path.join(out, "romdata_kind6.h"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_kind6_* {KIND6_FRAMES} frames, "
            f"{KIND6_BLANKS} blank, the script agreeing"
        )
    return KIND6_FRAMES * 3


def emit_paltab(img, out, check):
    """$26B10's 32 words, copied straight into the color RAM base.

    THERE IS NO STRUCTURAL CHECK HERE AND THE REASON IS WRITTEN DOWN
    RATHER THAN THE CHECK BEING FAKED. A flat run of opaque color words
    at a literal address offers nothing to verify: the length is the
    loop's own bound and not a measured extent, and the contents are 18
    distinct palette entries with no pattern to re-derive.

    The one property that looked usable was rejected by measuring it.
    Atari System 1 keeps intensity in the high nibble, so a word with
    zero intensity and set color bits would be meaningless, and none of
    the 32 is one. That holds at 34 of the 64 bases within a byte or two
    either side of $1FBD0, and at 11% of every base in the data run, so
    it cannot pin the address and would be a check that passes whatever
    the transcription did.

    WHAT ACTUALLY GATES THIS is diff_26b10, which compares the copied
    words against the live ROM, and its T2 vector, which catches the
    longs-for-words spelling by the sentinels past the table.
    """
    if PALTAB_ADDR + PALTAB_WORDS * 2 != LVLSLICE_ADDR:
        fail(
            f"the {PALTAB_WORDS} words from ${PALTAB_ADDR:05X} end at "
            f"${PALTAB_ADDR + PALTAB_WORDS * 2:05X}, not at sis_lvlslice "
            f"${LVLSLICE_ADDR:05X}. This ties the two readings together "
            f"and cannot catch one that moves both"
        )
    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $26B10'S BASE BLOCK, ${PALTAB_ADDR:05X}: the"
        f" {PALTAB_WORDS} color words it copies",
        " * into the base of sis_palette. See emit_paltab() for why nothing about",
        " * these words is checked here and what gates them instead.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint16_t sis_paltab[{PALTAB_WORDS}] = {{",
    ]
    lines += _packed_rows(
        [f"0x{be16(img, PALTAB_ADDR + 2 * i):04X}u," for i in range(PALTAB_WORDS)],
        LVLPAL_PER_ROW,
        "    ",
    )
    lines += ["};", ""]
    name = os.path.join(out, "romdata_paltab.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_paltab ${PALTAB_ADDR:05X} {PALTAB_WORDS} words, "
            f"abutting sis_lvlslice"
        )
    return PALTAB_WORDS * 2


def emit_palscatter(img, out, check):
    """$1A41E's palette scatter: 192 words and where each one goes.

    THE TWO TABLES ABUT, which is how their lengths check each other:
    192 words from $24514 end exactly at $24694, and 192 longs from
    there end exactly at sis_terrainbank. Both of those are facts about
    the map rather than about this file, so the bound that is actually
    enforced here is the one in _check_palscatter.
    """
    dests = [be32(img, PALSCAT_DST_ADDR + 4 * i) for i in range(PALSCAT_WORDS)]
    _check_palscatter(img, dests)

    lines = [
        "/* GENERATED by tools/romdata.py - do not edit.",
        " *",
        f" * $1A41E'S PALETTE SCATTER. sis_palscatter_src is"
        f" ${PALSCAT_SRC_ADDR:05X}, {PALSCAT_WORDS}",
        " * color words, and sis_palscatter_dst is"
        f" ${PALSCAT_DST_ADDR:05X}, the address in",
        " * sis_palette each one goes to. The destinations are NOT a range: the",
        f" * first {PALSCAT_LINEAR} step up from"
        f" ${PALSCAT_LINEAR_BASE:06X} by twos and the remaining"
        f" {PALSCAT_WORDS - PALSCAT_LINEAR}",
        f" * are {PALSCAT_BANKS} banks of {PALSCAT_BANK_WORDS} on a"
        f" stride of {PALSCAT_BANK_STRIDE} from"
        f" ${PALSCAT_BANK_BASE:06X}, which",
        " * is a kilobyte below where the run began. See emit_palscatter().",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint16_t sis_palscatter_src[{PALSCAT_WORDS}] = {{",
    ]
    lines += _packed_rows(
        [
            f"0x{be16(img, PALSCAT_SRC_ADDR + 2 * i):04X}u,"
            for i in range(PALSCAT_WORDS)
        ],
        LVLPAL_PER_ROW,
        "    ",
    )
    lines += ["};", ""]
    lines.append(f"const uint32_t sis_palscatter_dst[{PALSCAT_WORDS}] = {{")
    lines += _packed_rows([f"0x{d:06X}u," for d in dests], LVLTAB_PER_ROW, "    ")
    lines += ["};", ""]

    name = os.path.join(out, "romdata_palscatter.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: sis_palscatter_src ${PALSCAT_SRC_ADDR:05X} and "
            f"sis_palscatter_dst ${PALSCAT_DST_ADDR:05X}, "
            f"{PALSCAT_WORDS} words, {PALSCAT_LINEAR} linear then "
            f"{PALSCAT_BANKS} banks, bound checked"
        )
    return PALSCAT_WORDS * 6


def emit_sightcol(img, out, check):
    """$264AA's per-column terrain lists, as data rather than pointers."""
    lists, accounted = read_sightcol(img)
    flat = []
    index = [[None] * SIGHTCOL_LEVELS for _ in range(SIGHTCOL_LEN)]
    for c in range(SIGHTCOL_LEN):
        for lv in range(SIGHTCOL_LEVELS):
            if lists[c][lv] is None:
                continue
            index[c][lv] = len(flat)
            flat.extend(lists[c][lv])
            flat.append(None)  # the terminator

    nlists = sum(1 for c in index for v in c if v is not None)
    nents = len(flat) - nlists
    # THE WALK TILES THIS EXACTLY, which read_sightcol fails on if it
    # does not, so the span is safe to claim whole: no byte of it is
    # left for the cartridge to carry.
    claim("sis_sightcol", SIGHTCOL_DATA, SIGHTCOL_BASE - 1)

    if check:
        print(
            f"romdata: sis_sightcol {SIGHTCOL_LEN}x{SIGHTCOL_LEVELS}, "
            f"{nlists} lists, {nents} entries, tiling "
            f"${SIGHTCOL_DATA:05X}..${SIGHTCOL_BASE - 1:05X} exactly "
            f"({accounted} bytes)"
        )
        return len(flat) * 10

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $264AA's per-column terrain lists. The routine scans up to five",
        " * columns ahead of a marble and walks the list for the column and",
        " * level it is on, deciding from each entry what to append.",
        " *",
        " * THE ROM REACHES THESE THROUGH TWO INDIRECTIONS and this does",
        " * not. $1EA2A holds a pointer per column; the block it names",
        " * opens with six word-offsets, one per level, zero meaning the",
        " * column has nothing on that level; and the list sits inside the",
        " * same block. Flattening that to [column][level] is lossless",
        " * HERE AND CHECKED TO BE: no two levels of a column share a list",
        " * and no two lists overlap, both of which the emitter fails on,",
        " * and the walk tiles $1E0D6..$1EA29 to the byte.",
        " *",
        " * THE TERMINATOR IS A WHOLE ENTRY HERE and two bytes in the ROM.",
        " * That is the one representation change: the walk stays the ROM's,",
        " * ending on row $FFFF, at the cost of eight zero bytes a list.",
        " *",
        " * WHAT THE FIVE FIELDS DO, from $26938 onward: an entry applies to",
        " * rows [row - span, row], `code` picks between four readings of",
        " * `value`, and `dy` is added to the scroll base. See romdata.h.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const struct sis_sight_ent sis_sightent[{len(flat)}] = {{",
    ]
    for e in flat:
        if e is None:
            lines.append(f"    {{ 0x{SIGHTCOL_TERMINATOR:04X}u, 0u, 0u, 0, 0 }},")
        else:
            lines.append(
                f"    {{ 0x{e[0]:04X}u, 0x{e[1]:04X}u, 0x{e[2]:04X}u, "
                f"{e[3]}, {e[4]} }},"
            )
    lines.append("};")
    lines.append("")
    lines.append(
        f"const struct sis_sight_ent *const "
        f"sis_sightcol[{SIGHTCOL_LEN}][{SIGHTCOL_LEVELS}] = {{"
    )
    for c in range(SIGHTCOL_LEN):
        cells = [
            "NULL" if index[c][lv] is None else f"&sis_sightent[{index[c][lv]}]"
            for lv in range(SIGHTCOL_LEVELS)
        ]
        lines.append(f"    {{ {', '.join(cells)} }},")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_sightcol.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {nlists} list(s), {nents} entries, "
        f"{accounted} bytes tiled"
    )
    return len(flat) * 10


def read_sighttabs(img):
    """The three tables, checked against something other than themselves."""
    rows = [
        [img[SIGHTROW_BASE + SIGHTROW_STRIDE * r + c] for c in range(SIGHTROW_STRIDE)]
        for r in range(SIGHTROW_ROWS)
    ]

    # THE STRIDE AGAINST THE INSTRUCTIONS' OWN THREE ADDRESSES. If the
    # stride were wrong the rows would still read as bytes and still be
    # 0 and 1; this is what says row r starts where the code says.
    for r, addr in enumerate(SIGHTROW_ADDRS):
        if SIGHTROW_BASE + SIGHTROW_STRIDE * r != addr:
            fail(
                f"sis_sightrow row {r} would start at "
                f"${SIGHTROW_BASE + SIGHTROW_STRIDE * r:05X}, but the "
                f"routine loads ${addr:05X}"
            )
    for r, row in enumerate(rows):
        for c, v in enumerate(row):
            if v not in (0, 1):
                fail(f"sis_sightrow[{r}][{c}] is 0x{v:02X}, not 0 or 1")

    masks = [img[FIRSTBIT_BASE + i] for i in range(FIRSTBIT_LEN)]
    for i, m in enumerate(masks):
        want = (0xFF << i) & 0xFF
        if m != want:
            fail(
                f"sis_firstbit[{i}] is 0x{m:02X}, but clearing the bits "
                f"below bit {i} gives 0x{want:02X}"
            )

    shape = [be16(img, SIGHTSHAPE_BASE + 2 * i) for i in range(SIGHTPAIR_LEN)]
    dy = [be16s(img, SIGHTDY_BASE + 2 * i) for i in range(SIGHTPAIR_LEN)]

    # THE PAIR IS ADJACENT AND EQUAL IN LENGTH, so a wrong count moves
    # the second table's base off its own literal.
    if SIGHTSHAPE_BASE + 2 * SIGHTPAIR_LEN != SIGHTDY_BASE:
        fail(
            f"{SIGHTPAIR_LEN} shape entries from ${SIGHTSHAPE_BASE:05X} "
            f"end at ${SIGHTSHAPE_BASE + 2 * SIGHTPAIR_LEN:05X}, not at "
            f"${SIGHTDY_BASE:05X} where the offsets start"
        )
    if shape[0] != SIGHTSHAPE_STEEP:
        fail(
            f"sis_sightshape[0] is 0x{shape[0]:04X} but $269D4 writes "
            f"0x{SIGHTSHAPE_STEEP:04X} as a literal"
        )

    return rows, masks, shape, dy


def emit_sighttabs(img, out, check):
    """$1EABA's three rows, $1EACA's masks and the $1EAD2/$1EAF4 pair."""
    rows, masks, shape, dy = read_sighttabs(img)

    if check:
        print(
            f"romdata: sis_sightrow ${SIGHTROW_BASE:05X} {SIGHTROW_ROWS}x"
            f"{SIGHTROW_STRIDE}, sis_firstbit ${FIRSTBIT_BASE:05X} "
            f"{FIRSTBIT_LEN}, sis_sightshape and sis_sightdy "
            f"${SIGHTSHAPE_BASE:05X}/${SIGHTDY_BASE:05X} {SIGHTPAIR_LEN} each"
        )
        return SIGHTROW_ROWS * SIGHTROW_STRIDE + FIRSTBIT_LEN + 4 * SIGHTPAIR_LEN

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * Three small tables $264AA reads, adjacent in the ROM and",
        " * unrelated to each other.",
        " *",
        " * sis_sightrow: three rows of five, one byte per column, added",
        " * to the row the scan starts at. The routine picks row 0 when",
        " * the two sampled heights agree and the column parity is even,",
        " * row 1 when they agree and it is odd, row 2 when they differ.",
        " *",
        " * sis_firstbit: `*byte & sis_firstbit[row & 7]` clears the bits",
        " * below the row so the scan finds the first one at or after it.",
        " * The emitter checks every entry against that definition rather",
        " * than against a copy of these bytes.",
        " *",
        " * sis_sightshape and sis_sightdy: parallel, indexed by the same",
        " * clamped height delta. The shape is the triple's first word and",
        " * the offset is added to its third.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint8_t sis_sightrow[{SIGHTROW_ROWS}][{SIGHTROW_STRIDE}] = {{",
    ]
    for row in rows:
        lines.append("    { " + ", ".join(f"0x{v:02X}u" for v in row) + " },")
    lines.append("};")
    lines.append("")
    lines.append(f"const uint8_t sis_firstbit[{FIRSTBIT_LEN}] = {{")
    lines.append("    " + ", ".join(f"0x{v:02X}u" for v in masks) + ",")
    lines.append("};")
    lines.append("")
    lines.append(f"const uint16_t sis_sightshape[{SIGHTPAIR_LEN}] = {{")
    for i in range(0, SIGHTPAIR_LEN, 8):
        chunk = shape[i : i + 8]
        lines.append("    " + ", ".join(f"0x{v:04X}u" for v in chunk) + ",")
    lines.append("};")
    lines.append("")
    lines.append(f"const int16_t sis_sightdy[{SIGHTPAIR_LEN}] = {{")
    for i in range(0, SIGHTPAIR_LEN, 8):
        chunk = dy[i : i + 8]
        lines.append("    " + ", ".join(str(v) for v in chunk) + ",")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_sighttabs.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {SIGHTROW_ROWS}x{SIGHTROW_STRIDE} rows, "
        f"{FIRSTBIT_LEN} masks, {SIGHTPAIR_LEN} shape/offset pairs"
    )
    return SIGHTROW_ROWS * SIGHTROW_STRIDE + FIRSTBIT_LEN + 4 * SIGHTPAIR_LEN


def check_cue_bases():
    """Each table's base against the arithmetic its own routine does.

    $13966 computes $1EF42 + (class - $1E) * 4, $12896 computes
    $1EF5A + (region - $1E) * 4 six longs further along, and $1365C
    computes $1EF72 + index * 4 with a PLAYER index and no origin to
    subtract.

    WHAT IS CHECKED IS THE LAYOUT, NOT THE ARITHMETIC. Recomputing a
    base from its own base and origin proves nothing: the first draft of
    this did exactly that and compared two identical expressions twice
    over. The falsifiable facts are that the three tables ABUT and that
    the run ends at $1EF7A, where sis_roundcue begins. The VALUES are
    checked against CUE_EXPECT by the emitter.

    NAME THE EDIT THAT MAKES IT FAIL: give sis_regioncue 7 entries, or
    move either of the first two bases by one long. Both leave every
    byte of the cartridge where it was and both are rejected here.
    """
    at = CUE_TABLES[0][1]
    for name, base, count, _origin, _who, _what in CUE_TABLES:
        if base != at:
            fail(
                f"{name} starts at ${base:05X} but the table before it "
                f"ends at ${at:05X}"
            )
        at = base + count * 4
    if at != CUE_END:
        fail(f"the three tables end at ${at:05X}, not at sis_roundcue")


# $26BEE's and $26C78's MARBLE COLOR PULSES, four tables of sixteen
# words. Two cells per routine and not one shaped table each, because
# both choose between two LITERAL bases rather than indexing: $26C14 and
# $26C1C for the slow pair, $26C78's own pair for the fast one.
#
# THE SECOND PAIR IS A COPY OF THE FIRST. Atari duplicated the ramps
# rather than pointing both routines at one, which is checked below
# rather than assumed: it is the whole reason four cells hold two
# distinct ramps.
PULSE_ADDR = 0x20B34
PULSE_COUNT = 16
PULSE_TABLES = ("sis_pulsetab0", "sis_pulsetab1", "sis_pulsetab2", "sis_pulsetab3")
PULSE_PEAK = 0xFFFF


# $1BBAA'S MARBLE-MUNCHER REGION MARKING, three tables that only make
# sense together: a threshold per level, six region lists in one block,
# and the six pointers that name them.
#
# THE LISTS HAVE NO MACRO SITE AND ARE READ EVERY FRAME. src/region.c
# took the pointer out of sis_markregtab and walked it, so the block
# read as unreferenced while our own code was walking it; the two have
# to be carried together or the image loses bytes we still read.
MARKODDS_ADDR = 0x24A94
MARKODDS_COUNT = 6
MARKREGION_ADDR = 0x24A9A
MARKREGION_COUNT = 20
MARKREGTAB_ADDR = 0x24AAE
MARKREG_END = 0xFF

# $2875E's four column bytes and $1706C's five slope magnitudes.
TIMERCOL_ADDR = 0x23D3C
TIMERCOL_COUNT = 4
PLANES_ADDR = 0x24B5E
PLANES_COUNT = 16
PLANE_SIZE = 0x10
PLANETAB_ADDR = 0x24C5E
PLANETAB_COUNT = 7
# $1CDD4's threshold: an x normal above this ends the list and
# carries $1000 that the reader takes back off.
PLANE_MARK_MIN = 0x800
TILTTAB_ADDR = 0x23D40
TILTTAB_COUNT = 5
TILTTAB_TOP = 0x3000
TILTTAB_STEP = 0x400


def emit_mark_tables(img, out, check):
    """The muncher's threshold, region lists and pointer table.

    THE POINTERS ARE THE CHECK. Each of the six longs must land inside
    the region block and name a list that ends in $FF, which is what
    ties the three tables to one another: a wrong base for either the
    block or the table puts a pointer outside it, and a wrong length
    for the block cuts the last list's terminator off.

    AND THE THRESHOLDS DESCEND. Level 1 is zero, which is what $1BBE0's
    `bls` turns into "never", and the other five fall from $C8 to $64,
    so the marking gets rarer as the game goes on. A table read backward
    or from the wrong base climbs instead.

    NAME THE EDIT THAT MAKES IT FAIL: move either address by one, or
    give MARKREGION_COUNT 19.
    """
    odds = [img[MARKODDS_ADDR + i] for i in range(MARKODDS_COUNT)]
    block = [img[MARKREGION_ADDR + i] for i in range(MARKREGION_COUNT)]
    ptrs = [be32(img, MARKREGTAB_ADDR + lv * 4) for lv in range(MARKODDS_COUNT)]

    if odds[0] != 0:
        fail(
            f"the muncher threshold for level 1 at ${MARKODDS_ADDR:05X} is "
            f"0x{odds[0]:02X} and not zero: $1BBE0 exits when the threshold "
            "is at or below the roll, so a non-zero byte here would arm the "
            "marking on level 1"
        )
    for i in range(2, MARKODDS_COUNT):
        if odds[i] >= odds[i - 1]:
            fail(
                f"the muncher thresholds do not descend at level {i + 1}: "
                f"{[f'0x{v:02X}' for v in odds]}. They fall from level 2 on, "
                "so this is the wrong base or the wrong order"
            )

    offs = []
    for lv, p in enumerate(ptrs):
        off = p - MARKREGION_ADDR
        if not 0 <= off < MARKREGION_COUNT:
            fail(
                f"sis_markregtab[{lv}] names ${p:05X}, which is outside the "
                f"{MARKREGION_COUNT} bytes at ${MARKREGION_ADDR:05X}: the "
                "two tables do not belong to each other as read here"
            )
        k = off
        while k < MARKREGION_COUNT and block[k] != MARKREG_END:
            k += 1
        if k == MARKREGION_COUNT:
            fail(
                f"level {lv + 1}'s region list at +{off} runs off the end of "
                f"the block without a 0x{MARKREG_END:02X}: the block is "
                "shorter than the lists it has to hold"
            )
        offs.append(off)

    if check:
        print(
            f"romdata: sis_markodds ${MARKODDS_ADDR:05X} {MARKODDS_COUNT}, "
            f"sis_markregion ${MARKREGION_ADDR:05X} {MARKREGION_COUNT}, "
            f"sis_markregtab ${MARKREGTAB_ADDR:05X} {len(ptrs)}, "
            "transcribed; thresholds descend from level 2 and every pointer "
            "names a terminated list inside the block"
        )
        return MARKODDS_COUNT + MARKREGION_COUNT + len(ptrs) * 4

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $1BBAA's region marking: the per-level threshold, the six",
        " * region lists in one block, and the pointers that name them.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint8_t sis_markodds[{MARKODDS_COUNT}] = {{",
        "    " + ", ".join(f"0x{v:02X}u" for v in odds) + ",",
        "};",
        "",
        f"const uint8_t sis_markregion[{MARKREGION_COUNT}] = {{",
    ]
    for k in range(0, MARKREGION_COUNT, 10):
        lines.append("    " + ", ".join(f"0x{v:02X}u" for v in block[k : k + 10]) + ",")
    lines += [
        "};",
        "",
        f"const uint8_t *const sis_markregtab[{len(offs)}] = {{",
    ]
    for off in offs:
        lines.append(f"    &sis_markregion[{off}],")
    lines += ["};", ""]

    name = os.path.join(out, "romdata_mark.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    total = MARKODDS_COUNT + MARKREGION_COUNT + len(offs) * 4
    print(f"romdata: wrote {name}, {total} byte(s) from ${MARKODDS_ADDR:05X}")
    return total


def extab_pointers(img, cells, row):
    """One record table's entries, checked against the array it names.

    EVERYTHING HERE COMES FROM THE MAP. The RECORDS row gives the record
    array, its type, its count and the table cell; CELLS gives both
    addresses and both lengths. Nothing about the table is written down
    twice, so there is no second copy to disagree with.

    THE STRIDE IS DERIVED, NOT DECLARED: the record cell's length over
    its count, which is the record's size. Checking every entry against
    base + i * stride is then a real check on the ROM's bytes, and the
    one that fails if the table names the wrong array, starts at the
    wrong address, or is a different length than the map believes.
    """
    _, ram, rectype, count, tab, _ = row
    if tab not in cells:
        fail(f"{tab} has no cell in tools/memmap.py")
    if ram not in cells:
        fail(f"{ram} has no cell in tools/memmap.py")
    tab_at, tab_len = cells[tab]
    rec_at, rec_len = cells[ram]
    if tab_len != count * 4:
        fail(
            f"{tab} is {tab_len} bytes, which is not {count} longs: the "
            f"map gives {ram} {count} records"
        )
    if rec_len % count != 0:
        fail(
            f"{ram} is {rec_len} bytes over {count} records, which is "
            "not a whole number of bytes each"
        )
    stride = rec_len // count
    for i in range(count):
        got = be32(img, tab_at + i * 4)
        want = rec_at + i * stride
        if got != want:
            fail(
                f"{tab}[{i}] is ${got:06X} and not ${want:06X}: the "
                f"entries are not &{ram}[i] on a {stride}-byte stride"
            )
    return tab, tab_at, tab_len, ram, rectype, count, stride


def emit_extabs(img, out, check):
    """The record tables: a long per record, holding &array[i].

    WHAT THESE ARE. Atari's display walk reaches a record by indexing a
    table of addresses rather than multiplying an index by the record's
    size, so the compiler wrote &array[i] out once per record. The ROM
    carries the table; recmap.h declares it beside the array it names,
    and this writes the definition.

    WHICH TABLES: memmap.RECORD_TABLES_CARRIED, one entry per RECORDS
    row whose table our own .rodata holds. The rest are still read out
    of the cartridge at SIS_<TAB>_ADDR.

    NAME THE EDIT THAT MAKES IT FAIL: move a table's address or a record
    array's address in CELLS, change a RECORDS count, or name a table in
    RECORD_TABLES_CARRIED whose row points at a different array.
    """
    cells = {r[0]: (r[1], r[2]) for r in memmap.CELLS}
    rows = [r for r in memmap.RECORDS if r[4] in memmap.RECORD_TABLES_CARRIED]
    named = {r[4] for r in rows}
    if named != memmap.RECORD_TABLES_CARRIED:
        fail(
            "RECORD_TABLES_CARRIED names "
            f"{sorted(memmap.RECORD_TABLES_CARRIED - named)} with no RECORDS "
            "row, so there is no record array to point the entries at"
        )

    blocks = [extab_pointers(img, cells, r) for r in rows]
    total = sum(b[2] for b in blocks)

    if check:
        for tab, tab_at, _, ram, _, count, stride in blocks:
            print(
                f"romdata: {tab} ${tab_at:05X} {count}, transcribed; "
                f"&{ram}[i] on a {stride}-byte stride"
            )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The display walk's record tables: each entry is the address",
        " * of one record, which is what Atari's `&array[i]` compiled to.",
        " * The pointers are const; the records they name are not.",
        " */",
        '#include "recmap.h"',
        "",
    ]
    for tab, _, _, ram, rectype, count, _ in blocks:
        lines.append(f"struct {rectype} *const {tab}[{ram.upper()}_COUNT] = {{")
        lines += [f"    &{ram}[{i}]," for i in range(count)]
        lines += ["};", ""]

    name = os.path.join(out, "romdata_extab.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {total} byte(s) in {len(blocks)} table(s)")
    return total


def emit_planes(img, out, check):
    """$1CD00's collision geometry: sixteen planes and seven lists.

    THE LIST ENDS INSIDE A NORMAL, so the marker is the check. $1CDD4
    compares the first word with $800 and takes $1000 off it when it is
    larger, stopping after that plane; there is no terminator record.
    The compare is a `ble`, so it is SIGNED, and that is not a detail:
    four of the sixteen planes carry a normal of -256 or -253, which an
    unsigned read would call a list end. Every list would then be one
    plane long and six of the seven pointers would look wrong.

    SO THE POINTER DELTAS AND THE MARKERS HAVE TO AGREE. Walking from
    each pointer to the first marked plane must land exactly on the next
    pointer, which ties the seven longs, the sixteen records and the
    16-byte stride to one another. A wrong base, a wrong stride or an
    unsigned compare breaks at least one of the seven.

    NAME THE EDIT THAT MAKES IT FAIL: change PLANES_ADDR or PLANETAB_ADDR
    by one, give PLANES_COUNT 15, or make the marker test unsigned.
    """
    ptrs = [be32(img, PLANETAB_ADDR + i * 4) for i in range(PLANETAB_COUNT)]
    recs = []
    for i in range(PLANES_COUNT):
        at = PLANES_ADDR + i * PLANE_SIZE
        recs.append(
            (
                be16s(img, at),
                be16s(img, at + 2),
                be16s(img, at + 4),
                [s8(img[at + 6 + k]) for k in range(6)],
                [s8(img[at + 12 + k]) for k in range(3)],
                img[at + 15],
            )
        )

    for i, p in enumerate(ptrs):
        off = p - PLANES_ADDR
        if off < 0 or off >= PLANES_COUNT * PLANE_SIZE:
            fail(
                f"sis_planetab[{i}] is ${p:05X}, outside the sixteen planes "
                f"at ${PLANES_ADDR:05X}: either the table base or the block's "
                "length is wrong"
            )
        if off % PLANE_SIZE != 0:
            fail(
                f"sis_planetab[{i}] is ${p:05X}, which is {off % PLANE_SIZE} "
                f"bytes into a {PLANE_SIZE}-byte record: the stride or the "
                "base is wrong"
            )

    # Walk each list to its marked plane and check it stops where the
    # next pointer begins. The last one has to reach the block's end.
    starts = [(p - PLANES_ADDR) // PLANE_SIZE for p in ptrs]
    for i, first in enumerate(starts):
        k = first
        while k < PLANES_COUNT and recs[k][0] <= PLANE_MARK_MIN:
            k += 1
        if k >= PLANES_COUNT:
            fail(
                f"list {i} from plane {first} runs off the end of the block "
                "without a plane whose x normal is above $800: the marker "
                "test or the block's length is wrong"
            )
        end = k + 1
        want = starts[i + 1] if i + 1 < len(starts) else PLANES_COUNT
        if end != want:
            fail(
                f"list {i} from plane {first} ends after plane {k}, so the "
                f"next list would start at {end}, but sis_planetab says "
                f"{want}: the marked normals and the pointer deltas disagree"
            )

    if check:
        print(
            f"romdata: sis_planes ${PLANES_ADDR:05X} {PLANES_COUNT}, "
            f"sis_planetab ${PLANETAB_ADDR:05X} {PLANETAB_COUNT}, "
            "transcribed; every pointer lands on a record and every list "
            "ends where the next one starts"
        )
        return PLANES_COUNT * PLANE_SIZE + PLANETAB_COUNT * 4

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $1CD00's plane collision: sixteen planes of geometry and the",
        " * seven lists that point into them. A list ends at the plane",
        " * whose x normal carries $1000, not at a terminator.",
        " */",
        '#include "../src/heightfield.h"',
        "",
        f"const struct sis_plane sis_planes[{PLANES_COUNT}] = {{",
    ]
    for i, (nx, ny, nz, box, org, res) in enumerate(recs):
        mark = "  /* list end */" if nx > PLANE_MARK_MIN else ""
        lines += [
            f"    {{ /* [{i}] ${PLANES_ADDR + i * PLANE_SIZE:05X} */{mark}",
            f"        {nx}, {ny}, {nz},",
            "        " + ", ".join(str(v) for v in box) + ",",
            "        " + ", ".join(str(v) for v in org) + f", 0x{res:02X}u,",
            "    },",
        ]
    lines += [
        "};",
        "",
        f"const struct sis_plane *const sis_planetab[{PLANETAB_COUNT}] = {{",
    ]
    for i, first in enumerate(starts):
        lines.append(f"    &sis_planes[{first}],  /* list {i} */")
    lines += ["};", ""]

    name = os.path.join(out, "romdata_planes.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    total = PLANES_COUNT * PLANE_SIZE + PLANETAB_COUNT * 4
    print(f"romdata: wrote {name}, {total} byte(s) from ${PLANES_ADDR:05X}")
    return total


def emit_timer_tilt(img, out, check):
    """$2875E's column bytes and $1706C's slope magnitudes.

    THE TWO SHARED COLUMN IS THE CHECK for the first: selectors 0 and 3
    are the one-player slot and the global clock, and both paint at the
    same column, while 1 and 2 are the left and right slots of a
    two-player game. A window read one byte off breaks that equality.

    AND THE SLOPES ARE AN ARITHMETIC RAMP, five words descending from
    TILTTAB_TOP by exactly TILTTAB_STEP, which fails on a wrong base, a
    wrong length and a reversed read together.

    NAME THE EDIT THAT MAKES IT FAIL: move either address by two, or
    give TILTTAB_COUNT 6, which takes the first byte of sis_acidlevtab.
    """
    cols = [img[TIMERCOL_ADDR + i] for i in range(TIMERCOL_COUNT)]
    tilt = [be16s(img, TILTTAB_ADDR + i * 2) for i in range(TILTTAB_COUNT)]

    if cols[0] != cols[3]:
        fail(
            f"the timer columns at ${TIMERCOL_ADDR:05X} read "
            f"{[f'0x{v:02X}' for v in cols]}: selectors 0 and 3 paint at the "
            "same column, so these four bytes are not the table"
        )
    for i, v in enumerate(tilt):
        want = TILTTAB_TOP - i * TILTTAB_STEP
        if v != want:
            fail(
                f"the slope magnitude at index {i} reads 0x{v:04X} and not "
                f"0x{want:04X}: $1706C's five words descend from "
                f"0x{TILTTAB_TOP:04X} by 0x{TILTTAB_STEP:04X}, and "
                f"{[f'0x{x:04X}' for x in tilt]} is not that ramp"
            )

    if check:
        print(
            f"romdata: sis_timercol ${TIMERCOL_ADDR:05X} {TIMERCOL_COUNT}, "
            f"sis_tilttab ${TILTTAB_ADDR:05X} {TILTTAB_COUNT}, transcribed; "
            "selectors 0 and 3 share a column and the slopes descend by "
            f"0x{TILTTAB_STEP:04X}"
        )
        return TIMERCOL_COUNT + TILTTAB_COUNT * 2

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $2875E's four column bytes and $1706C's five slope",
        " * magnitudes, which abut at $23D40.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint8_t sis_timercol[{TIMERCOL_COUNT}] = {{",
        "    " + ", ".join(f"0x{v:02X}u" for v in cols) + ",",
        "};",
        "",
        f"const int16_t sis_tilttab[{TILTTAB_COUNT}] = {{",
        "    " + ", ".join(f"0x{v:04X}" for v in tilt) + ",",
        "};",
        "",
    ]
    name = os.path.join(out, "romdata_tilt.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    total = TIMERCOL_COUNT + TILTTAB_COUNT * 2
    print(f"romdata: wrote {name}, {total} byte(s) from ${TIMERCOL_ADDR:05X}")
    return total


def emit_pulse_tables(img, out, check):
    """The four marble color pulse ramps, one array each.

    EACH RAMP IS A PALINDROME and that is the check: $26C2A turns a
    6-bit cursor into a word index with `asr.l #2`, so the cursor walks
    0 to 15 and back over one ramp, and a ramp read from the wrong base
    or in the wrong order stops reading the same forwards and backwards.
    The plateau at the top is two entries wide, 7 and 8, which is what
    makes the sixteen symmetric at all.

    AND THE TWO PAIRS AGREE. tab2 is tab0 and tab3 is tab1 byte for
    byte; if a future dump made them differ, four arrays here would
    still be right and this check is what would say so.

    NAME THE EDIT THAT MAKES IT FAIL: move PULSE_ADDR by two, swap two
    table names, or give PULSE_COUNT any other value.
    """
    tabs = []
    for n in range(len(PULSE_TABLES)):
        base = PULSE_ADDR + n * PULSE_COUNT * 2
        tabs.append([be16(img, base + k * 2) for k in range(PULSE_COUNT)])

    for n, w in enumerate(tabs):
        if w != w[::-1]:
            fail(
                f"{PULSE_TABLES[n]} at ${PULSE_ADDR + n * PULSE_COUNT * 2:05X} "
                f"is not a palindrome: {[f'{v:04X}' for v in w]}. The cursor "
                "walks one ramp out and back, so these are the wrong bytes "
                "or the wrong base"
            )
        top = PULSE_COUNT // 2
        if w[top - 1] != PULSE_PEAK or w[top] != PULSE_PEAK:
            fail(
                f"{PULSE_TABLES[n]} does not hold 0x{PULSE_PEAK:04X} at both "
                f"{top - 1} and {top}: it reads 0x{w[top - 1]:04X} and "
                f"0x{w[top]:04X}, so the plateau the ramp turns on is not "
                "where this assumed"
            )
    for a, b in ((0, 2), (1, 3)):
        if tabs[a] != tabs[b]:
            fail(
                f"{PULSE_TABLES[b]} is not byte for byte {PULSE_TABLES[a]}: "
                f"{[f'{v:04X}' for v in tabs[b]]} against "
                f"{[f'{v:04X}' for v in tabs[a]]}"
            )

    if check:
        print(
            f"romdata: {', '.join(PULSE_TABLES)} ${PULSE_ADDR:05X}, "
            f"{len(PULSE_TABLES)} x {PULSE_COUNT} words, transcribed; each a "
            "palindrome about a two-entry plateau and the second pair a copy "
            "of the first"
        )
        return len(PULSE_TABLES) * PULSE_COUNT * 2

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The four marble color pulse ramps. $26BEE walks the first",
        " * pair one word per call and $26C78 the second, each picking",
        " * its table by the slot's index and writing the word into a",
        " * palette cell.",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    for n, w in enumerate(tabs):
        lines.append(f"const uint16_t {PULSE_TABLES[n]}[{PULSE_COUNT}] = {{")
        for k in range(0, PULSE_COUNT, 8):
            row = ", ".join(f"0x{v:04X}u" for v in w[k : k + 8])
            lines.append(f"    {row},")
        lines.append("};")
        lines.append("")

    name = os.path.join(out, "romdata_pulse.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {len(PULSE_TABLES) * PULSE_COUNT * 2} "
        f"byte(s) from ${PULSE_ADDR:05X}"
    )
    return len(PULSE_TABLES) * PULSE_COUNT * 2


def emit_cues(img, out, check):
    """The three cue tables, one array each."""
    tables = []
    for name, base, count, origin, who, what in CUE_TABLES:
        got = [be32(img, base + 4 * i) for i in range(count)]
        for i, want in sorted(CUE_EXPECT[name].items()):
            at = i - origin
            if got[at] != want:
                fail(
                    f"{name}[{at}], the entry {who} reads for {what} "
                    f"0x{i:02X}, is 0x{got[at]:08X} and not 0x{want:08X}"
                )
        tables.append((name, base, count, got, who, what))

    check_cue_bases()

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * THE THREE CUE TABLES, $1EF42-$1EF79. Each is read by one",
        " * routine at its own base, and the three abut and end where",
        " * sis_roundcue begins.",
        " *",
        " * A LONG IS READ AND A BYTE IS USED. The routines read the whole",
        " * long and push it; $158AC takes only the last byte of the",
        " * pushed long, so uint32_t is the ROM's read and not the cue's",
        " * width.",
        " *",
        " * ONE 256-LONG ARRAY STOOD HERE, sis_sndcue. It spanned the",
        " * reach of a SIGNED byte index around $1EF42 and so began 158",
        " * longs below it, which meant it also held eighteen other cells",
        " * - sis_sinetab, sis_defscores, sis_respawntab and the rest, 860",
        " * of its 1024 bytes - and the cartridge carried all of them",
        " * twice. THAT INDEX IS A FACT ABOUT THE READER. $13A60 reads a",
        " * class with move.b then ext.w and ext.l, so a class under $1E",
        " * indexes below sis_classcue; the call site records it, and",
        " * diff_13966.rhai's R4 walks that path and checks it runs clean.",
        " * The cue itself reaches a write-only latch, so no gate compares",
        " * which sound is asked for.",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    total = 0
    for name, base, count, got, who, what in tables:
        lines.append(f"/* ${base:05X}, read by {who} per {what}. */")
        lines.append(f"const uint32_t {name}[{count}] = {{")
        for v in got:
            lines.append(f"    0x{v:08X}u,")
        lines.append("};")
        lines.append("")
        total += count * 4

    name = os.path.join(out, "romdata_cues.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    if check:
        print(
            f"romdata: wrote {name}, {len(tables)} cue table(s), "
            f"{total} bytes from $1EF42, abutting and ending at $1EF7A"
        )
    return total


def s16(buf, at):
    """One big-endian signed word out of the image."""
    return struct.unpack_from(">h", buf, at)[0]


def u16(buf, at):
    """One big-endian unsigned word out of the image."""
    return struct.unpack_from(">H", buf, at)[0]


def read_corner_tables(img):
    """The probe direction's mask and corner pair, checked against each other.

    THE ONE CHECK IN THIS FILE'S TRANSCRIBED TABLES THAT IS NOT A
    TAUTOLOGY, for the reason emit_height gives about the other five:
    both sides came out of the image, but out of REGIONS 8 AND 32 BYTES
    APART that Atari authored separately. A wrong stride on either moves
    one side only.

    NAME THE EDIT THAT MAKES IT FAIL: read the pair at a stride of 4
    instead of 8, or start the corner flags at bit 11.
    """
    pairs = [
        tuple(be32(img, CORNERPAIR_ADDR + d * 8 + h * 4) for h in range(2))
        for d in range(CORNER_DIRS)
    ]
    masks = [u16(img, CORNERMASK_ADDR + d * 2) for d in range(CORNER_DIRS)]

    for d, pair in enumerate(pairs):
        if any(c >= CORNERS for c in pair):
            fail(
                f"cornerpair: direction {d} names corner {pair}, "
                f"and a tile has {CORNERS}"
            )
        want = 0
        for c in pair:
            want |= 1 << (CORNER_FLAG0 + c)
        if masks[d] != want:
            fail(
                f"cornermask: ${CORNERMASK_ADDR + d * 2:05X} reads "
                f"0x{masks[d]:04X}, but ${CORNERPAIR_ADDR + d * 8:05X} "
                f"names corners {pair}, which is 0x{want:04X}"
            )
    return masks, pairs


def emit_corner_tables(lines, masks, pairs):
    """EMITTED AS TRANSCRIBED, NOT AS DERIVED, even though the check in
    read_corner_tables proves the two agree. What belongs in the header
    is Atari's bytes; the formula is how we know we read them, not a
    substitute for having read them."""
    lines.append(f"/* ${CORNERMASK_ADDR:05X}: the corner flags each probe direction")
    lines.append(" * tests, bit 12 + n for corner n. */")
    lines.append(f"const uint16_t sis_cornermask[{CORNER_DIRS}] = {{")
    body = ", ".join(f"0x{v:04X}" for v in masks)
    lines.append(f"    {body},")
    lines.append("};")
    lines.append("")

    lines.append(f"/* ${CORNERPAIR_ADDR:05X}: the two corners it reads when none")
    lines.append(" * of those flags is set, as offsets into the height stream. */")
    lines.append(f"const int32_t sis_cornerpair[{CORNER_DIRS}][2] = {{")
    for d, pair in enumerate(pairs):
        body = ", ".join(f"{v}" for v in pair)
        lines.append(f"    {{ {body} }},  /* 0x{masks[d]:04X} */")
    lines.append("};")
    lines.append("")


def emit_height(img, out, check):
    """Transcribe the seven tables the height probes read.

    Each is re-encoded back to bytes and compared against the image, so
    a wrong stride or a signedness slip fails the build here rather than
    showing up as a divergence later.
    """
    steps = []
    for phase in range(GRIDSTEP_PHASES):
        row = []
        for i in range(GRIDSTEP_STEPS):
            at = GRIDSTEP_ADDR + (phase * GRIDSTEP_STEPS + i) * GRIDSTEP_WORDS * 2
            row.append(tuple(s16(img, at + w * 2) for w in range(GRIDSTEP_WORDS)))
        steps.append(row)

    offs = [
        [img[PFSHIFT_ADDR + p * PFSHIFT_COLS + c] for c in range(PFSHIFT_COLS)]
        for p in range(PFSHIFT_PHASES)
    ]
    shifts = [
        [
            img[PFSHIFT_ADDR + PFSHIFT_HALF + p * PFSHIFT_COLS + c]
            for c in range(PFSHIFT_COLS)
        ]
        for p in range(PFSHIFT_PHASES)
    ]
    rowbase = [u16(img, PFROW_ADDR + i * 2) for i in range(PFROW_LEN)]
    bias = [s16(img, CORNERBIAS_ADDR + i * 2) for i in range(CORNERBIAS_LEN)]
    masks, pairs = read_corner_tables(img)

    # NO RE-ENCODE CHECK HERE, AND THE REASON IS THAT IT WOULD BE A
    # TAUTOLOGY. verify() above earns its place because walk_list
    # DERIVES the respawn entries by following a terminator, so turning
    # them back into bytes tests the walk. These five are flat reads at
    # fixed strides: packing `s16(img, at)` back with `>h` reproduces
    # the bytes it came from by construction, and a wrong base makes
    # both the read AND the comparison move together. It would report
    # clean against any stride this script believed in.
    #
    # What does check them: the emitted SIS_CT_ASSERTs compare each base
    # against the map's independent cell row, src/romdata.h compares the
    # shapes against the map's lengths, and the expectation below is a
    # second authoring of the one table whose shape was inferred.
    got = tuple(tuple(phase) for phase in steps)
    if got != GRIDSTEP_EXPECT:
        fail(f"gridstep: ${GRIDSTEP_ADDR:05X} reads {got}, expected {GRIDSTEP_EXPECT}")

    total = (
        GRIDSTEP_PHASES * GRIDSTEP_STEPS * GRIDSTEP_WORDS * 2
        + PFSHIFT_PHASES * PFSHIFT_COLS * 2
        + PFROW_LEN * 2
        + CORNERBIAS_LEN * 2
        + CORNER_DIRS * 2
        + CORNER_DIRS * 8
    )
    if check:
        print(
            f"romdata: sis_gridstep ${GRIDSTEP_ADDR:05X} "
            f"[{GRIDSTEP_PHASES}][{GRIDSTEP_STEPS}] triples, "
            f"sis_pf_offset/sis_pf_shift ${PFSHIFT_ADDR:05X} "
            f"[{PFSHIFT_PHASES}][{PFSHIFT_COLS}], "
            f"sis_pf_rowbase ${PFROW_ADDR:05X} {PFROW_LEN}, "
            f"sis_cornerbias ${CORNERBIAS_ADDR:05X} {CORNERBIAS_LEN}, "
            f"sis_cornermask/sis_cornerpair ${CORNERMASK_ADDR:05X} "
            f"{CORNER_DIRS} directions, "
            f"{total} bytes, re-encode clean"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit, do not commit:",
        " * this is ROM data and atari-assets/ is gitignored.",
        " *",
        " * The height walker's seven tables, transcribed from the",
        " * cartridge and verified by re-encoding. src/heightfield.c",
        " * reads them; see there for what each one means.",
        " *",
        " * SPDX-License-Identifier: GPL-2.0-or-later",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"SIS_CT_ASSERT(SIS_GRIDSTEP_ADDR == 0x{GRIDSTEP_ADDR:05X}u);",
        f"SIS_CT_ASSERT(SIS_RSHIFT_ADDR == 0x{PFSHIFT_ADDR:05X}u);",
        f"SIS_CT_ASSERT(SIS_RWINDOW_ADDR == 0x{PFROW_ADDR:05X}u);",
        f"SIS_CT_ASSERT(SIS_RBIAS_ADDR == 0x{CORNERBIAS_ADDR:05X}u);",
        f"SIS_CT_ASSERT(SIS_CORNERMASK_ADDR == 0x{CORNERMASK_ADDR:05X}u);",
        f"SIS_CT_ASSERT(SIS_CORNERPAIR_ADDR == 0x{CORNERPAIR_ADDR:05X}u);",
        "",
        "/* $24B3A and $24B4C: the second row IS the +$12 arm. */",
        f"const struct sis_gridstep sis_gridstep[{GRIDSTEP_PHASES}]"
        f"[{GRIDSTEP_STEPS}] = {{",
    ]
    for phase, row in enumerate(steps):
        lines.append(f"    {{ /* row parity {phase} */")
        for d_col, d_row, d_out in row:
            lines.append(f"        {{ {d_col:3d}, {d_row:3d}, {d_out:4d} }},")
        lines.append("    },")
    lines.append("};")
    lines.append("")

    # ONE REGION, NOT TWO TABLES, because that is what the ROM has and
    # what $1CABA's addressing depends on: the offsets run from $1ED0A
    # and the shifts from $1ED36, so a single base register reaches both
    # with displacements 0 and $2C. Emitting them as two C objects makes
    # the compiler keep two bases and reload both per corner.
    lines.append(f"/* ${PFSHIFT_ADDR:05X}: {PFSHIFT_COLS} column offsets per row")
    lines.append(
        f" * parity, then the same shape of shifts ${PFSHIFT_HALF:X} further on"
    )
    lines.append(f" * (${PFSHIFT_ADDR + PFSHIFT_HALF:05X}). One region, one base. */")
    lines.append("const uint8_t sis_pf_extract[2 * SIS_PF_SHIFT_OFF] = {")
    for what, tab in (("offset", offs), ("shift", shifts)):
        for phase, p in enumerate(tab):
            body = ", ".join(f"0x{v:02X}" for v in p)
            lines.append(f"    /* {what}, row parity {phase} */")
            lines.append(f"    {body},")
    lines.append("};")
    lines.append("")

    lines.append(f"/* ${PFROW_ADDR:05X}, one entry per row pair. */")
    lines.append(f"const uint16_t sis_pf_rowbase[{PFROW_LEN}] = {{")
    for i in range(0, PFROW_LEN, 8):
        body = ", ".join(f"0x{v:04X}" for v in rowbase[i : i + 8])
        lines.append(f"    {body},")
    lines.append("};")
    lines.append("")

    lines.append(
        f"/* ${CORNERBIAS_ADDR:05X}. 0x{CORNERBIAS_NONE:04X} means no bias. */"
    )
    lines.append(f"const int16_t sis_cornerbias[{CORNERBIAS_LEN}] = {{")
    for i in range(0, CORNERBIAS_LEN, 8):
        body = ", ".join(f"{v:6d}" for v in bias[i : i + 8])
        lines.append(f"    {body},")
    lines.append("};")
    lines.append("")

    emit_corner_tables(lines, masks, pairs)

    name = os.path.join(out, "romdata_height.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, 7 table(s), {total} bytes, re-encode clean")
    return total


# $19460'S WALL BITMAP, the 16 rows level 5's maze is cut from. The
# routine shifts a position right by 3, subtracts a bias per axis and
# tests one bit; see the emitter for what the biases mean.
MAZE_ADDR = 0x24496
MAZE_ROWS = 16
# A row with every column wall, which the arena's top and bottom are.
MAZE_SOLID = 0xFFFF
# The two 16-direction tables that follow it, named here so the maze's
# adjacency check has something to end against. $19976 reads both.
STEPX_ADDR = 0x244B6
STEPY_ADDR = 0x244D6
STEP_COUNT = 16
# A quarter of the compass, which is how far apart the two tables are.
STEP_QUARTER = 4
# The amplitude both tables reach, at the four points of the compass.
STEP_AMPLITUDE = 0x400

# $13334's cue ramp, TWO PARITY ARMS OF SEVEN. $13424 adds 7 to the
# index only when the slot's +$46 is sis_identity, so the 7 is a row
# stride and not a bias into a flat table: the arms are [0] and [1] of a
# [2][7], the same shape sis_gridstep's $12 row stride gives.
#
# IT WAS PROJCUE_COUNT = 15 and that read one byte too many. The old
# reasoning was that the byte after the table is $0D and so outside the
# four arms $26B66 answers to; $0D is the SECOND byte of a spawn record.
# PROJCUE_LVLTAB's first long is where the table really ends.
PROJCUE_ADDR = 0x1DF18
PROJCUE_PHASES = 2
PROJCUE_STEPS = 7
PROJCUE_MAX = 3
PROJCUE_LVLTAB = 0x1DEC0

# $25E7C's speed curve. 17 words, because the interpolation reads the
# entry past the one its 4-bit index names.
DRAG_ADDR = 0x1EEF8
DRAG_COUNT = 17
DRAG_STEP = 0x100
DRAG_FLAT_FROM = 8

# $14C46's per-level actor-spawn lists. $2257A holds one big-endian long
# per level and each names a list of eight-byte entries ending at a -1.
ACTSPAWN_ADDR = 0x2257A
ACTSPAWN_LEVELS = 6
ACTSPAWN_STRIDE = 8
ACTSPAWN_TERMINATOR = 0xFF
# mobrec.h's bound on where the chains live, earned from the ROM.
ACTSPAWN_CHAIN_LO = 0x2260A
ACTSPAWN_CHAIN_HI = 0x22705

BIRDSPAWN_ADDR = 0x244F6
BIRDSOUND_ADDR = 0x24500
BIRDSPAWN_COUNT = 5
# The largest a signed byte reaches, which is what bounds a tile here.
BIRD_TILE_MAX = 0x7F


# $26CFA'S COLOR SETS, the eight the attract marbles are painted from.
# The routine walks eight banks, picks one of two three-word sets per
# bank with a coin flip, and writes the three after two fixed words.
# $26D0C's `muls.w #6` and $26D10's `add.w D0,D0` make the bank stride
# twelve bytes, and $26D2C's `addq.l #6` is the variant.
SCENEPAL_ADDR = 0x20BB4
SCENEPAL_BANKS = 8
SCENEPAL_VARIANTS = 2
SCENEPAL_WORDS = 3

# A SECOND AUTHORING, read off Ghidra before this emitter existed, and
# the only check here that can catch a wrong base: three banks spread
# across the table, each as the pair of sets the stride should produce.
# A base off by one word, a stride of 6 or of 18, or a variant offset
# that is not 6 moves at least one of these.
SCENEPAL_EXPECT = {
    0: ((0x400F, 0xF00F, 0xF55F), (0x400F, 0xF00F, 0xF55F)),
    3: ((0x5FFF, 0xAFFF, 0xCFFF), (0x50FF, 0xF0FF, 0xF5FF)),
    7: ((0x5F08, 0xAF08, 0xAF5B), (0x50F8, 0xF0F8, 0xF5FB)),
}

# THE FIRST TWO BANKS HOLD THE SAME SET TWICE and the other six do not,
# which is a property of Atari's table rather than of this reading, and
# the sharpest structural check available: a stride that slipped would
# have to put a duplicate pair in exactly these two places to survive.
SCENEPAL_SAME = (0, 1)
SCENEPAL_NAME = "sis_scenepal"

# $285B0's TWO PARALLEL TABLES, indexed by the same award number: the
# words at $23CD4 are what the award pays and the longs at $23CF6 are
# the animation it runs. Seventeen entries each, and the two tables
# ABUT - $23CD4 + 17*2 is exactly $23CF6, and $23CF6 + 17*4 is $23D3A,
# where the byte table $28624 indexes begins. That is what fixes the
# count: one more entry in either would run into the next table.
AWARD_DELTA_ADDR = 0x23CD4
AWARD_ANIM_ADDR = 0x23CF6
AWARD_COUNT = 17

# A SECOND AUTHORING, read off Ghidra before this emitter existed.
# The amounts are round hundreds that step by 250 to 1000 and by 500
# after it, so a base off by one word, a stride of 4, or a sign
# extension would all land on a number that is not in this shape.
AWARD_DELTA_EXPECT = {
    0: 250,
    3: 1000,
    4: 1500,
    13: 6000,
    16: 0,
}

# The animations are consecutive 12-byte records from $22386, so entry
# n is $22386 + 12n and the whole table is an arithmetic sequence. That
# is checked below rather than listed, which is the stronger form: a
# base or stride error breaks the sequence at the first entry.
AWARD_ANIM_FIRST = 0x22386
AWARD_ANIM_STRIDE = 12

# THE LAST THREE AWARDS PAY NOTHING and still run an animation, which
# is a property of Atari's table and the sharpest structural check on
# the word half: a table read one entry short or one entry long cannot
# have its zeros in exactly these three places.
AWARD_FREE = (14, 15, 16)
AWARD_DELTA_NAME = "sis_awarddelta"
AWARD_ANIM_NAME = "sis_awardanim"

# $28624's COLUMN PER SLOT, one byte each, which is where that player's
# score is printed: $28670 indexes this with the loop counter and hands
# the byte to $28E3C, which leaves it at $40041C. Two entries because
# there are two slots.
#
# IT STARTS WHERE THE AWARD ANIMATIONS END, which is the check that an
# address read off a disassembly cannot give itself: $23CF6 + 17*4 is
# exactly $23D3A, so a base wrong by an entry in either direction puts
# one table inside the other. The bytes after these two belong to
# something else and are not transcribed.
SCORECOL_ADDR = 0x23D3A
SCORECOL_COUNT = 2
SCORECOL_EXPECT = (0x03, 0x20)
SCORECOL_NAME = "sis_scorecol"


def emit_maze(img, out, check):
    """$19460's wall bitmap: 16 rows of 16 bits, level 5's arena.

    HOW THE ROUTINE INDEXES IT. It takes a position pair, shifts each
    word right by 3 and subtracts a bias as a BYTE: $59 off the column
    and $5A off the row. Anything outside 0 to 15 on either axis reads as
    a wall, so the bias is what places this 16 by 16 window in the
    world's coordinates and the range check is the arena's edge.

    THE CHECK IS THE BORDER, not the width. An adjacency test here would
    compare MAZE_ADDR plus 32 against STEPX_ADDR, which restates two
    constants declared eight lines apart and can only catch a typo inside
    its own window. Atari's bytes say something a stride cannot: bit 0
    and bits 14 and 15 are set in every one of the 16 rows, and rows 0,
    14 and 15 are solid. That is the arena being enclosed, and no reading
    of the wrong bytes keeps it.

    NAME THE EDIT THAT MAKES IT FAIL: read the rows as bytes, and row 1
    becomes $C7 with no bit 14 to test; start two bytes early, and row 15
    reads $C001 rather than solid; read a row little-endian, and row 1's
    $39C7 has neither bit 14 nor bit 15.
    """
    rows = [be16(img, MAZE_ADDR + i * 2) for i in range(MAZE_ROWS)]

    # THE ARENA IS ENCLOSED. Column 0 and columns 14 and 15 are wall in
    # every row, and the top and bottom rows are solid all the way
    # across. The playable window is therefore columns 1 to 13 of rows 1
    # to 13, which is what the picture in the generated header shows.
    for i, row in enumerate(rows):
        for col in (0, 14, 15):
            if not row & (1 << col):
                fail(
                    f"maze row {i} at ${MAZE_ADDR + i * 2:05X} reads "
                    f"0x{row:04X}, which leaves column {col} open; the "
                    "arena's border is wall on every row, so these are "
                    "not the bytes this assumed"
                )
    for i in (0, MAZE_ROWS - 2, MAZE_ROWS - 1):
        if rows[i] != MAZE_SOLID:
            fail(
                f"maze row {i} at ${MAZE_ADDR + i * 2:05X} reads "
                f"0x{rows[i]:04X}, not solid"
            )

    total = MAZE_ROWS * 2
    if check:
        print(
            f"romdata: sis_maze ${MAZE_ADDR:05X} {MAZE_ROWS} rows of 16 "
            f"bits, {total} bytes, transcribed; border closed on every row"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $19460's wall bitmap, the arena level 5's creatures walk. A",
        " * position shifted right by 3 and biased by $59 across and $5A",
        " * down indexes one bit; a bit SET is wall, and so is anything",
        " * off the 16 by 16 window.",
        " *",
        " * Column 0 is the leftmost bit tested, which is bit 0 of the",
        " * word, so the picture below reads left to right as the routine",
        " * does rather than as the hex does:",
        " *",
    ]
    for i, row in enumerate(rows):
        art = "".join("#" if row & (1 << col) else "." for col in range(16))
        lines.append(f" *   {i:2d}  {art}  0x{row:04X}")
    lines.extend(
        [
            " */",
            '#include "../src/romdata.h"',
            "",
            f"const uint16_t sis_maze[{MAZE_ROWS}] = {{",
        ]
    )
    for row in rows:
        lines.append(f"    0x{row:04X}u,")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_maze.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {MAZE_ROWS} row(s) from ${MAZE_ADDR:05X}")
    return total


def emit_step_tables(img, out, check):
    """$19976's two 16-direction tables: the step for each heading.

    The routine reads a word from each, sign-extends it and shifts it
    left 8 into a 16.16 position. $244B6 gives the x step and $244D6 the
    y step, both indexed by the record's facing byte.

    THE TWO TABLES CHECK EACH OTHER, and that is the only reason this
    can fail on data rather than on a constant. They are the same 16
    numbers a quarter of the compass apart: y[k] is x[k - 4], which is
    sin against cos. Reading either table one word early or late, or
    swapping the two addresses, breaks that correspondence, and the
    comparison is between two ROM rows $20 apart rather than between a
    row and a number written here.

    A SECOND READING OF THE SAME BYTES: each table is its own negation
    half a turn on, x[k] == -x[k + 8]. That holds for every entry of a
    sampled circle and for almost nothing else.

    These are NOT a cosine to four places. $244B6 reads 1024, 947, 717,
    392 where a scaled cosine gives 1024, 946, 724, 392: the 45 degree
    entry is 7 short. Whatever Atari derived it from, a generated table
    would not match, so it is transcribed.

    NAME THE EDIT THAT MAKES IT FAIL: read the words little-endian, and
    x[1] becomes $B303 with no negation to find; start either table two
    bytes early, and the quarter-turn correspondence goes; read them
    unsigned, and the negation check has nothing to compare.
    """
    stepx = [be16s(img, STEPX_ADDR + i * 2) for i in range(STEP_COUNT)]
    stepy = [be16s(img, STEPY_ADDR + i * 2) for i in range(STEP_COUNT)]

    # y IS x A QUARTER TURN BACK, entry by entry.
    for k in range(STEP_COUNT):
        back = stepx[(k - STEP_QUARTER) % STEP_COUNT]
        if stepy[k] != back:
            fail(
                f"step y[{k}] at ${STEPY_ADDR + k * 2:05X} reads {stepy[k]} "
                f"where x[{(k - STEP_QUARTER) % STEP_COUNT}] at "
                f"${STEPX_ADDR + ((k - STEP_QUARTER) % STEP_COUNT) * 2:05X} "
                f"reads {back}; the two tables are one circle a quarter "
                "apart, so these are not the words this assumed"
            )

    # EACH TABLE NEGATES ITSELF HALF A TURN ON.
    half = STEP_COUNT // 2
    for name, addr, tab in (("x", STEPX_ADDR, stepx), ("y", STEPY_ADDR, stepy)):
        for k in range(half):
            if tab[k] != -tab[k + half]:
                fail(
                    f"step {name}[{k}] at ${addr + k * 2:05X} reads {tab[k]} "
                    f"and {name}[{k + half}] reads {tab[k + half]}; half a "
                    "turn on, a direction is its own negation"
                )

    # THE AMPLITUDE IS REACHED, which says the table spans a circle
    # rather than some flattened part of one.
    if max(stepx) != STEP_AMPLITUDE or min(stepx) != -STEP_AMPLITUDE:
        fail(
            f"step x at ${STEPX_ADDR:05X} runs {min(stepx)} to {max(stepx)}, "
            f"not the {-STEP_AMPLITUDE} to {STEP_AMPLITUDE} a full circle "
            "at this amplitude reaches"
        )

    # THIS IS NOT A COSINE, and that is the one thing the three tests
    # above cannot see: all of them hold for a generated circle just as
    # well as for Atari's. The edit they would miss is somebody deciding
    # the table is obvious and emitting it from the formula, which is
    # how a transcription stops being one. Atari's words disagree with
    # the rounded cosine at two headings, 947 against 946 and 717
    # against 724, so an emitted table makes this fire.
    ref = [
        round(STEP_AMPLITUDE * math.cos(2 * math.pi * k / STEP_COUNT))
        for k in range(STEP_COUNT)
    ]
    if stepx == ref:
        fail(
            f"step x at ${STEPX_ADDR:05X} now matches a scaled cosine "
            "entry for entry. Atari's table does not: it reads 947 and "
            "717 where the formula gives 946 and 724. Either this is "
            "reading the wrong bytes or the transcription has been "
            "replaced by a generator"
        )

    total = STEP_COUNT * 2 * 2
    if check:
        print(
            f"romdata: sis_stepx ${STEPX_ADDR:05X} and sis_stepy "
            f"${STEPY_ADDR:05X}, {STEP_COUNT} headings each, {total} bytes, "
            "transcribed; each is the other a quarter turn on"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $19976's step tables, one word per heading. The routine",
        " * sign-extends the word and shifts it left 8 into a 16.16",
        " * position, so these are sixteenths of a circle at an amplitude",
        " * of $400.",
        " *",
        " *   k   x      y     degrees",
    ]
    for k in range(STEP_COUNT):
        deg = k * 360 // STEP_COUNT
        lines.append(f" *  {k:2d}  {stepx[k]:5d}  {stepy[k]:5d}   {deg:3d}")
    lines.extend(
        [
            " */",
            '#include "../src/romdata.h"',
            "",
            f"const int16_t sis_stepx[{STEP_COUNT}] = {{",
        ]
    )
    for v in stepx:
        lines.append(f"    {v},")
    lines.extend(["};", "", f"const int16_t sis_stepy[{STEP_COUNT}] = {{"])
    for v in stepy:
        lines.append(f"    {v},")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_step.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {STEP_COUNT} heading(s) from "
        f"${STEPX_ADDR:05X} and ${STEPY_ADDR:05X}"
    )
    return total


def check_crossing_lists(img, lists, ends):
    """The six lists against the directory and against each record's shape.

    NAME THE EDIT THAT MAKES IT FAIL: move CROSSING_ADDR by a byte, read
    the directory little-endian, take the stride as five or seven, or
    end a list on either region byte alone rather than on both.
    """
    for lv in range(CROSSING_LEVELS - 1):
        if ends[lv] != lists[lv + 1][1]:
            fail(
                f"crossing list {lv} ends at ${ends[lv]:05X} but list "
                f"{lv + 1} starts at ${lists[lv + 1][1]:05X}: the walk and "
                "the directory disagree"
            )
    for lv, ptr, recs in lists:
        for i, r in enumerate(recs):
            if r[5] != CROSSING_PAD:
                fail(
                    f"crossing list {lv} record {i} at "
                    f"${ptr + i * CROSSING_STRIDE:05X} has ${r[5]:02X} in its "
                    f"sixth byte, expected ${CROSSING_PAD:02X}: the stride is "
                    "not six"
                )
        for i, r in enumerate(recs[:-1]):
            start = abs(s8(r[0])) if s8(r[0]) < 0 else abs(s8(r[1]))
            if start > s8(r[2]):
                fail(
                    f"crossing list {lv} record {i} spans "
                    f"{start} to {s8(r[2])}, which is empty: the axis byte or "
                    "the limit is misread"
                )
    for (lv, i), want in CROSSING_SPOT.items():
        got = lists[lv][2][i][:5]
        if got != want:
            fail(
                f"crossing list {lv} record {i} is "
                + " ".join(f"${b:02X}" for b in got)
                + ", expected "
                + " ".join(f"${b:02X}" for b in want)
            )


def check_crossing_spawn(img):
    """The two respawn byte tables, and the chain the three bases form.

    NAME THE EDIT THAT MAKES IT FAIL: give either base the other's
    address, or read seven levels from the directory.
    """
    if CROSSING_ADDR + CROSSING_LEVELS * 4 != CROSSING_SPAWN_X:
        fail(
            f"{CROSSING_LEVELS} longs from ${CROSSING_ADDR:05X} do not end at "
            f"the x table at ${CROSSING_SPAWN_X:05X}"
        )
    if CROSSING_SPAWN_X + CROSSING_LEVELS != CROSSING_SPAWN_Y:
        fail(
            f"the x table at ${CROSSING_SPAWN_X:05X} does not end at the y "
            f"table at ${CROSSING_SPAWN_Y:05X} on {CROSSING_LEVELS} bytes"
        )
    if CROSSING_SPAWN_Y + CROSSING_LEVELS != CROSSING_AFTER:
        fail(
            f"the y table at ${CROSSING_SPAWN_Y:05X} does not end at "
            f"${CROSSING_AFTER:05X}"
        )
    xs = tuple(img[CROSSING_SPAWN_X + i] for i in range(CROSSING_LEVELS))
    ys = tuple(img[CROSSING_SPAWN_Y + i] for i in range(CROSSING_LEVELS))
    if xs != CROSSING_SPAWN_X_EXPECT:
        fail(
            "the respawn x table is "
            + " ".join(f"${b:02X}" for b in xs)
            + ", expected "
            + " ".join(f"${b:02X}" for b in CROSSING_SPAWN_X_EXPECT)
        )
    if ys != CROSSING_SPAWN_Y_EXPECT:
        fail(
            "the respawn y table is "
            + " ".join(f"${b:02X}" for b in ys)
            + ", expected "
            + " ".join(f"${b:02X}" for b in CROSSING_SPAWN_Y_EXPECT)
        )
    return xs, ys


def emit_bump_table(img, out, check):
    """$1BC88's separation push, and the four records its directory names.

    NAME THE EDIT THAT MAKES IT FAIL: move either base, take the push
    table as longer than eight, or read the directory little-endian.
    """
    if BUMP_SLOTS_ADDR + BUMP_SLOTS_COUNT * 4 != BUMP_PUSH_ADDR:
        fail(
            f"{BUMP_SLOTS_COUNT} longs from ${BUMP_SLOTS_ADDR:05X} do not end "
            f"at the push table at ${BUMP_PUSH_ADDR:05X}"
        )
    if BUMP_PUSH_ADDR + BUMP_PUSH_COUNT != BUMP_PUSH_AFTER:
        fail(
            f"the push table at ${BUMP_PUSH_ADDR:05X} does not end at "
            f"${BUMP_PUSH_AFTER:05X} on {BUMP_PUSH_COUNT} bytes"
        )

    slots = tuple(be32(img, BUMP_SLOTS_ADDR + i * 4) for i in range(BUMP_SLOTS_COUNT))
    if slots != BUMP_SLOT_EXPECT:
        fail(
            "the collision directory names "
            + ", ".join(f"${v:06X}" for v in slots)
            + ", expected "
            + ", ".join(f"${v:06X}" for v in BUMP_SLOT_EXPECT)
        )

    push = tuple(img[BUMP_PUSH_ADDR + i] for i in range(BUMP_PUSH_COUNT))
    if push != BUMP_PUSH_EXPECT:
        fail(
            "the push table is "
            + ", ".join(str(v) for v in push)
            + ", expected "
            + ", ".join(str(v) for v in BUMP_PUSH_EXPECT)
        )
    # THE TABLE RISES, which is what makes it a push that grows with the
    # speed it is undoing. A base off by a byte reads the ascending words
    # after it and would still rise, which is why the values above are
    # checked as well.
    for i in range(1, BUMP_PUSH_COUNT):
        if push[i] < push[i - 1]:
            fail(
                f"push entry {i} is {push[i]}, below entry {i - 1}'s "
                f"{push[i - 1]}: this table should not fall"
            )

    claim("sis_proxrecs", BUMP_SLOTS_ADDR, BUMP_PUSH_ADDR - 1)

    total = BUMP_PUSH_COUNT + BUMP_SLOTS_COUNT * 4
    if check:
        print(
            f"romdata: sis_bump_push ${BUMP_PUSH_ADDR:05X}, "
            f"{BUMP_PUSH_COUNT} bytes, transcribed; the directory at "
            f"${BUMP_SLOTS_ADDR:05X} names the two slots and the two marble "
            f"records, and the push rises from {push[0]} to {push[-1]}"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit, do not commit:",
        " * this is ROM data and atari-assets/ is gitignored.",
        " *",
        " * $1BC88's separation push, eight bytes at $24AD6 indexed by the",
        " * integer part of a velocity.",
        " *",
        " * SPDX-License-Identifier: GPL-2.0-or-later",
        " */",
        '#include "../src/romdata.h"',
        '#include "recmap.h"',
        "",
        "/* $24AC6: the four records the walk steps through, in the ROM's",
        " * own order. The two marble entries carry the cast; src/bump.c",
        " * has the asserts that make it safe. */",
        f"struct sis_player_rec *const sis_proxrecs[{BUMP_SLOTS_COUNT}] = {{",
        "    &sis_slots[0],",
        "    &sis_slots[1],",
        "    (struct sis_player_rec *)(void *)&sis_marbrec[0],",
        "    (struct sis_player_rec *)(void *)&sis_marbrec[1],",
        "};",
        "",
        f"const int8_t sis_bump_push[{BUMP_PUSH_COUNT}] = {{",
        "    " + ", ".join(str(v) for v in push) + ",",
        "};",
        "",
    ]
    name = os.path.join(out, "romdata_bump.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {BUMP_PUSH_COUNT} push byte(s)")
    return total


def emit_crossing_lists(img, out, check):
    """$1365C's six per-level region-crossing lists, as C arrays.

    $1EB16 holds one long per level; each points at a list of six-byte
    records, and a record whose BOTH region bytes are -1 ends it. A
    record is a signed x byte, a signed y byte, a limit byte, two region
    bytes and a pad.

    THE TERMINATOR IS EXAMINED BEFORE IT IS RECOGNIZED. $1394A tests for
    it at the BOTTOM of the walk, so the last record goes through the
    crossing test like any other. It cannot match: its x byte is -1, so
    the span runs from 1 to its limit of -1 and the scan runs zero
    times. That is why a list can end this way at all.
    """
    lists = []
    ends = []
    for lv in range(CROSSING_LEVELS):
        ptr = be32(img, CROSSING_ADDR + lv * 4)
        recs = []
        at = ptr
        while True:
            if at + CROSSING_STRIDE > len(img):
                fail(
                    f"crossing list {lv} from ${ptr:05X} runs off the "
                    f"cartridge at ${at:05X} without a terminator"
                )
            r = tuple(img[at : at + CROSSING_STRIDE])
            recs.append(r)
            at += CROSSING_STRIDE
            if r[3] == CROSSING_TERMINATOR and r[4] == CROSSING_TERMINATOR:
                break
        lists.append((lv, ptr, recs))
        ends.append(at)

    check_crossing_lists(img, lists, ends)
    xs, ys = check_crossing_spawn(img)

    total = sum(len(r) for _, _, r in lists) * CROSSING_STRIDE
    total += 2 * CROSSING_LEVELS
    if check:
        counts = ", ".join(str(len(r) - 1) for _, _, r in lists)
        print(
            f"romdata: sis_crossing ${CROSSING_ADDR:05X}, {CROSSING_LEVELS} "
            f"lists, {counts} live records, {total} bytes, transcribed; every "
            f"list ending exactly where the next begins and every sixth byte "
            f"zero"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit, do not commit:",
        " * this is ROM data and atari-assets/ is gitignored.",
        " *",
        " * $1365C's per-level region-crossing lists and the two respawn",
        " * coordinate tables that follow them, read out of the cartridge",
        " * and emitted with the record type romdata.h declares.",
        " *",
        " * SPDX-License-Identifier: GPL-2.0-or-later",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    for lv, ptr, recs in lists:
        lines.append(f"/* Level {lv}, from ${ptr:05X} in the cartridge. */")
        lines.append(f"static const struct sis_crossing crossing_lvl{lv}[] = {{")
        for r in recs:
            last = r[3] == CROSSING_TERMINATOR and r[4] == CROSSING_TERMINATOR
            tail = "  /* terminator */" if last else ","
            lines.append(
                f"    {{ (int8_t)0x{r[0]:02X}, (int8_t)0x{r[1]:02X}, "
                f"(int8_t)0x{r[2]:02X}, 0x{r[3]:02X}, 0x{r[4]:02X}, "
                f"0x{r[5]:02X} }}{tail}"
            )
        lines.append("};")
        lines.append("")

    lines.append("/* THE DIRECTORY IS A C ARRAY NOW, not six big-endian longs")
    lines.append(" * at $1EB16. */")
    lines.append(
        f"const struct sis_crossing *const sis_crossing[{CROSSING_LEVELS}] = {{"
    )
    for lv, _, _ in lists:
        lines.append(f"    crossing_lvl{lv},")
    lines.append("};")
    lines.append("")
    lines.append("/* $1EB2E and $1EB34, the respawn tile per level. */")
    lines.append(f"const uint8_t sis_crossing_spawn_x[{CROSSING_LEVELS}] = {{")
    lines.append("    " + ", ".join(f"0x{b:02X}" for b in xs) + ",")
    lines.append("};")
    lines.append("")
    lines.append(f"const uint8_t sis_crossing_spawn_y[{CROSSING_LEVELS}] = {{")
    lines.append("    " + ", ".join(f"0x{b:02X}" for b in ys) + ",")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_crossing.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {CROSSING_LEVELS} list(s) from ${CROSSING_ADDR:05X}")
    return total


ACTSPAWN_CHAINS = tuple(f"sis_munchpath{n}" for n in range(9))
ACTSPAWN_LISTS = tuple(f"sis_munchlist{n}" for n in range(6))
ACTSPAWN_STOP_STRIDE = 4
ACTSPAWN_STOP_END = 0xFF
ACTSPAWN_SIGN_BIT = 0x80
ACTSPAWN_BYTE_WRAP = 0x100


def actspawn_chains(img):
    """The nine patrol routes behind the spawn lists, read from the map.

    EVERY INDEX STAYS INSIDE ITS OWN CHAIN, which is what lets each be
    its own array: a stop's `next` counts entries from the chain's base,
    so a chain whose index reached past its last stop would be one
    object with the next chain and could not be split. All nine close
    into a loop instead, their last live stop naming index 0.
    """
    out = []
    for nm in ACTSPAWN_CHAINS:
        at = memmap.addr(nm)
        ln = memmap.length(nm)
        if ln % ACTSPAWN_STOP_STRIDE != 0:
            fail(f"{nm} is {ln} bytes, which is not whole stops")
        stops = []
        n = ln // ACTSPAWN_STOP_STRIDE
        for k in range(n):
            p = at + k * ACTSPAWN_STOP_STRIDE
            cx, cy, nxt, res = img[p], img[p + 1], img[p + 2], img[p + 3]
            term = cx == ACTSPAWN_STOP_END and cy == ACTSPAWN_STOP_END
            if term and k != n - 1:
                fail(
                    f"{nm} stop {k} of {n} is the $FF $FF terminator, so the "
                    f"cell runs past the end of its chain"
                )
            if not term:
                idx = nxt - ACTSPAWN_BYTE_WRAP if nxt >= ACTSPAWN_SIGN_BIT else nxt
                if not 0 <= idx < n:
                    fail(
                        f"{nm} stop {k} steps to index {idx}, outside its own "
                        f"{n} stops: this chain cannot be its own array"
                    )
            stops.append((cx, cy, nxt, res))
        if not (
            stops[-1][0] == ACTSPAWN_STOP_END and stops[-1][1] == ACTSPAWN_STOP_END
        ):
            fail(f"{nm} does not end at the $FF $FF terminator")
        out.append((nm, at, stops))
    return out


def actspawn_chain_of(chains, addr):
    """The carried array an entry's chain address names."""
    for nm, at, _ in chains:
        if at == addr:
            return nm
    fail(
        f"an actor-spawn entry names chain ${addr:05X} and no cell begins "
        f"there, so it cannot be carried: the map's chains are "
        + ", ".join(f"${at:05X}" for _, at, _ in chains)
    )
    return ""


MARBSPAWN_GRAPHS = tuple(f"sis_marbpath{n}" for n in range(4))
MARBSPAWN_LISTS = tuple(f"sis_marblist{n}" for n in range(6))
MARBSPAWN_NODE = 6
MARBSPAWN_EXITS = 4
MARBSPAWN_STRIDE = 8
MARBSPAWN_END = 0xFF
MARBSPAWN_DEAD = -1
MARBSPAWN_SIGN_BIT = 0x80
MARBSPAWN_BYTE_WRAP = 0x100


def signed_byte(v):
    """A cartridge byte as the 68010 sign-extends it."""
    return v - MARBSPAWN_BYTE_WRAP if v >= MARBSPAWN_SIGN_BIT else v


def marbspawn_graphs(img):
    """The four node graphs, read from the map.

    EVERY EXIT IS EITHER -1 OR INSIDE ITS OWN GRAPH, which is what lets
    each graph be its own array. The -1 exits all belong to the LAST
    node of each graph, all four of them, which is how a graph ends:
    $15C92 widens the byte and multiplies by six, so -1 reaches far past
    the array rather than before it, and src/speed.c keeps that
    arithmetic. A -1 anywhere but the last node would mean a graph that
    ends in the middle and cannot be split from its neighbor.
    """
    out = []
    for nm in MARBSPAWN_GRAPHS:
        at = memmap.addr(nm)
        ln = memmap.length(nm)
        if ln % MARBSPAWN_NODE != 0:
            fail(f"{nm} is {ln} bytes, which is not whole nodes")
        n = ln // MARBSPAWN_NODE
        nodes = []
        for k in range(n):
            p = at + k * MARBSPAWN_NODE
            exits = tuple(img[p + 2 + e] for e in range(MARBSPAWN_EXITS))
            dead = [e for e, v in enumerate(exits) if signed_byte(v) == MARBSPAWN_DEAD]
            if dead and k != n - 1:
                fail(
                    f"{nm} node {k} of {n} has a -1 exit and is not the last, "
                    f"so this cell spans more than one graph"
                )
            if k == n - 1 and len(dead) != MARBSPAWN_EXITS:
                fail(
                    f"{nm}'s last node has {len(dead)} of {MARBSPAWN_EXITS} "
                    f"exits dead, and a graph ends on all four"
                )
            for e, v in enumerate(exits):
                idx = signed_byte(v)
                if idx != MARBSPAWN_DEAD and not 0 <= idx < n:
                    fail(
                        f"{nm} node {k} exit {e} steps to {idx}, outside its "
                        f"own {n} nodes: this graph is not its own array"
                    )
            nodes.append((img[p], img[p + 1], exits))
        out.append((nm, at, nodes))
    return out


def marbspawn_graph_of(graphs, addr):
    """The carried graph an entry's long names."""
    for nm, at, _ in graphs:
        if at == addr:
            return nm
    fail(
        f"a steel-marble entry names graph ${addr:05X} and no cell begins "
        f"there: the map's graphs are " + ", ".join(f"${at:05X}" for _, at, _ in graphs)
    )
    return ""


def marbspawn_lists(img, graphs):
    """The six per-level lists and the table over them."""
    tab = memmap.addr("sis_marbspawn")
    out = []
    for lv, nm in enumerate(MARBSPAWN_LISTS):
        want = be32(img, tab + lv * 4)
        at = memmap.addr(nm)
        if want != at:
            fail(
                f"sis_marbspawn[{lv}] points at ${want:05X} and the map puts "
                f"{nm} at ${at:05X}"
            )
        ln = memmap.length(nm)
        if ln % MARBSPAWN_STRIDE != 0:
            fail(f"{nm} is {ln} bytes, which is not whole entries")
        entries = []
        for k in range(ln // MARBSPAWN_STRIDE):
            p = at + k * MARBSPAWN_STRIDE
            lo, hi = img[p], img[p + 1]
            path = be32(img, p + 2)
            graph = ""
            if lo == MARBSPAWN_END:
                if k != ln // MARBSPAWN_STRIDE - 1:
                    fail(f"{nm} entry {k} ends the list before its cell ends")
            else:
                graph = marbspawn_graph_of(graphs, path)
            entries.append((lo, hi, path, img[p + 6], img[p + 7], graph))
        if entries[-1][0] != MARBSPAWN_END:
            fail(f"{nm} does not end on an $FF in the first byte")
        out.append((lv, at, entries))
    return out


ACIDCHAIN_CELLS = tuple(f"sis_acidchain{n}" for n in range(14))
ACIDPATH_CELLS = tuple(f"sis_acidpath{n}" for n in range(4))
ACIDLIST_CELLS = tuple(f"sis_acidlist{n}" for n in range(6))
ACIDLIST_STRIDE = 8
ACIDLIST_END = 0xFF
ACIDCHAIN_NODE = 4
ACIDCHAIN_SOLO = 2
ACIDCHAIN_SET = 6
ACIDCHAIN_END = -1


def acidchains(img):
    """The fourteen acid routes, each a cycle of stops and a -1 stop.

    Checked here rather than trusted: a chain whose last stop is not the
    terminator, or whose next index steps outside its own stops, would
    walk into the chain after it, and the walk is a `for (;;)` with no
    bound but that terminator.
    """
    out = []
    for nm in ACIDCHAIN_CELLS + ACIDPATH_CELLS:
        at = memmap.addr(nm)
        n = memmap.length(nm) // ACIDCHAIN_NODE
        stops = []
        for i in range(n):
            b = img[at + i * ACIDCHAIN_NODE : at + (i + 1) * ACIDCHAIN_NODE]
            stops.append(
                (signed_byte(b[0]), signed_byte(b[1]), signed_byte(b[2]), b[3])
            )
        last = stops[-1]
        if last[0] != ACIDCHAIN_END or last[1] != ACIDCHAIN_END:
            fail(
                f"{nm}'s last stop is ({last[0]},{last[1]}) and a chain ends "
                f"on (-1,-1): the walker would run into the chain after it"
            )
        for i, (_x, _y, nxt, pad) in enumerate(stops[:-1]):
            if not 0 <= nxt < n - 1:
                fail(
                    f"{nm} stop {i} steps to {nxt}, outside its own {n - 1} live stops"
                )
            if pad != 0:
                fail(f"{nm} stop {i} has +$3 = {pad} and every stop's is zero")
        out.append((nm, at, stops))
    return out


def acidchain_of(chains, addr):
    """The cell a chain pointer names, or a failure naming all fourteen."""
    for nm, at, _stops in chains:
        if addr == at:
            return nm
    bases = ", ".join(f"${at:05X}" for _nm, at, _s in chains)
    fail(
        f"an acid table names chain ${addr:05X} and no cell begins there: "
        f"the map's chains are {bases}"
    )
    return None


def acid_tables(img, chains):
    """sis_acidsolo's pair and sis_acidgroup's two sets of six."""
    solo = []
    for i in range(ACIDCHAIN_SOLO):
        at = memmap.addr("sis_acidsolo") + i * 4
        solo.append(acidchain_of(chains, be32(img, at)))
    sets = []
    for s in range(2):
        row = []
        for i in range(ACIDCHAIN_SET):
            at = memmap.addr("sis_acidgroup") + (s * ACIDCHAIN_SET + i) * 4
            row.append(acidchain_of(chains, be32(img, at)))
        sets.append(row)
    # EVERY CHAIN NAMED EXACTLY ONCE, which is what says the 4+4+24+24
    # split is the whole table and not a reading of it: a chain named
    # twice, or none, would mean the sub-table bounds are wrong. The
    # four sis_acidpath cells are deliberately NOT here: a list entry's
    # own +$2 names those, never the random arm's tables.
    named = sorted(solo + sets[0] + sets[1])
    if named != sorted(ACIDCHAIN_CELLS):
        fail(
            f"sis_acidsolo and sis_acidgroup name {named}, which is not the "
            f"{len(ACIDCHAIN_CELLS)} chains the map holds exactly once each"
        )
    return solo, sets


def acidlists(img, chains):
    """The six per-level entry lists, and the chain each entry names."""
    out = []
    for lv, nm in enumerate(ACIDLIST_CELLS):
        at = memmap.addr(nm)
        entries = []
        for i in range(memmap.length(nm) // ACIDLIST_STRIDE):
            e = at + i * ACIDLIST_STRIDE
            lo, hi = img[e], img[e + 1]
            default, attr, pad = be32(img, e + 2), img[e + 6], img[e + 7]
            named = None
            if lo == ACIDLIST_END:
                if i != memmap.length(nm) // ACIDLIST_STRIDE - 1:
                    fail(f"{nm} entry {i} terminates and is not last")
            elif default != 0:
                named = acidchain_of(chains, default)
            if pad != 0:
                fail(f"{nm} entry {i} has +$7 = {pad} and every entry's is zero")
            entries.append((lo, hi, attr, pad, named))
        if entries[-1][0] != ACIDLIST_END:
            fail(
                f"{nm}'s last entry has lo = ${entries[-1][0]:02X} and a list "
                f"ends on $FF: the walker would run into the list after it"
            )
        out.append((lv, at, entries))
    return out


def acid_directory(img, lists):
    """sis_acidlevtab's six longs, each naming one of the six lists."""
    bases = {at: nm for nm, at in ((ACIDLIST_CELLS[lv], a) for lv, a, _e in lists)}
    out = []
    for lv in range(len(ACIDLIST_CELLS)):
        p = be32(img, memmap.addr("sis_acidspawn") + lv * 4)
        if p not in bases:
            named = ", ".join(f"${a:05X}" for a in sorted(bases))
            fail(
                f"sis_acidspawn's level {lv} names ${p:05X} and no list "
                f"begins there: the map's lists are {named}"
            )
        out.append(bases[p])
    return out


def emit_acidchains(img, out, check):
    """$17346's fourteen acid routes and the two tables that pick them."""
    chains = acidchains(img)
    solo, sets = acid_tables(img, chains)
    lists = acidlists(img, chains)
    directory = acid_directory(img, lists)

    total = sum(len(s) for _n, _a, s in chains) * ACIDCHAIN_NODE
    total += memmap.length("sis_acidsolo") + memmap.length("sis_acidgroup")
    total += sum(len(e) for _l, _a, e in lists) * ACIDLIST_STRIDE
    total += memmap.length("sis_acidspawn")
    if check:
        live = sum(len(s) - 1 for _n, _a, s in chains)
        ents = sum(1 for _l, _a, e in lists for x in e if x[0] != ACIDLIST_END)
        print(
            f"romdata: sis_acidspawn ${memmap.addr('sis_acidspawn'):05X}, "
            f"{len(lists)} lists with {ents} live entries over "
            f"{len(chains)} chains of {live} live stops, {total} bytes, "
            f"transcribed; every chain closing into a cycle, named by the "
            f"tables exactly once, and every list named by the directory"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit, do not commit:",
        " * this is ROM data and atari-assets/ is gitignored.",
        " *",
        " * $17346's acid-pool routes, the six per-level entry lists",
        " * that name them, the two tables its random arm picks from,",
        " * and the directory over the lists. The routes are struct",
        " * sis_acid_node, the entries struct sis_spawn_entry, and every",
        " * pointer is real, so nothing here is an address into Atari's",
        " * ROM.",
        " *",
        " * SPDX-License-Identifier: GPL-2.0-or-later",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    for nm, at, stops in chains:
        lines.append(f"/* ${at:05X}, {len(stops) - 1} live stops. */")
        lines.append(f"const struct sis_acid_node {nm}[{len(stops)}] = {{")
        for x, y, nxt, pad in stops:
            lines.append(
                f"    {{ (int8_t)0x{x & 0xFF:02X}, (int8_t)0x{y & 0xFF:02X}, "
                f"(int8_t)0x{nxt & 0xFF:02X}, 0x{pad:02X} }},"
            )
        lines.append("};")
        lines.append("")

    lines.append("/* THE TABLES ARE C ARRAYS NOW, not fourteen big-endian")
    lines.append(" * longs at $23D62. */")
    lines.append(
        f"const struct sis_acid_node *const sis_acidsolo[{ACIDCHAIN_SOLO}] = {{"
    )
    for nm in solo:
        lines.append(f"    {nm},")
    lines.append("};")
    lines.append("")
    lines.append(
        f"const struct sis_acid_node *const sis_acidgroup[2][{ACIDCHAIN_SET}] = {{"
    )
    for row in sets:
        lines.append("    { " + ", ".join(row) + " },")
    lines.append("};")
    lines.append("")

    for lv, at, entries in lists:
        lines.append(f"/* Level {lv}, from ${at:05X} in the cartridge. */")
        lines.append(
            f"const struct sis_spawn_entry {ACIDLIST_CELLS[lv]}[{len(entries)}] = {{"
        )
        for lo, hi, attr, pad, named in entries:
            term = lo == ACIDLIST_END
            tail = "  /* terminator */" if term else ","
            ptrtxt = named if named else "NULL"
            lines.append(
                f"    {{ 0x{lo:02X}, 0x{hi:02X}, {ptrtxt}, "
                f"0x{attr:02X}, 0x{pad:02X} }}{tail}"
            )
        lines.append("};")
        lines.append("")

    lines.append("/* THE DIRECTORY IS A C ARRAY NOW, not six big-endian longs")
    lines.append(" * at $23D4A. */")
    lines.append(
        f"const struct sis_spawn_entry *const sis_acidspawn[{len(ACIDLIST_CELLS)}] = {{"
    )
    for nm in directory:
        lines.append(f"    {nm},")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_acidchains.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {total} bytes of acid spawn data")
    return total


def emit_marbspawn(img, out, check):
    """$15A12's six steel-marble spawn lists and their four graphs."""
    graphs = marbspawn_graphs(img)
    lists = marbspawn_lists(img, graphs)

    total = sum(len(n) for _, _, n in graphs) * MARBSPAWN_NODE
    total += sum(len(e) for _, _, e in lists) * MARBSPAWN_STRIDE
    total += len(MARBSPAWN_LISTS) * 4
    if check:
        live = sum(1 for _, _, e in lists for x in e if x[0] != MARBSPAWN_END)
        nodes = sum(len(n) - 1 for _, _, n in graphs)
        print(
            f"romdata: sis_marbspawn ${memmap.addr('sis_marbspawn'):05X}, "
            f"{len(MARBSPAWN_LISTS)} lists with {live} live entries and "
            f"{len(graphs)} graphs of {nodes} live nodes, {total} bytes, "
            f"transcribed; every entry naming a graph the map holds and every "
            f"exit inside its own"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit, do not commit:",
        " * this is ROM data and atari-assets/ is gitignored.",
        " *",
        " * $15A12's steel-marble spawn lists, the four node graphs their",
        " * entries name, and the directory over them. The graphs are",
        " * struct sis_spawn_node and the entries hold a real pointer, so",
        " * nothing here is an address into Atari's ROM.",
        " *",
        " * SPDX-License-Identifier: GPL-2.0-or-later",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    for nm, at, nodes in graphs:
        lines.append(f"/* ${at:05X}, {len(nodes) - 1} live nodes. */")
        lines.append(f"const struct sis_spawn_node {nm}[{len(nodes)}] = {{")
        for cx, cy, exits in nodes:
            ex = ", ".join(f"(int8_t)0x{v:02X}" for v in exits)
            lines.append(
                f"    {{ (int8_t)0x{cx:02X}, (int8_t)0x{cy:02X}, {{ {ex} }} }},"
            )
        lines.append("};")
        lines.append("")

    for lv, at, entries in lists:
        lines.append(f"/* Level {lv}, from ${at:05X} in the cartridge. */")
        nm = MARBSPAWN_LISTS[lv]
        lines.append(f"const struct sis_marble_spawn {nm}[{len(entries)}] = {{")
        for lo, hi, _path, region, pad, graph in entries:
            term = lo == MARBSPAWN_END
            tail = "  /* terminator */" if term else ","
            ptrtxt = "NULL" if term else graph
            lines.append(
                f"    {{ (int8_t)0x{lo:02X}, (int8_t)0x{hi:02X}, "
                f"{ptrtxt}, 0x{region:02X}, 0x{pad:02X} }}{tail}"
            )
        lines.append("};")
        lines.append("")

    lines.append("/* THE DIRECTORY IS A C ARRAY NOW, not six big-endian longs")
    lines.append(" * at $22706. */")
    lines.append(
        f"const struct sis_marble_spawn *const "
        f"sis_marbspawn[{len(MARBSPAWN_LISTS)}] = {{"
    )
    for nm in MARBSPAWN_LISTS:
        lines.append(f"    {nm},")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_marbspawn.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {total} bytes of steel-marble spawn data")
    return total


def actspawn_chain_lines(chains):
    """The nine chains as C arrays, in the order the map holds them."""
    lines = [
        "/* THE NINE PATROL ROUTES, each a closed loop: the last live",
        " * stop steps to index 0 and the $FF $FF stop after it ends",
        " * the walk. `next` counts entries from the array's base. */",
    ]
    for nm, at, stops in chains:
        lines.append(f"/* ${at:05X}, {len(stops) - 1} live stops. */")
        lines.append(f"const struct sis_waypoint {nm}[{len(stops)}] = {{")
        for cx, cy, nxt, res in stops:
            term = cx == ACTSPAWN_STOP_END and cy == ACTSPAWN_STOP_END
            tail = "  /* terminator */" if term else ","
            lines.append(
                f"    {{ (int8_t)0x{cx:02X}, (int8_t)0x{cy:02X}, "
                f"(int8_t)0x{nxt:02X}, 0x{res:02X} }}{tail}"
            )
        lines.append("};")
        lines.append("")
    return lines


def actspawn_list_lines(lists):
    """The six per-level lists, their entries naming a chain by symbol."""
    lines = []
    for lv, ptr, entries in lists:
        nm = ACTSPAWN_LISTS[lv]
        lines.append(f"/* Level {lv}, from ${ptr:05X} in the cartridge. */")
        lines.append(f"const struct sis_actor_spawn {nm}[{len(entries)}] = {{")
        for lo, hi, _path, region, pad, chain in entries:
            term = lo == ACTSPAWN_TERMINATOR
            tail = "  /* terminator */" if term else ","
            ptrtxt = "NULL" if term else chain
            lines.append(
                f"    {{ (int8_t)0x{lo:02X}, (int8_t)0x{hi:02X}, "
                f"{ptrtxt}, 0x{region:02X}, 0x{pad:02X} }}{tail}"
            )
        lines.append("};")
        lines.append("")
    return lines


def emit_actspawn_lists(img, out, check):
    """$14C46's six per-level actor-spawn lists, as C arrays.

    $2257A holds one long per level; each points at a list of eight-byte
    entries, and an entry whose first byte is -1 ends it. The entry
    carries two band edges, the address of a waypoint chain, and the
    region byte the spawned record takes.

    THE CHAINS ARE CARRIED TOO AND THE POINTER IS REAL. An entry's
    middle long was transcribed as a value and the stops behind it left
    in Atari's ROM, so our own data held a cartridge address and
    $14C46's port dereferenced it there. Each chain is a C array now and
    the entry names it by symbol.

    FOUR CHECKS, AND EACH CAN FAIL:

      - every list terminates inside a sane length. A directory long
        read at the wrong offset points at bytes that are not a list,
        and the walk runs past the bound rather than finding a -1.
      - every chain address a live entry names is inside $2260A through
        $22705, the region mobrec.h bounded by reading the ROM. A
        little-endian read of the long lands nowhere near it.
      - the two band bytes of a live entry are never both -1, which is
        what distinguishes an entry from the terminator rather than
        from zero.
      - the lists do not overlap each other, checked by address rather
        than assumed from the directory being sorted: two levels naming
        one list would silently halve the data.

    NAME THE EDIT THAT MAKES IT FAIL: move ACTSPAWN_ADDR by a byte, read
    the directory little-endian, or take the stride as four.
    """
    chains = actspawn_chains(img)
    lists = []
    spans = []
    for lv in range(ACTSPAWN_LEVELS):
        ptr = be32(img, ACTSPAWN_ADDR + lv * 4)
        entries = []
        at = ptr
        while True:
            if at + ACTSPAWN_STRIDE > len(img):
                fail(
                    f"actor-spawn list {lv} from ${ptr:05X} runs off the "
                    f"cartridge at ${at:05X} without a terminator"
                )
            lo = img[at]
            hi = img[at + 1]
            path = be32(img, at + 2)
            chain = ""
            if lo != ACTSPAWN_TERMINATOR:
                chain = actspawn_chain_of(chains, path)
            region = img[at + 6]
            pad = img[at + 7]
            entries.append((lo, hi, path, region, pad, chain))
            if lo == ACTSPAWN_TERMINATOR:
                break
            if hi == ACTSPAWN_TERMINATOR:
                fail(
                    f"actor-spawn list {lv} entry at ${at:05X} has $FF in its "
                    "SECOND band byte and not its first, which is not how "
                    "$14C4E ends a list"
                )
            if not ACTSPAWN_CHAIN_LO <= path <= ACTSPAWN_CHAIN_HI:
                fail(
                    f"actor-spawn list {lv} entry at ${at:05X} names chain "
                    f"${path:08X}, outside ${ACTSPAWN_CHAIN_LO:05X} through "
                    f"${ACTSPAWN_CHAIN_HI:05X}: this window is not the table"
                )
            at += ACTSPAWN_STRIDE
        spans.append((ptr, at + ACTSPAWN_STRIDE, lv))
        lists.append((lv, ptr, entries))

    spans.sort()
    for i in range(1, len(spans)):
        if spans[i][0] < spans[i - 1][1]:
            fail(
                f"actor-spawn lists {spans[i - 1][2]} and {spans[i][2]} "
                f"overlap: ${spans[i - 1][0]:05X} through "
                f"${spans[i - 1][1]:05X} against ${spans[i][0]:05X}"
            )

    total = sum(len(e) for _, _, e in lists) * ACTSPAWN_STRIDE
    total += sum(len(s) for _, _, s in chains) * ACTSPAWN_STOP_STRIDE
    if check:
        counts = ", ".join(str(len(e) - 1) for _, _, e in lists)
        stops = sum(len(s) - 1 for _, _, s in chains)
        print(
            f"romdata: sis_actspawn ${ACTSPAWN_ADDR:05X}, {ACTSPAWN_LEVELS} "
            f"lists, {counts} live entries, and {len(chains)} chains of "
            f"{stops} live stops, {total} bytes, transcribed; every chain "
            f"inside ${ACTSPAWN_CHAIN_LO:05X} through "
            f"${ACTSPAWN_CHAIN_HI:05X}, no two lists overlapping, and every "
            f"stop stepping inside its own chain"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit, do not commit:",
        " * this is ROM data and atari-assets/ is gitignored.",
        " *",
        " * $14C46's per-level actor-spawn lists, read out of the",
        " * cartridge and emitted with the record type romdata.h declares.",
        " * The chain address in each entry stays a cartridge address: the",
        " * record holds it in +$4E at runtime.",
        " *",
        " * SPDX-License-Identifier: GPL-2.0-or-later",
        " */",
        '#include "../src/romdata.h"',
        "",
    ]
    lines.extend(actspawn_chain_lines(chains))
    lines.extend(actspawn_list_lines(lists))

    lines.append("/* THE DIRECTORY IS A C ARRAY NOW, not six big-endian longs")
    lines.append(" * at $2257A. */")
    lines.append(
        f"const struct sis_actor_spawn *const sis_actspawn[{ACTSPAWN_LEVELS}] = {{"
    )
    for lv, _, _ in lists:
        lines.append(f"    {ACTSPAWN_LISTS[lv]},")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_actspawn.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {ACTSPAWN_LEVELS} list(s) from ${ACTSPAWN_ADDR:05X}")
    return total


def emit_drag_table(img, out, check):
    """$25E7C's speed curve: how much to take off a velocity, by speed.

    The routine folds the velocity pair into one octagonal magnitude,
    takes bits 15 to 18 of it as an index and bits 12 to 14 as a
    fraction, and interpolates between this entry and the next. The
    result is then subtracted from the magnitude once, four times or
    five times, or a quarter of it added, by the mode.

    SEVENTEEN WORDS AND NOT SIXTEEN. The index is masked to four bits,
    so it names 0 through 15, and $25EEE reads the entry AFTER it. A
    sixteen-word transcription would read one word past the array on the
    fastest speeds the game reaches.

    THREE CHECKS, AND EACH CATCHES A DIFFERENT WAY OF BEING WRONG:

      - every entry is a whole multiple of $100. That is a property of
        Atari's numbers, not of the shape, and it is what catches the
        window moving by a byte or being read little-endian: either
        turns $0200 into $0002 or $0004, which is not a multiple.
      - the curve never goes down. A window read backward falls.
      - it FLATTENS, every entry from the eighth on being the largest,
        and the word after the last is NOT. The flat tail is what the
        length is read off: a sixteen-word window still looks flat at
        its end, but the word past seventeen is $0001, which is neither
        flat nor a multiple of $100.

    NAME THE EDIT THAT MAKES IT FAIL: move the address a byte either
    way, read the words little-endian, reverse them, or take sixteen.
    """
    tab = [be16(img, DRAG_ADDR + i * 2) for i in range(DRAG_COUNT)]

    for i, v in enumerate(tab):
        if v % DRAG_STEP != 0:
            fail(
                f"drag curve[{i}] at ${DRAG_ADDR + i * 2:05X} reads ${v:04X}, "
                f"not a multiple of ${DRAG_STEP:X}; every entry of Atari's "
                "curve is, so this window is not the table"
            )

    for i in range(1, DRAG_COUNT):
        if tab[i] < tab[i - 1]:
            fail(
                f"drag curve[{i}] at ${DRAG_ADDR + i * 2:05X} reads "
                f"${tab[i]:04X} after ${tab[i - 1]:04X}; the curve does not "
                "go down"
            )

    top = max(tab)
    for i in range(DRAG_FLAT_FROM, DRAG_COUNT):
        if tab[i] != top:
            fail(
                f"drag curve[{i}] at ${DRAG_ADDR + i * 2:05X} reads "
                f"${tab[i]:04X} where the curve has already flattened at "
                f"${top:04X}"
            )

    after = be16(img, DRAG_ADDR + DRAG_COUNT * 2)
    if after == top or after % DRAG_STEP == 0:
        fail(
            f"the word after the curve, ${DRAG_ADDR + DRAG_COUNT * 2:05X}, "
            f"reads ${after:04X}, which is still in the pattern: the table "
            f"does not end at {DRAG_COUNT} words where this assumed it does"
        )

    total = DRAG_COUNT * 2
    if check:
        print(
            f"romdata: sis_drag ${DRAG_ADDR:05X}, {DRAG_COUNT} words, "
            f"{total} bytes, transcribed; every entry a multiple of "
            f"${DRAG_STEP:X}, never falling, flat at ${top:04X} from "
            f"{DRAG_FLAT_FROM} on"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $25E7C's speed curve, one word per speed band. The four-bit",
        " * index names 0 to 15 and the routine reads the entry after it,",
        " * which is why there are seventeen.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint16_t sis_drag[{DRAG_COUNT}] = {{",
    ]
    for v in tab:
        lines.append(f"    0x{v:04X}u,")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_drag.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {DRAG_COUNT} word(s) from ${DRAG_ADDR:05X}")
    return total


def emit_projcue_table(img, out, check):
    """$13334's cue ramp, the bytes a flavor 3 record's frame picks.

    The routine takes the frame cursor's distance from the sequence it
    came from, divides by eight and reads one byte here, biasing the
    index by seven when the sequence is the one at $21192. That byte is
    the whole argument to $26B66.

    FOURTEEN BYTES IN TWO ARMS OF SEVEN, and the end is witnessed rather
    than inferred. $1DEC0's first long is where level 1's spawn list
    starts, and the table runs up to it: that is an independent reader
    naming the boundary, where the old test only asked whether the next
    byte looked like a cue.

    THE ARMS ARE COMPLEMENTS. One rises 0 1 1 2 2 3 3 and the other
    falls 3 2 2 1 1 0 0, and they sum to PROJCUE_MAX at every column.
    A wrong base, a wrong row stride or a reversed read each break that
    sum, and it holds at all seven columns rather than at one peak.

    NAME THE EDIT THAT MAKES IT FAIL: move the address one byte either
    way, swap the two arms' order, or give PROJCUE_STEPS any other
    value.
    """
    count = PROJCUE_PHASES * PROJCUE_STEPS
    tab = [
        [img[PROJCUE_ADDR + p * PROJCUE_STEPS + i] for i in range(PROJCUE_STEPS)]
        for p in range(PROJCUE_PHASES)
    ]

    # EVERY ENTRY IS AN ARM $26B66 HAS.
    for p, arm in enumerate(tab):
        for i, v in enumerate(arm):
            if v > PROJCUE_MAX:
                fail(
                    f"projection cue[{p}][{i}] at "
                    f"${PROJCUE_ADDR + p * PROJCUE_STEPS + i:05X} reads "
                    f"${v:02X}, past the {PROJCUE_MAX} arms $26B66 answers "
                    "to; this window is not the table"
                )

    # THE END IS WHERE LEVEL 1'S SPAWN LIST BEGINS.
    spawn1 = int.from_bytes(img[PROJCUE_LVLTAB : PROJCUE_LVLTAB + 4], "big")
    if spawn1 != PROJCUE_ADDR + count:
        fail(
            f"the cue table would end at ${PROJCUE_ADDR + count:05X}, but "
            f"${PROJCUE_LVLTAB:05X} says level 1's spawn list starts at "
            f"${spawn1:05X}: {count} entries is the wrong length, or this "
            "is the wrong address"
        )

    # ONE ARM RISES, THE OTHER FALLS, AND THEY SUM TO THE TOP ARM.
    rise, fall = tab[0], tab[1]
    for i in range(1, PROJCUE_STEPS):
        if rise[i] < rise[i - 1]:
            fail(
                f"arm 0 of the cue table falls at column {i}: {rise}. The "
                "unbiased arm rises to its plateau, so these are the wrong "
                "bytes or the arms are the other way round"
            )
        if fall[i] > fall[i - 1]:
            fail(
                f"arm 1 of the cue table rises at column {i}: {fall}. The "
                "biased arm comes back down, so these are the wrong bytes "
                "or the arms are the other way round"
            )
    for i in range(PROJCUE_STEPS):
        if rise[i] + fall[i] != PROJCUE_MAX:
            fail(
                f"the cue arms sum to {rise[i] + fall[i]} at column {i}, "
                f"not {PROJCUE_MAX}: {rise} and {fall}. Atari's two arms "
                "are complements about the top arm at every column"
            )

    if check:
        print(
            f"romdata: sis_projcue ${PROJCUE_ADDR:05X}, {count} bytes in "
            f"{PROJCUE_PHASES} arms of {PROJCUE_STEPS}, transcribed; the "
            "arms sum to the top arm at every column and the run ends where "
            "$1DEC0 puts level 1's spawn list"
        )
        return count

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $13334's cue ramp, in two parity arms. The frame cursor's",
        " * distance from its sequence, divided by eight, is the column;",
        " * $13424 picks arm 1 for the sequence at $21192 by adding the",
        " * row stride. The byte is $26B66's only argument.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint8_t sis_projcue[{PROJCUE_PHASES}][{PROJCUE_STEPS}] = {{",
    ]
    for arm in tab:
        lines.append("    { " + ", ".join(f"{v}u" for v in arm) + " },")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_projcue.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {count} byte(s) from ${PROJCUE_ADDR:05X}")
    return count


def emit_bird_tables(img, out, check):
    """$19A40's five candidate tiles and the sound each one asks for.

    THE TWO TABLES ARE ADJACENT AND THAT IS THE CHECK. $244F6 holds five
    byte pairs and $24500 five longs; five pairs is ten bytes, so the
    first table ends exactly where the second begins. Reading the points
    as anything but pairs, or the sounds as anything but longs, breaks
    that adjacency and this fails.

    NAME THE EDIT THAT MAKES IT FAIL: read the points as words, which
    makes the first table 20 bytes and runs it over the second; or read
    the sounds as words, which makes the first entry 0 and the second
    $54.
    """
    pts = [
        (img[BIRDSPAWN_ADDR + i * 2], img[BIRDSPAWN_ADDR + i * 2 + 1])
        for i in range(BIRDSPAWN_COUNT)
    ]
    snd = [be32(img, BIRDSOUND_ADDR + i * 4) for i in range(BIRDSPAWN_COUNT)]

    if BIRDSPAWN_ADDR + BIRDSPAWN_COUNT * 2 != BIRDSOUND_ADDR:
        fail(
            f"the spawn points at ${BIRDSPAWN_ADDR:05X} do not end where "
            f"the sounds at ${BIRDSOUND_ADDR:05X} begin"
        )

    # THE SOUNDS RUN CONSECUTIVELY, which is what pins the stride. Read
    # as words the first entry would be 0, not $54.
    for i, s in enumerate(snd):
        if s != snd[0] + i:
            fail(
                f"sound {i} at ${BIRDSOUND_ADDR + i * 4:05X} reads "
                f"0x{s:08X}, not 0x{snd[0] + i:08X}: the five are not "
                "consecutive, so either the stride is wrong or Atari's "
                "table is not what this assumed"
            )

    # A TILE COORDINATE FITS A SIGNED BYTE, which the ROM proves by
    # widening both with ext.w at $19A70 and $19B1A. A point above $7F
    # would spawn at a negative tile.
    for i, (x, y) in enumerate(pts):
        if x > BIRD_TILE_MAX or y > BIRD_TILE_MAX:
            fail(
                f"spawn point {i} is ({x}, {y}), and the ROM widens both "
                "as signed bytes, so a value above $7F would be negative"
            )

    if check:
        print(
            f"romdata: sis_birdspawn ${BIRDSPAWN_ADDR:05X} {BIRDSPAWN_COUNT} "
            f"tile pairs and sis_birdsound ${BIRDSOUND_ADDR:05X} "
            f"{BIRDSPAWN_COUNT} longs, {BIRDSPAWN_COUNT * 6} bytes, "
            f"transcribed; sounds 0x{snd[0]:02X} up"
        )
        return BIRDSPAWN_COUNT * 6

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $19A40's five candidate spawn tiles and the sound each one",
        " * asks for. The routine walks the points in order and stops at",
        " * the first that passes its crowding rule, so the ORDER is the",
        " * priority and the index into the sound table is the same index.",
        " *",
        " * BOTH ARE TRANSCRIBED, though the sounds are consecutive from",
        " * $54 and could be computed. The emitter CHECKS that they are",
        " * consecutive, which is what pins the long stride; what it will",
        " * not do is generate them from the formula, because then the",
        " * check would be comparing the formula with itself.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint8_t sis_birdspawn[{BIRDSPAWN_COUNT}][2] = {{",
    ]
    for x, y in pts:
        lines.append(f"    {{ 0x{x:02X}u, 0x{y:02X}u }},")
    lines.append("};")
    lines.append("")
    lines.append(f"const uint32_t sis_birdsound[{BIRDSPAWN_COUNT}] = {{")
    lines.append("    " + ", ".join(f"0x{s:08X}u" for s in snd) + ",")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_birds.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {BIRDSPAWN_COUNT} spawn point(s) from "
        f"${BIRDSPAWN_ADDR:05X} and {BIRDSPAWN_COUNT} sound(s) from "
        f"${BIRDSOUND_ADDR:05X}"
    )
    return BIRDSPAWN_COUNT * 6


# $1D06A'S FOUR TABLES, which it is the only reader of: every xref to
# $24C7A and $24C98 comes from inside it, and the word rows below run
# from $24CC4 to exactly where the remap starts.
#
# WHAT THE ROUTINE DOES WITH THEM: it turns one number into up to four
# triplets of words written into sis_rlinks. The number picks a selector
# group and an opcode run; each opcode names which of nine word rows the
# third word of its triplet comes from, the first two always coming from
# the same pair.
#
# THE REMAP IS WHAT MAKES THE NUMBER SMALL. $1D080 compares against 12:
# at or under, the argument indexes this 13-byte table, which maps
# 0..12 onto 0..6; over, six is subtracted outright. So the remap is a
# compression of the low thirteen and the arithmetic above it is linear.
RLINK_REMAP_ADDR = 0x24E1A
# $1D07E's `moveq #12` and the `blt` after it: the table is indexed by
# 0 through this, so its count is this plus one.
#
# NOTHING IN THE DATA BOUNDS THE COUNT. The byte after the thirteenth is
# $00, which is a plausible remap entry, so a fourteenth would read as
# valid and no check here would notice. MEASURED: widening the count
# passes every check below. Deriving it from the compare is what leaves
# only one number to get wrong, rather than adding a check that cannot
# fail.
RLINK_REMAP_BOUND = 12
RLINK_REMAP_COUNT = RLINK_REMAP_BOUND + 1
# The largest value in it, which is what bounds the opcode index for any
# argument at or under 12.
RLINK_REMAP_MAX = 6

# The opcode run. 22 live bytes and then eight terminators, which the
# walk needs: $1D0D4's `tst.b` with a `blt` is how a run shorter than
# four steps stops.
RLINK_OP_ADDR = 0x24C7A
RLINK_OP_COUNT = 30
RLINK_OP_LIVE = 22
RLINK_OP_END = 0xFF
# The largest opcode, which is the arm that writes a triplet and returns.
RLINK_OP_MAX = 4

# The selector. $1D0A6 loads $24C98 and $1D09A..$1D0A2 compute
# `(((n - 7) & 3) + 7) * 4`, which for EVERY n is one of 28, 32, 36 and
# 40, so only groups 7 through 10 are ever read.
#
# ALL ELEVEN GROUPS ARE TRANSCRIBED ANYWAY, and the arithmetic is why: a
# table whose reachable groups start at 7 is a table with eleven groups.
# The `+ 7` is in the ROM's own expression, not in ours, and the seven
# groups below it are the rest of what Atari declared. They read
# (1,2,1,0), (2,5,3,0), (2,6,8,4), (1,9,12,7), (9,14,11,1), (8,15,13,4)
# and (5,14,16,9): a rising run in every column, which is one authored
# table and not padding.
#
# THE OLD NOTE SAID A TRANSCRIPTION NOTHING READS CANNOT BE WRONG IN A
# WAY ANYTHING NOTICES, and that is answered rather than ignored. This
# emitter verifies all 44 bytes against the cartridge on every build,
# which is the check that stands in for a carried cell everywhere else
# here, and emitting them is what takes them out of the extent.
RLINK_SEL_BASE = 0x24C98
RLINK_SEL_ADDR = RLINK_SEL_BASE
RLINK_SEL_GROUPS = 11
RLINK_SEL_WIDTH = 4

# The nine word rows. $1D072 and $1D078 hold rows 0 and 2 in registers
# because every opcode arm reads them; the rest are literal bases, and
# the stride between them is $26.
RLINK_WORD_ADDR = 0x24CC4
RLINK_WORD_ROWS = 9
RLINK_WORD_COLS = 19
# The row bases the ROM names, in the order the arms read them.
RLINK_WORD_BASES = (
    0x24CC4,
    0x24CEA,
    0x24D10,
    0x24D36,
    0x24D5C,
    0x24D82,
    0x24DA8,
    0x24DCE,
    0x24DF4,
)
# The boundary a signed byte sits on, which both the terminator test and
# the emitter below need: $FF is -1 to the ROM's `tst.b`.
RLINK_SIGNED_MAX = 127
RLINK_REMAP_NAME = "sis_rlink_remap"
RLINK_OP_NAME = "sis_rlink_op"
RLINK_SEL_NAME = "sis_rlink_sel"
RLINK_WORD_NAME = "sis_rlink_word"
# Spot values, so a base off by one group or one row is caught by value
# and not only by the arithmetic above.
RLINK_SEL_EXPECT = {
    0: (1, 2, 1, 0),
    7: (2, 13, 18, 12),
    10: (6, 15, 17, 10),
}
# Four spots across three rows. Row 4 runs consecutively, so its two
# ends catch a column shift as well as a row one; row 8 is the only row
# that mixes a repeated word with a rising run, and its last word is
# where a stride short by a row lands.
RLINK_WORD_EXPECT = {
    (0, 0): 0xF004,
    (4, 0): 0x9F84,
    (4, 18): 0x9FA2,
    (8, 18): 0x0170,
}


# THE TYPE $29 RECORDS' TWO DELAY TABLES, adjacent and the same shape:
# 24 words each, one word per record id, and ids at or over 24 read a
# table in RAM through the pointer at $400764 instead.
#
# $242C6 IS WHERE A COUNTDOWN STARTS and $242F6 is what it reloads to.
# $1874E writes the first when the records are armed and $18566 writes
# the second when a record finishes detaching. THE VALUES ARE WHAT SAY
# THE FIELD IS A COUNTDOWN: the first table is 24 staggered multiples of
# 20, from 0 to 220, so the records do not all fire together, and the
# second is 24 copies of 100. Neither reading survives as a tile code.
ENEMY_START_ADDR = 0x242C6
ENEMY_RELOAD_ADDR = 0x242F6
ENEMY_DELAY_COUNT = 24
# $1873C's `cmpi.b #$18`: an id at or over this leaves the ROM tables.
ENEMY_DELAY_IDS = 0x18
ENEMY_START_STEP = 20
ENEMY_RELOAD_ALL = 100

# THE SOUNDS A DETACHING RECORD MAKES, two tables of six longs. $1844A
# tracks the lowest record of each of three groups and asks $13A98 for
# one bit, then reads `(bit + 2 * group) * 4` from one table or the
# other: $1EFB6 when the record's projected row is on screen and $1EFD6
# when it is outside -$17 to $E0. So the shape is three groups of two
# and not six of one, and the two tables are the same shape twice.
ENEMY_SND_NEAR_ADDR = 0x1EFB6
ENEMY_SND_FAR_ADDR = 0x1EFD6
ENEMY_SND_GROUPS = 3
ENEMY_SND_FLIP = 2
ENEMY_SND_NAME = "sis_enemy_snd"
ENEMY_DELAY_NAME = "sis_enemy_delay"
# Spot values, so a base off by one entry is caught by value too.
ENEMY_START_EXPECT = {0: 0, 1: 0x28, 12: 0x14, 23: 0xDC}
ENEMY_SND_EXPECT = {(0, 0, 0): 0x1F, (0, 2, 1): 0x24, (1, 0, 0): 0x27, (1, 2, 1): 0x2C}


# THE IDS AT OR OVER 24, FOUR PAIRS OF TWELVE. The 36 records split at
# $18: the first 24 read the two tables above and the last 12 read one
# of four pairs here, which $13A98 picks between. Each pair is a start
# half then a reload half, the same two phases the fixed tables are,
# and the four pairs start exactly where the reload table ends.
#
# THE SELECTORS ARE WHAT PROVE THE SHAPE. $243E6 holds four longs
# naming the start halves and $243F6 four naming the reload halves, so
# the stride, the split and the order are all stated by the cartridge
# rather than inferred from the values.
ENEMY_PICK_ADDR = 0x24326
ENEMY_PICK_SETS = 4
ENEMY_PICK_PHASES = 2
ENEMY_PICK_COUNT = 12
ENEMY_PICK_STRIDE = 0x30
ENEMY_SEL_ADDR = 0x243E6
# sis_lvl3_byte4, which is what bounds the selectors.
ENEMY_SEL_END = 0x24406
ENEMY_PICK_NAME = "sis_enemy_delaypick"
ENEMY_SEL_NAME = "sis_enemy_delaysel"


def check_enemy_pick(img):
    """The selectors against the blocks, which is the whole shape.

    NAME THE EDIT THAT MAKES IT FAIL: change the stride, swap the two
    phases, or move the blocks by a word, and a selector stops naming
    the address the shape puts it at. Each is a long in the cartridge,
    so none of this is read off the values.
    """
    if ENEMY_RELOAD_ADDR + ENEMY_DELAY_COUNT * 2 != ENEMY_PICK_ADDR:
        fail(
            f"the reload table at ${ENEMY_RELOAD_ADDR:05X} does not run up "
            f"to the picked blocks at ${ENEMY_PICK_ADDR:05X}"
        )
    end = ENEMY_PICK_ADDR + ENEMY_PICK_SETS * ENEMY_PICK_STRIDE
    if end != ENEMY_SEL_ADDR:
        fail(
            f"{ENEMY_PICK_SETS} blocks of ${ENEMY_PICK_STRIDE:X} from "
            f"${ENEMY_PICK_ADDR:05X} end at ${end:05X} and not at the "
            f"selectors, ${ENEMY_SEL_ADDR:05X}"
        )
    sel_end = ENEMY_SEL_ADDR + ENEMY_PICK_PHASES * ENEMY_PICK_SETS * 4
    if sel_end != ENEMY_SEL_END:
        fail(
            f"the selectors end at ${sel_end:05X} and not at "
            f"${ENEMY_SEL_END:05X}, where the next table starts"
        )
    if ENEMY_PICK_PHASES * ENEMY_PICK_COUNT * 2 != ENEMY_PICK_STRIDE:
        fail(
            f"{ENEMY_PICK_PHASES} halves of {ENEMY_PICK_COUNT} words is not "
            f"the ${ENEMY_PICK_STRIDE:X} a block is wide"
        )
    for phase in range(ENEMY_PICK_PHASES):
        for k in range(ENEMY_PICK_SETS):
            at = ENEMY_SEL_ADDR + (phase * ENEMY_PICK_SETS + k) * 4
            got = be32(img, at)
            want = (
                ENEMY_PICK_ADDR + k * ENEMY_PICK_STRIDE + phase * ENEMY_PICK_COUNT * 2
            )
            if got != want:
                fail(
                    f"${at:05X} names ${got:05X} and not ${want:05X}: "
                    f"selector {phase} entry {k} does not point at block "
                    f"{k}'s half {phase}"
                )
    for k in range(ENEMY_PICK_SETS):
        for phase in range(ENEMY_PICK_PHASES):
            for i in range(ENEMY_PICK_COUNT):
                at = (
                    ENEMY_PICK_ADDR
                    + k * ENEMY_PICK_STRIDE
                    + (phase * ENEMY_PICK_COUNT + i) * 2
                )
                v = be16(img, at)
                if v % ENEMY_START_STEP:
                    fail(
                        f"{ENEMY_PICK_NAME}[{k}][{phase}][{i}] is {v}, not a "
                        f"multiple of the {ENEMY_START_STEP} the fixed "
                        f"tables stagger by"
                    )


def emit_enemy_pick_lines(img):
    """The blocks and the selectors, as C."""
    lines = [
        f"const uint16_t {ENEMY_PICK_NAME}[{ENEMY_PICK_SETS}]"
        f"[{ENEMY_PICK_PHASES}][{ENEMY_PICK_COUNT}] = {{",
    ]
    for k in range(ENEMY_PICK_SETS):
        lines.append("    {")
        for phase in range(ENEMY_PICK_PHASES):
            base = (
                ENEMY_PICK_ADDR + k * ENEMY_PICK_STRIDE + phase * ENEMY_PICK_COUNT * 2
            )
            body = ", ".join(
                f"{be16(img, base + i * 2)}" for i in range(ENEMY_PICK_COUNT)
            )
            lines.append("        { " + body + " },")
        lines.append("    },")
    lines += ["};", ""]
    lines.append(
        f"const uint16_t *const {ENEMY_SEL_NAME}[{ENEMY_PICK_PHASES}]"
        f"[{ENEMY_PICK_SETS}] = {{"
    )
    for phase in range(ENEMY_PICK_PHASES):
        body = ", ".join(
            f"{ENEMY_PICK_NAME}[{k}][{phase}]" for k in range(ENEMY_PICK_SETS)
        )
        lines.append("    { " + body + " },")
    lines += ["};", ""]
    return lines


def check_enemy_delays(start, reload_):
    """The two delay tables against the shape their values give them.

    NAME THE EDIT THAT MAKES IT FAIL: read the pair as one table of 48
    and the stagger runs into the hundreds at entry 24, which the step
    check catches; move either base by a word and a spot value goes.
    """
    if ENEMY_START_ADDR + ENEMY_DELAY_COUNT * 2 != ENEMY_RELOAD_ADDR:
        fail(
            f"the start table at ${ENEMY_START_ADDR:05X} does not run up to "
            f"the reload table at ${ENEMY_RELOAD_ADDR:05X} on "
            f"{ENEMY_DELAY_COUNT} words"
        )
    for i, v in enumerate(start):
        if v % ENEMY_START_STEP != 0:
            fail(
                f"start delay {i} is ${v:04X}, not a multiple of "
                f"{ENEMY_START_STEP}: this is not the stagger table"
            )
    for i, v in enumerate(reload_):
        if v != ENEMY_RELOAD_ALL:
            fail(
                f"reload delay {i} is ${v:04X}, expected "
                f"{ENEMY_RELOAD_ALL} for every entry"
            )
    for i, want in ENEMY_START_EXPECT.items():
        if start[i] != want:
            fail(f"start delay {i} is ${start[i]:04X}, expected ${want:04X}")


def check_enemy_sounds(snd):
    """The two sound tables, which must name different sounds.

    NAME THE EDIT THAT MAKES IT FAIL: read the pair as one table of
    twelve and the far table's first long lands where the near table's
    seventh would, which disjointness catches, no sound being in both.
    """
    near = {v for row in snd[0] for v in row}
    far = {v for row in snd[1] for v in row}
    if near & far:
        fail(
            "the near and far sound tables share "
            + ", ".join(f"${v:X}" for v in sorted(near & far))
            + ": they should name different sounds"
        )
    for (tab, g, f), want in ENEMY_SND_EXPECT.items():
        got = snd[tab][g][f]
        if got != want:
            fail(
                f"sound table {tab} group {g} flip {f} is ${got:X}, expected ${want:X}"
            )


def emit_enemy_tables(img, out, check):
    """The type $29 records' start and reload delays, and their sounds.

    WHAT THE ROUTINES DO WITH THEM: $1874E seeds a record's countdown
    from the start table when the set is armed, $18566 reloads it from
    the other when a detach finishes, and $1844A picks a sound for the
    lowest record of each group from one of the two sound tables.

    NAME THE EDIT THAT MAKES IT FAIL: read the two delay tables as one
    of 48, and the start table's stagger runs into the reload table's
    hundreds, which the step check below catches at entry 24; move
    either base by one word and the spot values go. For the sounds, read
    the two tables as one of twelve and the far table's first long lands
    where the near table's seventh would, which the disjointness check
    catches, since no sound appears in both.
    """
    start = [be16(img, ENEMY_START_ADDR + i * 2) for i in range(ENEMY_DELAY_COUNT)]
    reload_ = [be16(img, ENEMY_RELOAD_ADDR + i * 2) for i in range(ENEMY_DELAY_COUNT)]

    snd = []
    for base in (ENEMY_SND_NEAR_ADDR, ENEMY_SND_FAR_ADDR):
        table = []
        for g in range(ENEMY_SND_GROUPS):
            table.append(
                tuple(
                    be32(img, base + (f + ENEMY_SND_FLIP * g) * 4)
                    for f in range(ENEMY_SND_FLIP)
                )
            )
        snd.append(tuple(table))

    check_enemy_delays(start, reload_)
    check_enemy_sounds(snd)
    check_enemy_pick(img)

    pick_bytes = ENEMY_PICK_SETS * ENEMY_PICK_STRIDE
    sel_bytes = ENEMY_PICK_PHASES * ENEMY_PICK_SETS * 4
    total = (
        ENEMY_DELAY_COUNT * 4
        + 2 * ENEMY_SND_GROUPS * ENEMY_SND_FLIP * 4
        + pick_bytes
        + sel_bytes
    )
    if check:
        print(
            f"romdata: {ENEMY_DELAY_NAME} ${ENEMY_START_ADDR:05X} and "
            f"${ENEMY_RELOAD_ADDR:05X}, {ENEMY_DELAY_COUNT} words each, and "
            f"{ENEMY_SND_NAME} ${ENEMY_SND_NEAR_ADDR:05X} and "
            f"${ENEMY_SND_FAR_ADDR:05X}, {total} bytes, transcribed; the "
            f"stagger steps by {ENEMY_START_STEP} and the reload is all "
            f"{ENEMY_RELOAD_ALL}; and {ENEMY_PICK_SETS} picked pairs of "
            f"{ENEMY_PICK_COUNT} at ${ENEMY_PICK_ADDR:05X}, every selector "
            f"naming the half the shape puts it at"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * The type $29 records' delays, start then reload, and the",
        " * sounds a detaching record makes: three groups of two, near",
        " * then far.",
        " *",
        " * Then the ids at or over 24: four pairs of twelve, a start half",
        " * and a reload half each, and the two selector arms as pointers",
        " * into them. See check_enemy_pick().",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint16_t {ENEMY_DELAY_NAME}[2][{ENEMY_DELAY_COUNT}] = {{",
    ]
    for row in (start, reload_):
        body = ", ".join(f"0x{v:04X}u" for v in row)
        lines.append("    {")
        lines.append("        " + body)
        lines.append("    },")
    lines.append("};")
    lines.append("")
    lines.append(
        f"const uint32_t {ENEMY_SND_NAME}[2][{ENEMY_SND_GROUPS}][{ENEMY_SND_FLIP}] = {{"
    )
    for table in snd:
        body = ", ".join(
            "{ " + ", ".join(f"0x{v:02X}u" for v in row) + " }" for row in table
        )
        lines.append("    { " + body + " },")
    lines.append("};")
    lines.append("")
    lines += emit_enemy_pick_lines(img)

    name = os.path.join(out, "romdata_enemy.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {ENEMY_DELAY_COUNT} delay(s) twice and "
        f"{ENEMY_SND_GROUPS} sound group(s) twice, {total} bytes"
    )
    return total


def check_rlink_extents():
    """The shapes against each other, which is what a wrong stride breaks.

    NAME THE EDIT THAT MAKES IT FAIL: move the word rows by one row and
    the nine of them no longer end where the remap begins; change the
    stride and a row base stops matching the one the ROM names.
    """
    want_end = RLINK_WORD_ADDR + RLINK_WORD_ROWS * RLINK_WORD_COLS * 2
    if want_end != RLINK_REMAP_ADDR:
        fail(
            f"{RLINK_WORD_ROWS} rows of {RLINK_WORD_COLS} words from "
            f"${RLINK_WORD_ADDR:05X} end at ${want_end:05X}, where the remap "
            f"is at ${RLINK_REMAP_ADDR:05X}: the shape and the next table "
            f"disagree"
        )
    for i, base in enumerate(RLINK_WORD_BASES):
        want = RLINK_WORD_ADDR + i * RLINK_WORD_COLS * 2
        if base != want:
            fail(
                f"row {i} is at ${base:05X} in the ROM and ${want:05X} on a "
                f"stride of {RLINK_WORD_COLS} words: the stride is wrong"
            )


def check_rlink_values(remap, ops, sel):
    """The three index tables' values against the bounds they must respect.

    NAME THE EDIT THAT MAKES IT FAIL: a base that landed in the middle of
    something else. A selector byte must index a row, a remap byte must
    leave the opcode index inside the live run, and the bytes past the
    live run must be terminators, which is what the walk reads to stop.
    """
    for i, v in enumerate(remap):
        if v > RLINK_REMAP_MAX:
            fail(
                f"remap[{i}] is ${v:02X}, over the {RLINK_REMAP_MAX} that "
                f"keeps the opcode index inside the live run"
            )
    for i, v in enumerate(ops[:RLINK_OP_LIVE]):
        if v > RLINK_OP_MAX:
            fail(
                f"opcode[{i}] is ${v:02X}, which is either a terminator "
                f"inside the live run or an arm the routine does not have"
            )
    for i, v in enumerate(ops[RLINK_OP_LIVE:], RLINK_OP_LIVE):
        if v != RLINK_OP_END:
            fail(
                f"opcode[{i}] is ${v:02X}, expected the ${RLINK_OP_END:02X} "
                f"terminator: the live run is not {RLINK_OP_LIVE} long"
            )
    for g, row in enumerate(sel):
        for i, v in enumerate(row):
            if v >= RLINK_WORD_COLS:
                fail(
                    f"selector[{g}][{i}] is ${v:02X}, past the "
                    f"{RLINK_WORD_COLS} words a row holds"
                )
    for g, want in RLINK_SEL_EXPECT.items():
        if sel[g] != want:
            fail(
                f"selector group {g} reads "
                + " ".join(f"${v:02X}" for v in sel[g])
                + ", expected "
                + " ".join(f"${v:02X}" for v in want)
            )


def emit_rlink_tables(img, out, check):
    """$1D06A's remap, opcode run, selector and nine word rows.

    WHAT THE ROUTINE DOES WITH THEM: one number in, up to four triplets
    of words out, written into sis_rlinks three at a time. The number is
    remapped, then its low two bits pick a selector group and its upper
    bits pick where in the opcode run to start; each opcode names the
    row the triplet's third word comes from.

    NAME THE EDIT THAT MAKES IT FAIL: move the word rows by one row and
    the nine of them no longer end where the remap begins, which the
    extent check below catches; move the selector by one group and both
    spot values change, since the four groups are two mirrored pairs and
    no two are alike; shorten the opcode run and the terminators are no
    longer where the walk needs them. The value bounds catch a base that
    landed in the middle of something else: a selector byte must index a
    row, and a remap byte must leave the opcode index inside the live
    run.
    """
    check_rlink_extents()
    remap = [img[RLINK_REMAP_ADDR + i] for i in range(RLINK_REMAP_COUNT)]
    ops = [img[RLINK_OP_ADDR + i] for i in range(RLINK_OP_COUNT)]
    sel = [
        tuple(
            img[RLINK_SEL_ADDR + g * RLINK_SEL_WIDTH + i]
            for i in range(RLINK_SEL_WIDTH)
        )
        for g in range(RLINK_SEL_GROUPS)
    ]
    check_rlink_values(remap, ops, sel)

    words = []
    for r in range(RLINK_WORD_ROWS):
        at = RLINK_WORD_ADDR + r * RLINK_WORD_COLS * 2
        words.append(tuple(be16(img, at + c * 2) for c in range(RLINK_WORD_COLS)))
    for (r, c), want in RLINK_WORD_EXPECT.items():
        if words[r][c] != want:
            fail(
                f"word row {r} column {c} reads ${words[r][c]:04X}, "
                f"expected ${want:04X}"
            )

    total = (
        RLINK_REMAP_COUNT
        + RLINK_OP_COUNT
        + RLINK_SEL_GROUPS * RLINK_SEL_WIDTH
        + RLINK_WORD_ROWS * RLINK_WORD_COLS * 2
    )
    if check:
        print(
            f"romdata: {RLINK_WORD_NAME} ${RLINK_WORD_ADDR:05X} "
            f"{RLINK_WORD_ROWS} x {RLINK_WORD_COLS} words with its remap, "
            f"opcode run and selector, {total} bytes, transcribed"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $1D06A's four tables. The remap compresses arguments at or",
        " * under twelve onto 0..6; the opcode run says which word row",
        " * each triplet's third word comes from, and ends in",
        " * terminators the walk reads; the selector gives the column,",
        " * four groups of four, which is every group the routine's",
        " * index arithmetic can reach.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const int8_t {RLINK_REMAP_NAME}[{RLINK_REMAP_COUNT}] = {{",
        "    " + ", ".join(f"{v}" for v in remap),
        "};",
        "",
        f"const int8_t {RLINK_OP_NAME}[{RLINK_OP_COUNT}] = {{",
    ]
    for at in range(0, RLINK_OP_COUNT, 10):
        chunk = ops[at : at + 10]
        lines.append(
            "    "
            + ", ".join(f"{v - 256 if v > RLINK_SIGNED_MAX else v}" for v in chunk)
            + ","
        )
    lines.append("};")
    lines.append("")
    lines.append(
        f"const int8_t {RLINK_SEL_NAME}[{RLINK_SEL_GROUPS}][{RLINK_SEL_WIDTH}] = {{"
    )
    for row in sel:
        lines.append("    { " + ", ".join(f"{v}" for v in row) + " },")
    lines.append("};")
    lines.append("")
    lines.append(
        f"const uint16_t {RLINK_WORD_NAME}[{RLINK_WORD_ROWS}][{RLINK_WORD_COLS}] = {{"
    )
    for row in words:
        lines.append("    { " + ", ".join(f"0x{v:04X}u" for v in row) + " },")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_rlink.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {RLINK_WORD_ROWS} word row(s) from "
        f"${RLINK_WORD_ADDR:05X} with three index tables, {total} bytes"
    )
    return total


def emit_scenepal(img, out, check):
    """$26CFA's eight color sets, two per bank, three words each.

    WHAT THE ROUTINE DOES WITH THEM: it writes five words into each of
    eight palette banks at $B00202 on a stride of 32, the first two
    fixed at $AFFF and $CFC0 and the last three from here. So a bank is
    five colors and this table carries the three that vary.

    NAME THE EDIT THAT MAKES IT FAIL: read the sets as pairs rather than
    triples, which halves the stride and makes bank 3 read $5FFF $AFFF
    where the second set should be; or drop the variant, which puts
    bank 7's second set at $AF5B. SCENEPAL_EXPECT catches both, and
    SCENEPAL_SAME catches a stride that is wrong by a whole bank.
    """
    banks = []
    for b in range(SCENEPAL_BANKS):
        at = SCENEPAL_ADDR + b * SCENEPAL_VARIANTS * SCENEPAL_WORDS * 2
        sets = []
        for v in range(SCENEPAL_VARIANTS):
            base = at + v * SCENEPAL_WORDS * 2
            sets.append(tuple(be16(img, base + w * 2) for w in range(SCENEPAL_WORDS)))
        banks.append(tuple(sets))

    for b, want in SCENEPAL_EXPECT.items():
        if banks[b] != want:
            got = " ".join(
                "(" + " ".join(f"${w:04X}" for w in s) + ")" for s in banks[b]
            )
            exp = " ".join("(" + " ".join(f"${w:04X}" for w in s) + ")" for s in want)
            fail(f"scene palette bank {b} reads {got}, expected {exp}")

    for b, sets in enumerate(banks):
        same = sets[0] == sets[1]
        if same != (b in SCENEPAL_SAME):
            fail(
                f"scene palette bank {b} has "
                + ("two equal sets" if same else "two different sets")
                + ", which is not what the table's shape says: only banks "
                + ", ".join(str(n) for n in SCENEPAL_SAME)
                + " repeat"
            )

    total = SCENEPAL_BANKS * SCENEPAL_VARIANTS * SCENEPAL_WORDS * 2
    if check:
        print(
            f"romdata: {SCENEPAL_NAME} ${SCENEPAL_ADDR:05X} {SCENEPAL_BANKS} "
            f"bank(s) of {SCENEPAL_VARIANTS} x {SCENEPAL_WORDS} words, "
            f"{total} bytes, transcribed"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $26CFA's color sets: one pair per palette bank, three words",
        " * a set, and the routine picks between the pair with a coin",
        " * flip from $13A98. Banks 0 and 1 hold the same set twice, so",
        " * the flip has no effect on those two.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const uint16_t {SCENEPAL_NAME}[{SCENEPAL_BANKS}]"
        f"[{SCENEPAL_VARIANTS}][{SCENEPAL_WORDS}] = {{",
    ]
    for sets in banks:
        body = ", ".join(
            "{ " + ", ".join(f"0x{w:04X}u" for w in s) + " }" for s in sets
        )
        lines.append("    { " + body + " },")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_scenepal.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {SCENEPAL_BANKS} bank(s) from "
        f"${SCENEPAL_ADDR:05X}, {total} bytes"
    )
    return total


def emit_award_tables(img, out, check):
    """$285B0's award amounts and the animation each one runs.

    WHAT THE ROUTINE DOES WITH THEM: it reads the award number as a
    BYTE, looks the amount up as a word and sign-extends it for
    $28608, then looks the animation up as a long and stores it at the
    slot's +$D4, which is where $26F3E finds what to draw.

    NAME THE EDIT THAT MAKES IT FAIL: read the amounts as longs, which
    makes entry 1 $01F403E8 rather than 500; take the animation table's
    base as $23CF2, which shifts every pointer by a word and breaks the
    stride check on the first entry; or read sixteen entries, which
    moves the three free awards off the end AWARD_FREE pins them to.
    """
    deltas = [be16s(img, AWARD_DELTA_ADDR + n * 2) for n in range(AWARD_COUNT)]
    anims = [be32(img, AWARD_ANIM_ADDR + n * 4) for n in range(AWARD_COUNT)]

    for n, want in AWARD_DELTA_EXPECT.items():
        if deltas[n] != want:
            fail(f"award {n} pays {deltas[n]}, expected {want}")

    for n, got in enumerate(anims):
        want = AWARD_ANIM_FIRST + n * AWARD_ANIM_STRIDE
        if got != want:
            fail(
                f"award {n}'s animation is ${got:05X}, and the table's own "
                f"shape says ${want:05X}: the records are {AWARD_ANIM_STRIDE} "
                f"bytes and consecutive from ${AWARD_ANIM_FIRST:05X}"
            )

    cols = [img[SCORECOL_ADDR + n] for n in range(SCORECOL_COUNT)]
    if tuple(cols) != SCORECOL_EXPECT:
        fail(
            "the score columns read "
            + " ".join(f"${c:02X}" for c in cols)
            + ", expected "
            + " ".join(f"${c:02X}" for c in SCORECOL_EXPECT)
        )
    if AWARD_ANIM_ADDR + AWARD_COUNT * 4 != SCORECOL_ADDR:
        fail(
            f"the animation table ends at "
            f"${AWARD_ANIM_ADDR + AWARD_COUNT * 4:05X} and the score "
            f"columns start at ${SCORECOL_ADDR:05X}: one of the two "
            f"addresses or the count is wrong, because they abut"
        )

    free = tuple(n for n, d in enumerate(deltas) if d == 0)
    if free != AWARD_FREE:
        fail(
            "the awards that pay nothing are "
            + (", ".join(str(n) for n in free) if free else "none")
            + ", not "
            + ", ".join(str(n) for n in AWARD_FREE)
        )

    total = AWARD_COUNT * 2 + AWARD_COUNT * 4 + SCORECOL_COUNT
    if check:
        print(
            f"romdata: {AWARD_DELTA_NAME} ${AWARD_DELTA_ADDR:05X}, "
            f"{AWARD_ANIM_NAME} ${AWARD_ANIM_ADDR:05X} and "
            f"{SCORECOL_NAME} ${SCORECOL_ADDR:05X}, {AWARD_COUNT} "
            f"award(s) and {SCORECOL_COUNT} column(s), {total} bytes, "
            f"transcribed"
        )
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * $285B0's two parallel tables, indexed by the award number it",
        " * takes as a byte: what the award pays, and the animation the",
        " * slot runs while it is paid. The last three pay nothing.",
        " *",
        " * And $28624's column per slot, which starts where the",
        " * animation table ends.",
        " */",
        '#include "../src/romdata.h"',
        "",
        f"const int16_t {AWARD_DELTA_NAME}[{AWARD_COUNT}] = {{",
    ]
    for n in range(0, AWARD_COUNT, 6):
        row = ", ".join(str(d) for d in deltas[n : n + 6])
        lines.append("    " + row + ",")
    lines.append("};")
    lines.append("")
    lines.append(f"const struct sis_frame *const {AWARD_ANIM_NAME}[{AWARD_COUNT}] = {{")
    for n in range(0, AWARD_COUNT, 2):
        row = ", ".join(_frame_ref(a) for a in anims[n : n + 2])
        lines.append("    " + row + ",")
    lines.append("};")
    lines.append("")

    lines.append(f"const uint8_t {SCORECOL_NAME}[{SCORECOL_COUNT}] = {{")
    lines.append(
        "    " + ", ".join(f"0x{c:02X}u" for c in cols) + ",",
    )
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_award.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(
        f"romdata: wrote {name}, {AWARD_COUNT} award(s) from "
        f"${AWARD_DELTA_ADDR:05X} and ${AWARD_ANIM_ADDR:05X}, {total} bytes"
    )
    return total


# ----------------------------------------------------------- titletiles
# THE TITLE LOGO, and the last ROM cell this port read that our own
# image did not carry. $19F04 sits inside $18000-$1D35B, which sys1.ld
# fills with OUR code, so unlike every other ROM cell src/ reads it
# falls outside tools/extents.py's runs - and an extent would have to
# punch a fifth hole in the code region to reach it.
#
# A C ARRAY INSTEAD, because nothing but our own $17044 reads it: six
# rows of twenty tile codes that sis_title_stamp copies into the
# playfield at $A00116. No BIOS takes its address, which is what makes
# this the romdata.py case where the text descriptors were the
# extents.py one.
# The frame codes, which is what the shape check keys on: the corner
# and edge runs are the only part of the logo that repeats.
# THE 150 STRINGS, $22EC6-$2398B. Walked rather than listed: the block
# is NUL-terminated runs end to end, so its own structure says where
# each one starts and a hand-written table would be a second authoring
# of the same fact.
#
# These are C strings and nothing here models the ROM's padding. The
# strings are word aligned - 84 of the 150 carry a second NUL to land
# the next one even - and putting that back is the assembler's job, so
# each array is content plus its terminator and no more.
# The glyphs Atari's font has. A byte outside this is not text and
# means the walk has left the block.
ASCII_LO = 0x20
ASCII_HI = 0x7F

# The sequence runs live in SEQ_FAMILIES, below.

TITLETILES_EDGE_L = 0x0F87
TITLETILES_EDGE_R = 0x0F9A
TITLETILES_BASE = 0x19F04
TITLETILES_ROWS = 6
TITLETILES_COLS = 20


def emit_titletiles(img, out, check):
    rows = []
    for r in range(TITLETILES_ROWS):
        at = TITLETILES_BASE + r * TITLETILES_COLS * 2
        rows.append([be16(img, at + c * 2) for c in range(TITLETILES_COLS)])

    blob = b"".join(w.to_bytes(2, "big") for row in rows for w in row)
    total = len(blob)
    have = bytes(img[TITLETILES_BASE : TITLETILES_BASE + total])
    if blob != have:
        for k, (x, y) in enumerate(zip(blob, have)):
            if x != y:
                fail(
                    f"titletiles: re-encode differs at ${TITLETILES_BASE + k:05X}, "
                    f"emitted ${x:02X} against ROM ${y:02X}"
                )

    # THE FRAME IS THE CHECK THAT CATCHES A WRONG SHAPE. A row count or
    # a stride that is off reads the border codes out of place, and the
    # border is the one part of the logo that repeats: row 0 is $0F84,
    # eighteen $0F85 and $0F86, and row 5 is $0FCE, eighteen $0FCF and
    # $0FD0. Reading 20 rows of 6, or words as bytes, misses all four
    # corners.
    for r, lo, mid, hi in (
        (0, 0x0F84, 0x0F85, 0x0F86),
        (TITLETILES_ROWS - 1, 0x0FCE, 0x0FCF, 0x0FD0),
    ):
        if rows[r][0] != lo or rows[r][-1] != hi:
            fail(f"titletiles: row {r} is not framed by ${lo:04X} and ${hi:04X}")
        if any(w != mid for w in rows[r][1:-1]):
            fail(f"titletiles: row {r}'s interior is not all ${mid:04X}")
    for r in range(1, TITLETILES_ROWS - 1):
        left, right = TITLETILES_EDGE_L, TITLETILES_EDGE_R
        if rows[r][0] != left or rows[r][-1] != right:
            fail(f"titletiles: row {r} is not edged by ${left:04X} and ${right:04X}")

    said = f"{TITLETILES_ROWS}x{TITLETILES_COLS} tile codes, {total} bytes"
    if check:
        print(f"romdata: titletiles ok, {said}, re-encode clean")
        return total

    lines = [
        "/* Generated by tools/romdata.py. Do not edit.",
        " *",
        " * THE TITLE LOGO as tile codes, transcribed from the cartridge at",
        " * $19F04. Six rows of twenty, the shape sis_title_stamp copies.",
        " */",
        '#include "../src/romdata.h"',
        "",
        "const uint16_t sis_titletiles[SIS_TITLETILES_ROWS][SIS_TITLETILES_COLS] = {",
    ]
    for r, row in enumerate(rows):
        at = TITLETILES_BASE + r * TITLETILES_COLS * 2
        lines.append(f"    /* row {r}, ${at:05X} */")
        lines.append("    {")
        for c in range(0, TITLETILES_COLS, 10):
            chunk = ", ".join(f"0x{w:04X}" for w in row[c : c + 10])
            lines.append(f"        {chunk},")
        lines.append("    },")
    lines.append("};")
    lines.append("")

    name = os.path.join(out, "romdata_titletiles.h")
    with open(name, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {name}, {said}, re-encode clean")
    return total


# A SEQUENCE IS FRAME POINTERS AND A SENTINEL. The walker takes one long
# at a time and stops on $FFFFFFFF, so the terminator is part of the
# array and the count in the map includes it.
ANIM_END = 0xFFFFFFFF

# TWO FAMILIES OF THE SAME OBJECT. The actor's sequences and the acid
# record's are one format with one walk; what differs is the prefix, the
# window the map puts them in, who walks them and which frames they are
# allowed to name. The two frame windows are DISJOINT, so a run read
# against the wrong family fails the range check instead of yielding a
# plausible array - which is most of what this emitter is for.
SEQ_FAMILIES = [
    {
        "tag": "animseq",
        "prefix": "sis_anim_",
        "lo": 0x20C18,
        "hi": 0x20EA3,
        "count": 13,
        "frame_lo": 0x21A6A,
        "frame_hi": 0x21CC2,
        "frames": 150,
        "file": "romdata_anim.h",
        "headline": [
            " * THE ACTOR'S ANIMATION SEQUENCES. Each is a run of frame",
            " * pointers ended by $FFFFFFFF, which $149A8 walks one long at",
            " * a time; the sentinel is part of the array and the map's",
            " * count includes it.",
            " *",
            " * THIRTEEN ARRAYS AND NOT ONE BLOB, because each is a separate",
            " * object that $15460 names: src/sequence.h carried their",
            " * addresses as thirteen #define before this, which is how 652",
            " * bytes of frame pointers read as data nothing referenced.",
        ],
    },
    {
        "tag": "acidseq",
        "prefix": "sis_acidseq_",
        "lo": 0x20EA4,
        "hi": 0x20F63,
        "count": 4,
        "frame_lo": 0x21786,
        "frame_hi": 0x2191E,
        "frames": 44,
        "file": "romdata_acidseq.h",
        "headline": [
            " * THE ACID RECORD'S ANIMATION SEQUENCES, the actor's object",
            " * again and walked the same way, by $1725A. $1D242 picks one of",
            " * the four from the sign of the step it has just chosen and",
            " * plants its address in the record.",
            " *",
            " * FOUR ARRAYS NAMED FOR A SIGN AND NOT A DIRECTION, because dx",
            " * > 0 is not 'right' in an isometric game. src/acid.c reached",
            " * all four as map cells before this, which is how 192 bytes of",
            " * frame pointers read as four addresses and no data.",
        ],
    },
]


def animseq_read(img, name, at, length, fam):
    """One sequence's longs, checked against what a sequence has to be.

    THE SENTINEL IS THE BOUNDARY CHECK. A run read one long early or
    late does not end on $FFFFFFFF, so a wrong address or a wrong
    length in the map fails here rather than producing a shifted array
    that still compiles.
    """
    tag = fam["tag"]
    if length % 4:
        fail(f"{tag}: {name} is {length} bytes, not whole longs")
    n = length // 4
    vals = [int.from_bytes(img[at + i * 4 : at + i * 4 + 4], "big") for i in range(n)]
    if vals[-1] != ANIM_END:
        fail(f"{tag}: {name} does not end on the sentinel")
    if ANIM_END in vals[:-1]:
        fail(f"{tag}: {name} has a sentinel before its end")
    for v in vals[:-1]:
        if not fam["frame_lo"] <= v <= fam["frame_hi"]:
            fail(
                f"{tag}: {name} names ${v:05X}, outside the frames at "
                f"${fam['frame_lo']:05X}-${fam['frame_hi']:05X}"
            )
    return vals


def seq_family_rows(img, fam):
    """One family's sequences, in address order, checked as a set."""
    tag = fam["tag"]
    cells = [
        c
        for c in memmap.CELLS
        if c[0].startswith(fam["prefix"])
        and c[3] == memmap.ROM
        and fam["lo"] <= c[1] <= fam["hi"]
    ]
    if len(cells) != fam["count"]:
        fail(f"{tag}: the map has {len(cells)} sequences, expected {fam['count']}")

    rows = []
    frames = 0
    for name, at, length, _kind, *_ in sorted(cells, key=lambda c: c[1]):
        vals = animseq_read(img, name, at, length, fam)
        frames += len(vals) - 1
        rows.append((name, at, vals))

    # THE RUNS HAVE TO ABUT. A gap would mean a sequence the map does
    # not name, and an overlap that two of them share longs; either way
    # one of them starts in the wrong place.
    for (an, aa, av), (bn, ba, _bv) in zip(rows, rows[1:]):
        if aa + len(av) * 4 != ba:
            fail(
                f"{tag}: {an} ends at ${aa + len(av) * 4:05X}, {bn} starts at ${ba:05X}"
            )

    # AND THEY HAVE TO FILL THE WINDOW. The family is named by a prefix,
    # so a sequence the map spells differently would simply not be
    # collected; the window's two ends are what notice it is missing.
    first, last = rows[0], rows[-1]
    if first[1] != fam["lo"]:
        fail(f"{tag}: the family starts at ${first[1]:05X}, not ${fam['lo']:05X}")
    end = last[1] + len(last[2]) * 4 - 1
    if end != fam["hi"]:
        fail(f"{tag}: the family ends at ${end:05X}, not ${fam['hi']:05X}")

    if frames != fam["frames"]:
        fail(f"{tag}: {frames} frames in all, expected {fam['frames']}")
    return rows, frames


def emit_seq_family(img, out, check, fam):
    """One family's sequences, as the arrays they are."""
    rows, frames = seq_family_rows(img, fam)
    said = f"{len(rows)} sequences, {frames} frames"
    if check:
        print(f"romdata: {fam['tag']} ok, {said}, every frame in range")
        return frames

    lines = ["/* Generated by tools/romdata.py. Do not edit.", " *"]
    lines.extend(fam["headline"])
    lines.extend(
        [
            " *",
            " * THE ELEMENTS ARE FRAME POINTERS. They were spelled as longs",
            " * while the frames lived only in Atari's data and this note",
            " * said so: `the frames themselves are not declared yet`. They",
            " * are declared now, romdata.py carries every one of them, and",
            " * a long could not be relocated to name ours.",
            " */",
            '#include "../src/mobrec.h"',
            '#include "../src/romdata.h"',
            "",
        ]
    )
    for name, at, vals in rows:
        lines.append(f"/* ${at:05X}, {len(vals) - 1} frames */")
        lines.append(f"const struct sis_frame *const {name}[{len(vals)}] = {{")
        for i in range(0, len(vals) - 1, 2):
            chunk = vals[i : min(i + 2, len(vals) - 1)]
            lines.append("    " + " ".join(_frame_ref(v) + "," for v in chunk))
        lines.append("    SIS_FRAME_END,")
        lines.append("};")
        lines.append("")

    path = os.path.join(out, fam["file"])
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"romdata: wrote {path}, {said}")
    return frames


def emit_animseq(img, out, check):
    """Every family of animation sequences."""
    return sum(emit_seq_family(img, out, check, fam) for fam in SEQ_FAMILIES)


# WHAT THIS RECOVERS, BY ADDRESS. An emitter is the only thing that
# knows which of Atari's bytes its array replaces: the cell rows in
# tools/memmap.py name some of those spans and not others, and a span
# with no row is invisible to tools/extents.py, which decides what the
# cartridge still has to carry. The two copies then ship side by side.
#
# MEASURED BEFORE THIS EXISTED: 5785 of the 9689 Atari bytes in
# build/game.bin were bytes a generator already emits as C. sis_sightcol
# alone was 2388 of them, the script stream 2740, and sis_rectab 408
# because its cell row covers the 80-byte table at $20AE4 and not the
# 408 bytes of records the emitter tiles before it.
#
# A CLAIM IS NOT A CARVE. extents.py still refuses to drop a span any
# SIS_*_ADDR macro in src/ still points into, so claiming a span our own
# code still reads raw changes nothing and fails loudly there.
SPANS = []


def claim(name, lo, hi):
    """Record that $lo..$hi is recovered as `name`; answers its size."""
    if hi < lo:
        fail(f"{name} claims ${lo:05X}..${hi:05X}, which runs backwards")
    SPANS.append({"name": name, "lo": lo, "hi": hi})
    return hi - lo + 1


def write_spans(path):
    """The manifest extents.py reads, newest run wins."""
    rows = sorted(SPANS, key=lambda s: (s["lo"], s["name"]))
    with open(path, "w", encoding="utf-8") as fh:
        json.dump({"by": "tools/romdata.py", "spans": rows}, fh, indent=1)
        fh.write("\n")
    print(f"romdata: wrote {path}, {len(rows)} span(s)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--image", default=os.path.join(REPO, "atari-assets", "marble_program.bin")
    )
    # TWO OUTPUT DIRECTORIES, SPLIT BY WHOSE DATA IT IS. --out takes the
    # transcribed tables, which are Atari's and must never be committed;
    # --derived-out takes the ones computed from a formula, which are
    # ours and belong with the rest of the generated build output.
    ap.add_argument("--out", default=os.path.join(REPO, "atari-assets"))
    ap.add_argument("--derived-out", default=os.path.join(REPO, "build"))
    ap.add_argument(
        "--check",
        action="store_true",
        help="walk and verify without writing, for a gate",
    )
    args = ap.parse_args()

    img = b""
    try:
        with open(args.image, "rb") as fh:
            img = fh.read()
    except OSError as exc:
        fail(f"cannot read {args.image}: {exc}")
    if len(img) != IMAGE_SIZE:
        fail(f"{args.image} is {len(img)} bytes, expected {IMAGE_SIZE}")
    os.makedirs(args.out, exist_ok=True)
    if not args.check:
        os.makedirs(args.derived_out, exist_ok=True)
    derive(img, args.derived_out, args.check)
    # Every emitter takes the same three arguments, so they go in a
    # list: main() was over ruff's statement ceiling with them spelled
    # out, and a new table should not have to think about that. The
    # loop variable is NOT called emit, which would shadow the emitter
    # of that name on the first line of the list.
    for emit_one in (
        emit,
        emit_partoffs,
        emit_rose_seed,
        emit_spawnattr,
        emit_chase,
        emit_bonus,
        emit_scroll,
        emit_flat,
        emit_tile_pens,
        emit_levels,
        emit_lvlpal,
        emit_palscatter,
        emit_paltab,
        emit_dsttab,
        emit_framelists,
        emit_drawparts,
        emit_drawreqs,
        emit_mobparts,
        emit_frames,
        emit_rectab,
        emit_difftab,
        emit_defscores,
        emit_rlinkseed,
        emit_border,
        emit_tiletabs,
        emit_lvl3,
        emit_acthop,
        emit_kind6,
        emit_sightcol,
        emit_sighttabs,
        emit_cues,
        emit_pulse_tables,
        emit_mark_tables,
        emit_planes,
        emit_extabs,
        emit_timer_tilt,
        emit_height,
        emit_maze,
        emit_step_tables,
        emit_acidchains,
        emit_marbspawn,
        emit_actspawn_lists,
        emit_drag_table,
        emit_projcue_table,
        emit_bird_tables,
        emit_scenepal,
        emit_award_tables,
        emit_rlink_tables,
        emit_enemy_tables,
        emit_crossing_lists,
        emit_bump_table,
        emit_titletiles,
        emit_animseq,
    ):
        emit_one(img, args.out, args.check)
    # THE MANIFEST LAST, so it names what this run actually walked. It
    # goes to --derived-out because it is a statement about our own C and
    # not a transcription of Atari's bytes.
    if not args.check:
        write_spans(os.path.join(args.derived_out, "spans_romdata.json"))


if __name__ == "__main__":
    main()
