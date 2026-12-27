// diff_253bc.rhai - ROM-vs-C differential for the $253BC
// position snapshot, ported as sis_syncpos. Stages a slot, calls
// the entry, then asserts the four fields it derives. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_253bc.rhai \
//     --machine marblemadness <roms>
//
// When the gate byte at +0x36 is clear, the entry takes the two
// position longs at +0x0C and +0x10, shifts each right 19 as a
// signed long, and stores the results as words at +0x32 and
// +0x34; copies the +0x14 long to +0x2A; and copies the class
// byte at +0x1B to +0x1D. A set gate byte returns with nothing
// touched.
//
// The shift is arithmetic and the store is a word, so a negative
// position gives a negative tile index rather than a large
// positive one. Y2 and Y3 pin that.

// IT OPENS build/romset-mod. While this row was dormant it ran on the
// stock machine --machine binds, so every vector below compared Atari's
// $253BC with itself and would have passed whatever a port did.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const SLOT = 0x400900;
const SENT16 = 0x5A5A;
const SENT32 = 0x5A5A5A5A;

fn check(m, label, gate, px, py, z, cls, touched) {
    for i in 0..0x40 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x36, gate);
    h::poke32(m, 0x400900 + 0x0C, px);
    h::poke32(m, 0x400900 + 0x10, py);
    h::poke32(m, 0x400900 + 0x14, z);
    h::poke8(m, 0x400900 + 0x1B, cls);
    h::poke16(m, 0x400900 + 0x32, 0x5A5A);
    h::poke16(m, 0x400900 + 0x34, 0x5A5A);
    h::poke32(m, 0x400900 + 0x2A, 0x5A5A5A5A);
    h::poke8(m, 0x400900 + 0x1D, 0x5A);

    h::plant(m, 0x401280, 0x253BC, label, 30, [0x400900]);

    if !touched {
        if h::rd16(m, 0x400900 + 0x32) != 0x5A5A ||
            h::rd16(m, 0x400900 + 0x34) != 0x5A5A ||
            h::rd32(m, 0x400900 + 0x2A) != 0x5A5A5A5A ||
            m.read(0, 0x400900 + 0x1D) != 0x5A {
            throw label + ": wrote with the gate set";
        }
        return;
    }

    // The ROM's own arithmetic: an arithmetic shift, stored as a
    // word.
    let sx = px;
    if sx > 0x7FFFFFFF { sx -= 0x100000000; }
    let sy = py;
    if sy > 0x7FFFFFFF { sy -= 0x100000000; }
    let wx = (sx >> 19) & 0xFFFF;
    let wy = (sy >> 19) & 0xFFFF;

    if h::rd16(m, 0x400900 + 0x32) != wx {
        throw label + ": +0x32 want " + wx + " got " +
            h::rd16(m, 0x400900 + 0x32);
    }
    if h::rd16(m, 0x400900 + 0x34) != wy {
        throw label + ": +0x34 want " + wy + " got " +
            h::rd16(m, 0x400900 + 0x34);
    }
    if h::rd32(m, 0x400900 + 0x2A) != z {
        throw label + ": +0x2A want " + z + " got " +
            h::rd32(m, 0x400900 + 0x2A);
    }
    if m.read(0, 0x400900 + 0x1D) != cls {
        throw label + ": +0x1D want " + cls + " got " +
            m.read(0, 0x400900 + 0x1D);
    }
}

h::arm_trap(m);

// Y0: the gate clear, a plain position.
check(m, "253bc", 0, 0x00100000, 0x00200000, 0x12345678, 3, true);

// Y1: zero everywhere.
check(m, "253bc-zero", 0, 0, 0, 0, 0, true);

// Y2: negative positions give negative tile words.
check(m, "253bc-neg", 0, 0xFFF00000, 0xFF800000, 0x87654321, 0xFF, true);

// Y3: one shift's worth, to show it is 19 and not 16 or 20.
check(m, "253bc-one", 0, 0x00080000, 0x00180000, 1, 1, true);

// Y4: a set gate byte returns with nothing touched.
check(m, "253bc-gated", 1, 0x00100000, 0x00200000, 0x12345678, 3, false);
check(m, "253bc-gated-ff", 0xFF, 0x00100000, 0x00200000, 0x12345678, 3, false);

print("253bc ok: 6 vectors");
