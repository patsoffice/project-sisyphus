// diff_28f62.rhai - ROM-vs-C differential for the $28F62 and
// $28FA0 descriptor-and-blit pair. Stages the $40041C descriptor,
// calls each entry with (x, y, attr), then asserts the two
// position bytes, the cleared +6 link byte, and that neither
// entry disturbed the rest of the descriptor. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28f62.rhai \
//     --machine marblemadness <roms>
//
// The pair differs only in its tail: $28F62 ends at the BIOS word
// blitter $2572, $28FA0 at the glyph blitter $3520. Both tails
// paint video RAM at $A03000 out of BIOS ROM tables and BIOS RAM,
// none of which is cartridge state, so src/bios.c stages the
// request instead of modeling it and this script asserts the
// descriptor only. What the blitter does with the descriptor
// belongs to the board.
//
// The blit still has to return clean, so the fixture points the
// descriptor's +2 string pointer at a NUL (the blit loop then
// walks nothing), links +8 back to the descriptor, and zeroes the
// three BIOS cells $401F00, $401F3A and $401F42 the tails read.
// Those three sit above the cartridge's 8 KB work RAM.
//
// The ROM passes all three arguments as longs and uses their low
// words, and $255A narrows the position pair again to bytes. The
// wide cases below pin both narrowings.

import "mach" as h;

const DESC = 0x40041C;
const STR = 0x400900;

// Stage the descriptor and the BIOS cells, leaving a sentinel in
// the descriptor bytes the call must not touch.
fn stage(m) {
    h::poke8(m, 0x40041C, 0x7E);
    h::poke8(m, 0x40041C + 1, 0x7E);
    h::poke32(m, 0x40041C + 2, 0x400900);
    h::poke8(m, 0x40041C + 6, 0x7E);
    h::poke8(m, 0x40041C + 7, 0x7E);
    h::poke32(m, 0x40041C + 8, 0x40041C);
    h::poke8(m, 0x400900, 0);
    h::poke16(m, 0x401F00, 0);
    h::poke16(m, 0x401F3A, 0);
    h::poke16(m, 0x401F42, 0);
}

fn check(m, label, entry, x, y, attr, wx, wy) {
    stage(m);
    h::plant(m, 0x401280, entry, label, 60, [x, y, attr]);
    if m.read(0, 0x40041C) != wx {
        throw label + ": +0 want " + wx + " got " + m.read(0, 0x40041C);
    }
    if m.read(0, 0x40041C + 1) != wy {
        throw label + ": +1 want " + wy + " got " +
            m.read(0, 0x40041C + 1);
    }
    if m.read(0, 0x40041C + 6) != 0 {
        throw label + ": +6 link byte not cleared";
    }
    if h::rd32(m, 0x40041C + 2) != 0x400900 {
        throw label + ": +2 string pointer disturbed";
    }
    if m.read(0, 0x40041C + 7) != 0x7E {
        throw label + ": wrote +7 past the cleared link byte";
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $28F62 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// W0: the word blitter tail takes the pair straight through.
check(m, "28f62", 0x28F62, 5, 7, 0x2800, 5, 7);

// W1: the glyph blitter tail stages the same way.
check(m, "28fa0", 0x28FA0, 9, 11, 0x3400, 9, 11);

// W2: a long argument survives only as its low byte in the
// descriptor, through the word-to-byte narrowing in $255A.
check(m, "28f62wide", 0x28F62, 0x11223344, 0x55667788, 0x2800, 0x44, 0x88);
check(m, "28fa0wide", 0x28FA0, 0x11223344, 0x55667788, 0x3400, 0x44, 0x88);

// W3: the top bit of each byte goes through unchanged.
check(m, "28f62high", 0x28F62, 0xFF, 0x80, 0x2800, 0xFF, 0x80);

print("28f62 ok: both tails, narrowing, high bytes");
