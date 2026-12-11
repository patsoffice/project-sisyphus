// diff_19976.rhai - ROM-vs-C differential for the $19976
// velocity step, ported as sis_stepvel. Stages a slot's index
// and subtype bytes plus its two position longs, calls the
// entry, then asserts the positions and the two velocity longs.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_19976.rhai \
//     --machine marblemadness <roms>
//
// The index byte at +0x26 picks a word from each of the live ROM
// tables at $244B6 and $244D6. Each word times $100 is added to
// the position long at +0x0C or +0x10, and the same two
// products, shifted right two when the subtype at +0x25 is 7,
// become the velocity longs at +0 and +4.
//
// Both tables are read live, so the expectations come from
// whatever the ROM holds. Sixteen words each, which is the index
// range the cases below walk.
//
// The shift is arithmetic and applies to the velocities only,
// never to what was added to the positions: $199A0 shifts after
// the adds. The subtype cases pin that ordering.

import "mach" as h;

const SLOT = 0x400900;
const T1 = 0x244B6;
const T2 = 0x244D6;

fn check(m, label, idx, sub, px, py) {
    for i in 0..0x40 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x26, idx);
    h::poke8(m, 0x400900 + 0x25, sub);
    h::poke32(m, 0x400900 + 0x0C, px);
    h::poke32(m, 0x400900 + 0x10, py);

    // The words the tables hold for this index, sign-extended.
    let w2 = h::rd16(m, 0x244B6 + idx * 2);
    let w1 = h::rd16(m, 0x244D6 + idx * 2);
    if w2 > 0x7FFF { w2 -= 0x10000; }
    if w1 > 0x7FFF { w1 -= 0x10000; }
    let i2 = w2 * 0x100;
    let i1 = w1 * 0x100;

    h::plant(m, 0x401280, 0x19976, label, 30, [0x400900]);

    let wx = (px + i2) & 0xFFFFFFFF;
    let wy = (py + i1) & 0xFFFFFFFF;
    if h::rd32(m, 0x400900 + 0x0C) != wx {
        throw label + ": +0x0C want " + wx + " got " +
            h::rd32(m, 0x400900 + 0x0C);
    }
    if h::rd32(m, 0x400900 + 0x10) != wy {
        throw label + ": +0x10 want " + wy + " got " +
            h::rd32(m, 0x400900 + 0x10);
    }

    let v2 = if sub == 7 { i2 >> 2 } else { i2 };
    let v1 = if sub == 7 { i1 >> 2 } else { i1 };
    if h::rd32(m, 0x400900) != (v2 & 0xFFFFFFFF) {
        throw label + ": +0 want " + (v2 & 0xFFFFFFFF) + " got " +
            h::rd32(m, 0x400900);
    }
    if h::rd32(m, 0x400900 + 4) != (v1 & 0xFFFFFFFF) {
        throw label + ": +4 want " + (v1 & 0xFFFFFFFF) + " got " +
            h::rd32(m, 0x400900 + 4);
    }
}

h::arm_trap(m);

// S0: every index in the tables, at subtype 0.
for i in 0..16 {
    check(m, "19976-idx", i, 0, 0, 0);
}

// S1: the same indices at subtype 7, where the velocities shift
// right two but the position adds do not.
for i in 0..16 {
    check(m, "19976-sub7", i, 7, 0, 0);
}

// S2: non-zero starting positions, to show the adds accumulate
// rather than overwrite.
check(m, "19976-accum", 3, 0, 0x00123456, 0x00654321);
check(m, "19976-accum7", 3, 7, 0x00123456, 0x00654321);

// S3: a negative starting position, so the add carries through
// the sign.
check(m, "19976-negpos", 5, 0, 0xFFF00000, 0xFFE00000);

// S4: a subtype that is not 7 leaves the velocities unshifted,
// so the test is an equality and not a range.
check(m, "19976-sub6", 5, 6, 0, 0);
check(m, "19976-sub8", 5, 8, 0, 0);

print("19976 ok: 16 indices both subtypes, plus 5 vectors");
