// diff_28e3c.rhai - ROM-vs-C differential for the $28E3C and
// $28EB2 format-and-blit pair. Stages the descriptor and its
// string, calls each entry with (value, flags, x, y, width,
// attr), then asserts the formatted field, the space terminator,
// and the descriptor the tail staged. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28e3c.rhai \
//     --machine marblemadness <roms>
//
// The pair differs only in its tail: $28E3C ends at $28F62,
// $28EB2 at $28FA0, which in turn differ only in the BIOS
// blitter. See diff_28f62.rhai for that tail and
// diff_bios_3874.rhai for the formatter; this script pins what
// $28E3C adds on top, which is the field address and the
// conditional terminate.
//
// The ROM spells the field address as the long at $40041E. That
// is the +2 string pointer of the $40041C descriptor it blits,
// so the field and the blitted string are one buffer named
// twice, and the fixture stages it once.
//
// The terminate step runs when flags holds 2, compared as a
// word; the formatter sees only the low byte of the same
// argument. W4 below pins that split with $102, which formats
// left-aligned and does not terminate.

import "mach" as h;

const DESC = 0x40041C;
const FIELD = 0x400900;
const SENT = 0x7E;

fn stage(m) {
    h::poke8(m, 0x40041C, 0x7E);
    h::poke8(m, 0x40041C + 1, 0x7E);
    h::poke32(m, 0x40041C + 2, 0x400900);
    h::poke8(m, 0x40041C + 6, 0x7E);
    h::poke32(m, 0x40041C + 8, 0x40041C);
    for i in 0..24 {
        h::poke8(m, 0x400900 + i, 0x7E);
    }
    h::poke16(m, 0x401F00, 0);
    h::poke16(m, 0x401F3A, 0);
    h::poke16(m, 0x401F42, 0);
}

// Call one entry and assert the field bytes, the descriptor
// position pair, and that the string pointer came back intact.
fn check(m, label, entry, value, flags, x, y, width, attr, want) {
    stage(m);
    h::plant(m, 0x401280, entry, label, 60,
             [value, flags, x, y, width, attr]);
    for i in 0..want.len() {
        let got = m.read(0, 0x400900 + i);
        if got != want[i] {
            throw label + ": field byte " + i + " want " + want[i] +
                " got " + got;
        }
    }
    if m.read(0, 0x40041C) != x {
        throw label + ": desc x want " + x + " got " + m.read(0, 0x40041C);
    }
    if m.read(0, 0x40041C + 1) != y {
        throw label + ": desc y want " + y + " got " +
            m.read(0, 0x40041C + 1);
    }
    if m.read(0, 0x40041C + 6) != 0 {
        throw label + ": desc link byte not cleared";
    }
    if h::rd32(m, 0x40041C + 2) != 0x400900 {
        throw label + ": field pointer disturbed";
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $28E3C is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// W0: zero pad through the $28F62 tail. No terminate: flags is 1.
check(m, "28e3c-z", 0x28E3C, 7, 1, 5, 9, 2, 0x2800,
      [0x30, 0x37, 0x00]);

// W1: the same through the $28FA0 tail.
check(m, "28eb2-z", 0x28EB2, 7, 1, 6, 10, 2, 0x3400,
      [0x30, 0x37, 0x00]);

// W2: blank pad holds the leading column and does not terminate,
// so the pad space survives ahead of the digit.
check(m, "28e3c-b", 0x28E3C, 7, 0, 5, 9, 2, 0x2800,
      [0x20, 0x37, 0x00]);

// W3: flags 2 left-aligns and then terminates at the first
// space, so the trailing pad is cut to a NUL.
check(m, "28e3c-l", 0x28E3C, 7, 2, 5, 9, 2, 0x2800,
      [0x37, 0x00]);

// W4: $102 is 2 in its low byte but not 2 as a word, so the
// field is left-aligned and the trailing pad is left standing.
check(m, "28e3c-split", 0x28E3C, 7, 0x102, 5, 9, 2, 0x2800,
      [0x37, 0x20, 0x00]);

// W5: a wider left-aligned field, terminated after two digits.
check(m, "28eb2-wide", 0x28EB2, 12, 2, 5, 9, 4, 0x3400,
      [0x31, 0x32, 0x00]);

// W6: a blank-pad field wide enough for a separator column.
check(m, "28e3c-sep", 0x28E3C, 1234, 0, 5, 9, 4, 0x2800,
      [0x31, 0x2C, 0x32, 0x33, 0x34, 0x00]);

print("28e3c ok: both tails, pad modes, terminate split");
