// diff_286b0.rhai - ROM-vs-C differential for the $286B0 string
// stager. Stages a source string plus the $400410 descriptor and
// its buffer, calls the entry with (srcptr, x, y, attr), then
// asserts the copied string, the staged position pair, and the
// cleared link byte. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_286b0.rhai \
//     --machine marblemadness <roms>
//
// This entry uses descriptor $400410, not the $40041C the
// $28E3C pair shares, and its string buffer is the long at
// $400412: the same descriptor +2 cell again. The first argument
// is a pointer to a cell holding the source address, not the
// source itself.
//
// The copy moves the terminator and is unbounded: the ROM's
// MOVE.B/BNE pair ends on the NUL it just wrote. G1 below pins
// that the byte past the terminator is left alone, which is what
// says the loop stopped rather than ran on.
//
// The blit tail is staged, not modeled, so this asserts the
// descriptor only. See diff_28f62.rhai for that reasoning.

// IT OPENS build/romset-mod. While this row was dormant it ran on the
// stock machine --machine binds, so all four groups below compared
// Atari's $286B0 with itself and would have passed whatever a port did.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const DESC = 0x400410;
const SRCPTR = 0x400940;
const SRC = 0x400950;
const BUF = 0x400980;
const SENT = 0x7E;

fn stage(m, text) {
    h::poke8(m, 0x400410, 0x7E);
    h::poke8(m, 0x400410 + 1, 0x7E);
    h::poke32(m, 0x400410 + 2, 0x400980);
    h::poke8(m, 0x400410 + 6, 0x7E);
    h::poke32(m, 0x400410 + 8, 0x400410);
    h::poke32(m, 0x400940, 0x400950);
    for i in 0..32 {
        h::poke8(m, 0x400950 + i, 0);
        h::poke8(m, 0x400980 + i, 0x7E);
    }
    for i in 0..text.len() {
        h::poke8(m, 0x400950 + i, text[i]);
    }
    h::poke16(m, 0x401F00, 0);
    h::poke16(m, 0x401F3A, 0);
    h::poke16(m, 0x401F42, 0);
}

// `wx` and `wy` are the bytes the position pair narrows to.
fn check(m, label, text, x, y, wx, wy) {
    stage(m, text);
    h::plant(m, 0x401280, 0x286B0, label, 60, [0x400940, x, y, 0x2800]);
    for i in 0..text.len() {
        let got = m.read(0, 0x400980 + i);
        if got != text[i] {
            throw label + ": copied byte " + i + " want " + text[i] +
                " got " + got;
        }
    }
    if m.read(0, 0x400980 + text.len()) != 0 {
        throw label + ": terminator not copied";
    }
    if m.read(0, 0x400980 + text.len() + 1) != 0x7E {
        throw label + ": copied past the terminator";
    }
    if m.read(0, 0x400410) != wx {
        throw label + ": desc x want " + wx + " got " + m.read(0, 0x400410);
    }
    if m.read(0, 0x400410 + 1) != wy {
        throw label + ": desc y want " + wy + " got " +
            m.read(0, 0x400410 + 1);
    }
    if m.read(0, 0x400410 + 6) != 0 {
        throw label + ": desc link byte not cleared";
    }
    if h::rd32(m, 0x400410 + 2) != 0x400980 {
        throw label + ": buffer pointer disturbed";
    }
}

h::arm_trap(m);

// G0: a plain string copies with its terminator.
check(m, "286b0", [0x41, 0x42, 0x43], 5, 9, 5, 9);

// G1: an empty source writes only the terminator, so the byte
// after it keeps the sentinel.
check(m, "286b0-empty", [], 3, 4, 3, 4);

// G2: the position pair narrows to bytes like $255A's does.
check(m, "286b0-wide", [0x5A], 0x11223344, 0x55667788, 0x44, 0x88);

// G3: a high byte in the string is copied unchanged, and a high
// position byte goes through.
check(m, "286b0-high", [0xFF, 0x80, 0x7F], 0xFF, 0x80, 0xFF, 0x80);

print("286b0 ok: copy, empty, narrowing, high bytes");
