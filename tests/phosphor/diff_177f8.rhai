// diff_177f8.rhai - ROM-vs-C differential for $177F8, the
// ground probe, ported as sis_177f8. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_177f8.rhai \
//     --machine marblemadness <roms>
//
// Three longs in, a signed word out: the height of the ground
// under one lane at one row, probed in one of four directions,
// or 0 for no ground at all.
//
// THE ROUTE TO THE TILE RUNS THROUGH THE SCREEN. The lane picks
// a column word in the table at $1EB3A, the row picks a byte
// offset in the one at $1ED0A and a shift count $2C past it,
// and the long read from that spot in the playfield at $A00000,
// shifted and masked to $7FE, indexes the tile map at $40065A.
// Nothing about that is recoverable from the tile map alone.
//
// THE ROW INDEX GAINS $16 ON AN ODD LANE, which is the whole
// reason the lane byte is masked to even for the column: the
// two halves of a lane pair share a column and differ by that
// $16. J7 pins it by leaving the even lane's spot pointing at
// an empty tile.
//
// $400988 IS ONE CELL READ TWICE: the long biases the direction
// index and its own low word biases the row. J8 sets it to 2
// and takes both at once.
//
// THE TILE WORD IS A DECISION TREE. Bits $F000 set take the
// mask at $24176 for this direction: a hit answers the tile's
// own low seven bits less $40, a miss looks the drop up in the
// table at $1ED62 and subtracts it, with $1000 there meaning no
// ground. Bits $F000 clear and bit $800 set REDIRECT through
// $40076E and start the tree over. Clear and clear reads two
// height bytes through the direction's long pair at $2417E and
// keeps the LARGER, less $80.
//
// Every answer that is not 0 gains the lane's own word from the
// table at $400478, so a port that drops it is wrong by a
// constant on every path but the empty ones.

import "mach" as h;

const DESC = 0x401700;
const HB = 0x401600;
const MAP = 0x401800;
const LANE = 0x400478;
const REDIR = 0x40076E;
const BIAS = 0x400988;
const VRAM = 0xA00000;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// The screen spot one lane and row index reads: the column word
// for the lane with bit 0 cleared, plus the row byte less 2,
// and the shift count that goes with that row. `idx` is the
// index the routine derives, half the biased row plus 2, not
// the row argument itself.
fn spot(m, lane, idx) {
    let col = h::rd16(m, m.address(0, "sis_pf_rowbase") + (lane & 0xFE));
    let r = idx;

    if lane % 2 == 1 { r += 0x16; }
    [0xA00000 + col + m.read(0, m.address(0, "sis_pf_extract") + r) - 2,
     m.read(0, m.address(0, "sis_pf_extract") + 0x2C + r)]
}

fn stage(m, count) {
    h::budget(m, 0);
    for k in 0..0x40 {
        h::poke8(m, 0x401600 + k, 0);
    }
    h::poke32(m, 0x400474, 0x401700);
    h::poke16(m, 0x401700 + 0x18, count);
    h::poke32(m, 0x401700, 0x401600);
    h::poke32(m, 0x400988, 0);
    h::poke32(m, 0x40065A, 0x401800);
    h::poke16(m, 0x400478, 0x1000);
    h::poke16(m, 0x400478 + 2, 0x2000);
    h::poke16(m, 0x401800 + 0x100, 0);
    h::poke32(m, 0xA00000 + 0x4E, 0);
}

fn probe(m, lane, row, dir, label) {
    h::plant(m, 0x401280, 0x177F8, label, 200000, [lane, row, dir]) & 0xFFFF
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $177F8 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// The playfield has to be writable for any of this to mean
// anything: a refused write would leave every spot reading 0
// and most of these vectors passing for the wrong reason.
h::poke32(m, VRAM + 0x4E, 0x5A5A5A5A);
want(h::rd32(m, VRAM + 0x4E), 0x5A5A5A5A, "the playfield takes a write");

// J0: a lane at or past the descriptor's +0x18 count answers 0
// before anything is read.
stage(m, 0);
let s0 = spot(m, 0, 2);
h::poke32(m, s0[0], 0x100 << s0[1]);
h::poke16(m, MAP + 0x100, 0x0020);
h::poke8(m, HB + 0x20, 0x90);
h::poke8(m, HB + 0x21, 0x95);
want(probe(m, 0, 0, 0, "j0"), 0, "j0 a lane past the count answers 0");
vectors += 1;
print("j0 ok");

// J1: in range, and the plain tile path. The two height bytes
// come from the direction's long pair and the LARGER wins:
// $95 less $80 is $15, plus the lane word $1000.
stage(m, 8);
let s1 = spot(m, 0, 2);
h::poke32(m, s1[0], 0x100 << s1[1]);
h::poke16(m, MAP + 0x100, 0x0020);
h::poke8(m, HB + 0x20, 0x90);
h::poke8(m, HB + 0x21, 0x95);
want(probe(m, 0, 0, 0, "j1"), 0x1015, "j1 the larger height byte wins");
vectors += 1;
print("j1 ok");

// J2: an empty tile word answers 0, lane word and all.
h::poke16(m, MAP + 0x100, 0);
want(probe(m, 0, 0, 0, "j2"), 0, "j2 an empty tile answers 0");
vectors += 1;
print("j2 ok");

// J3: a tile whose two height bytes are both 0 answers 0 too,
// which is a different test from J2 and a different exit.
h::poke16(m, MAP + 0x100, 0x0020);
h::poke8(m, HB + 0x20, 0);
h::poke8(m, HB + 0x21, 0);
want(probe(m, 0, 0, 0, "j3"), 0, "j3 a zero height answers 0");
vectors += 1;
print("j3 ok");

// J4: bit $800 redirects through $40076E and the tree starts
// over on the word found there. A port that skipped the
// redirect would index the height block by $900 instead.
stage(m, 8);
let s4 = spot(m, 0, 2);
h::poke32(m, s4[0], 0x100 << s4[1]);
h::poke16(m, MAP + 0x100, 0x0900);
h::poke16(m, REDIR + 0x100, 0x0020);
h::poke8(m, HB + 0x20, 0x90);
h::poke8(m, HB + 0x21, 0x95);
want(probe(m, 0, 0, 0, "j4"), 0x1015, "j4 bit $800 redirects and retries");
vectors += 1;
print("j4 ok");

// J5: $F000 bits that the direction's mask hits answer from the
// tile's own low seven bits: $45 less $40 is 5, plus $1000. The
// masks are $3000, $6000, $9000 and $C000 and they OVERLAP, so
// a $1000 tile hits direction 0 and misses direction 1 while a
// $3000 one hits both.
stage(m, 8);
let s5 = spot(m, 0, 2);
h::poke32(m, s5[0], 0x100 << s5[1]);
h::poke16(m, MAP + 0x100, 0x1045);
want(probe(m, 0, 0, 0, "j5"), 0x1005, "j5 a mask hit uses the low bits");
h::poke16(m, MAP + 0x100, 0x3045);
want(probe(m, 0, 0, 1, "j5b"), 0x1005, "j5 and $3000 hits direction 1 too");
vectors += 1;
print("j5 ok");

// J6: a miss drops by the table at $1ED62, indexed by bits 7
// through 11 shifted right SIX, which lands on a word: $10C5
// indexes entry 1, holding 2, so $45 less $40 less 2 is 3.
h::poke16(m, MAP + 0x100, 0x10C5);
want(probe(m, 0, 0, 1, "j6"), 0x1003, "j6 a mask miss drops by the table");
// And the table's last entry is $1000, which means no ground at
// all: bits 7 through 11 all set index it.
h::poke16(m, MAP + 0x100, 0x1FC5);
want(probe(m, 0, 0, 1, "j6b"), 0, "j6 a drop of $1000 answers 0");
vectors += 1;
print("j6 ok");

// J7: an odd lane shares the even lane's column but reads $16
// further down the row table, and takes its own lane word. The
// even lane's spot is left pointing at an empty tile, so a port
// without the $16 answers 0 here.
stage(m, 8);
let s7 = spot(m, 1, 2);
h::poke32(m, s7[0], 0x100 << s7[1]);
h::poke16(m, MAP + 0x100, 0x0020);
h::poke8(m, HB + 0x20, 0x90);
h::poke8(m, HB + 0x21, 0x95);
want(probe(m, 1, 0, 0, "j7"), 0x2015, "j7 an odd lane shifts the row by $16");
vectors += 1;
print("j7 ok");

// J8: $400988 is read as a long for the direction and as its
// own low word for the row. A 2 there turns direction 0 into
// direction 2, whose pair is +0 and +3, and row 0 into row 3.
stage(m, 8);
h::poke32(m, BIAS, 2);
let s8 = spot(m, 0, 3);
h::poke32(m, s8[0], 0x100 << s8[1]);
h::poke16(m, MAP + 0x100, 0x0020);
h::poke8(m, HB + 0x20, 0x90);
h::poke8(m, HB + 0x21, 0x95);
h::poke8(m, HB + 0x23, 0xA0);
want(probe(m, 0, 0, 0, "j8"), 0x1020, "j8 one cell biases both the row and the direction");
vectors += 1;
print("j8 ok");

print("diff_177f8: " + vectors + " vectors ok");
