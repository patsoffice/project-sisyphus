// diff_13334.rhai - ROM-vs-C differential for the $13334
// projection, ported as sis_drive_project. Stages a drive record,
// calls the entry, then asserts the published words, the packed
// +0x4E long and the +0x42 copy. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13334.rhai \
//     --machine marblemadness <roms>
//
// Scope: GROUP R IS THE PROJECTION ALONE, every case setting
// +0x1E outside 1 and 2 and +0x1F outside 3 and 6, so it falls
// straight through. GROUP S IS THE ARMS R DECLINES, which the
// header used to decline on the grounds that asserting them would
// assert the other routines instead. That was right about the
// callees and wrong about the arms:
//
// - a +0x1E of 1 or 2 registers the record in the pair at
//   $400970 and $400974. WHETHER it registers, and whether it
//   then goes on to the projection, is this routine's decision
//   and nothing else's: a 1 stops there and a 2 continues, and a
//   2 outside modes 1 and 2 projects WITHOUT registering.
// - the long AT +0x3E being -1 stops all of it, and only when
//   +0x1E is 1 or 2.
// - a +0x1F of 6 calls $1D06A and a 3 calls $26B66 with a byte
//   from the $1DF18 table. THOSE TWO STAY OUT, and S5 and S6
//   assert only that the position was written anyway, which is
//   the ordering: the tails run after +0x4E, not instead of it.
//   What covers the callees is make check-effects, whose row
//   compares every write below the stack from a planted call.
//
// The packed +0x4E long is the part worth pinning. Its high word
// is the published pair's difference plus $88; its low word is
// the +0x14 word plus the $40097E global plus $54, minus the
// pair's mean, where the mean is an arithmetic shift of the sum
// of the two sign-extended words.

import "mach" as h;

const SLOT = 0x400900;
const G690 = 0x400690;
const G692 = 0x400692;
const G97E = 0x40097E;

fn s16(v) {
    if v > 0x7FFF { return v - 0x10000; }
    v
}

fn check(m, label, px, py, z, chain, g97e) {
    for i in 0..0x60 {
        h::poke8(m, 0x400900 + i, 0);
    }
    // Neither 1 nor 2, so the request arm is skipped.
    h::poke8(m, 0x400900 + 0x1E, 0);
    // Neither 3 nor 6, so neither sub-call runs.
    h::poke8(m, 0x400900 + 0x1F, 0);
    h::poke16(m, 0x400900 + 0x0C, px);
    h::poke16(m, 0x400900 + 0x10, py);
    h::poke16(m, 0x400900 + 0x14, z);
    h::poke32(m, 0x400900 + 0x3E, chain);
    h::poke32(m, 0x400900 + 0x42, 0x5A5A5A5A);
    h::poke16(m, 0x40097E, g97e);

    h::plant(m, 0x401280, 0x13334, label, 60, [0x400900]);

    if h::rd16(m, 0x400690) != px {
        throw label + ": $400690 want " + px + " got " +
            h::rd16(m, 0x400690);
    }
    if h::rd16(m, 0x400692) != py {
        throw label + ": $400692 want " + py + " got " +
            h::rd16(m, 0x400692);
    }

    let hi = (s16(py) - s16(px) + 0x88) & 0xFFFF;
    let mean = (s16(px) + s16(py)) >> 1;
    let lo = (s16(z) + s16(g97e) + 0x54 - mean) & 0xFFFF;
    let want = (hi << 16) | lo;
    let got = h::rd32(m, 0x400900 + 0x4E);
    if got != want {
        throw label + ": +0x4E want " + want + " got " + got;
    }

    if h::rd32(m, 0x400900 + 0x42) != chain {
        throw label + ": +0x42 want " + chain + " got " +
            h::rd32(m, 0x400900 + 0x42);
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $13334 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check
// it never made. See beads project-sisyphus-8mvb.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE LISTS THESE CASES NAME ARE CARRIED, so their addresses come
// from the ELF and not from Atari's ROM.
m.load_elf("build/rom3.elf");

// THE ARMS GROUP R DECLINES. Same staging, but +0x1E, the mode at
// +0x1A and the frame cursor are the inputs rather than fixed, and
// what is asserted is whether the pair at $400970 was written and
// whether the projection ran at all.
//
// `frame` points the cursor somewhere whose first long is not -1;
// `dead` points it at one that is, which is the end marker.
fn arm(m, label, draw_as, mode, cursor, want_reg, want_proj) {
    for i in 0..0x60 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1E, draw_as);
    h::poke8(m, 0x400900 + 0x1A, mode);
    h::poke8(m, 0x400900 + 0x1F, 0);
    h::poke16(m, 0x400900 + 0x0C, 0x40);
    h::poke16(m, 0x400900 + 0x10, 0x60);
    h::poke16(m, 0x400900 + 0x14, 0x10);
    h::poke32(m, 0x400900 + 0x3E, cursor);
    h::poke32(m, 0x400900 + 0x42, 0x5A5A5A5A);
    h::poke32(m, 0x400900 + 0x4E, 0);
    h::poke16(m, 0x40097E, 0);
    h::poke32(m, 0x400970, 0);
    h::poke32(m, 0x400974, 0);
    h::poke16(m, 0x400690, 0);
    h::poke16(m, 0x400692, 0);

    h::plant(m, 0x401280, 0x13334, label, 60, [0x400900]);

    let reg = h::rd32(m, 0x400974);
    if want_reg == 1 {
        if reg != 0x400900 {
            throw label + ": +$400974 want $400900 got " + reg;
        }
        if h::rd32(m, 0x400970) != cursor {
            throw label + ": +$400970 want " + cursor + " got " +
                h::rd32(m, 0x400970);
        }
    } else {
        if reg != 0 {
            throw label + ": registered when it should not, $400974 = " +
                reg;
        }
    }

    let shown = h::rd32(m, 0x400900 + 0x42);
    if want_proj == 1 {
        if shown != cursor {
            throw label + ": +0x42 want " + cursor + " got " + shown;
        }
        if h::rd16(m, 0x400690) != 0x40 {
            throw label + ": the pair was not published, $400690 = " +
                h::rd16(m, 0x400690);
        }
    } else {
        if shown != 0x5A5A5A5A {
            throw label + ": projected when it should not, +0x42 = " +
                shown;
        }
        if h::rd32(m, 0x400900 + 0x4E) != 0 {
            throw label + ": wrote +0x4E when it should not";
        }
    }
}

// A flavor at +0x1F, which only decides which tail runs. What is
// asserted is that the position was written ANYWAY: the tails are
// at $133E8 and $13402, past +0x4E, so a port that returned into
// one of them early would fail here.
fn flavored(m, label, flavor, count, seq, cursor) {
    for i in 0..0x60 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1E, 0);
    h::poke8(m, 0x400900 + 0x1F, flavor);
    h::poke8(m, 0x400900 + 0x25, count);
    h::poke16(m, 0x400900 + 0x0C, 0x40);
    h::poke16(m, 0x400900 + 0x10, 0x60);
    h::poke16(m, 0x400900 + 0x14, 0x10);
    h::poke32(m, 0x400900 + 0x3E, cursor);
    h::poke32(m, 0x400900 + 0x42, 0x5A5A5A5A);
    h::poke32(m, 0x400900 + 0x46, seq);
    h::poke16(m, 0x40097E, 0);

    h::plant(m, 0x401280, 0x13334, label, 60, [0x400900]);

    let want = ((0x60 - 0x40 + 0x88) << 16) | (0x10 + 0x54 - 0x50);
    let got = h::rd32(m, 0x400900 + 0x4E);
    if got != want {
        throw label + ": +0x4E want " + want + " got " + got;
    }
    if h::rd32(m, 0x400900 + 0x42) != cursor {
        throw label + ": +0x42 want " + cursor + " got " +
            h::rd32(m, 0x400900 + 0x42);
    }
}

h::arm_trap(m);

// R0: a plain publish.
check(m, "13334", 0x40, 0x60, 0x10, 0x11223344, 0x40);

// R1: zero everywhere, so the constants stand alone.
check(m, "13334-zero", 0, 0, 0, 0, 0);

// R2: a negative pair, where the difference and the mean both
// go through the sign.
check(m, "13334-neg", 0xFFC0, 0xFFE0, 0, 0x55667788, 0);

// R3: the mean's shift is arithmetic, so an odd negative sum
// rounds towards minus infinity rather than zero.
check(m, "13334-odd", 0xFFFF, 0, 0, 0, 0);

// R4: the $40097E global lands in the low word.
check(m, "13334-g97e", 0x40, 0x60, 0, 0, 0x100);

// R5: a negative +0x14 word, read signed.
check(m, "13334-negz", 0x40, 0x60, 0xFF00, 0, 0);

// S1: A draw_as OF 1 REGISTERS AND STOPS, which is the whole of
// what it does. $2000C is a ROM address whose first long is not
// -1, so the end-marker arm is not the one taken.
arm(m, "13334-draw1", 1, 0, 0x2000C, 1, 0);

// S2: A draw_as OF 2 IN MODE 1 AND MODE 2 REGISTERS AND GOES ON.
arm(m, "13334-draw2-m1", 2, 1, 0x2000C, 1, 1);
arm(m, "13334-draw2-m2", 2, 2, 0x2000C, 1, 1);

// S3: AND IN ANY OTHER MODE IT PROJECTS WITHOUT REGISTERING, which
// is the arm $1337C's branch reaches past the pair. A port that
// registered unconditionally passes S2 and fails here.
arm(m, "13334-draw2-m0", 2, 0, 0x2000C, 0, 1);
arm(m, "13334-draw2-m3", 2, 3, 0x2000C, 0, 1);
arm(m, "13334-draw2-mff", 2, 0xFF, 0x2000C, 0, 1);

// S4: THE END MARKER STOPS BOTH HALVES, and only for a 1 or a 2.
// $20BB0 is four bytes of $FF in the cartridge; a cursor pointing
// there reads -1 as its first long.
h::poke32(m, 0x401300, 0xFFFFFFFF);
arm(m, "13334-dead1", 1, 1, 0x401300, 0, 0);
arm(m, "13334-dead2", 2, 1, 0x401300, 0, 0);
// AND A draw_as OF 0 NEVER LOOKS, so the same cursor projects.
arm(m, "13334-dead0", 0, 1, 0x401300, 0, 1);

// S5: FLAVOR 6 STILL PROJECTS. Its tail hands +0x25 to $1D06A,
// which writes a palette; what this asserts is that +0x4E and
// +0x42 were written first, the count being varied so the tail
// runs with something to do.
flavored(m, "13334-f6-0", 6, 0, 0, 0x2000C);
flavored(m, "13334-f6-9", 6, 9, 0, 0x2000C);
flavored(m, "13334-f6-ff", 6, 0xFF, 0, 0x2000C);

// S6: AND SO DOES FLAVOR 3, whose tail indexes the $1DF18 table
// from the cursor's distance over eight and pushes it to $26B66.
// Both sequences: an ordinary one, and $21192, which biases the
// index by seven and reaches the table's second half.
flavored(m, "13334-f3-0", 3, 0, 0x2000C, 0x2000C);
flavored(m, "13334-f3-8", 3, 0, 0x2000C, 0x20014);
flavored(m, "13334-f3-id0", 3, 0, m.address(0, "sis_drawreq_21192"), m.address(0, "sis_drawreq_21192"));
flavored(m, "13334-f3-id8", 3, 0, m.address(0, "sis_drawreq_21192"), m.address(0, "sis_drawreq_21192") + 0x8);

print("13334 ok: 6 projection vectors, 9 arm vectors and 7 flavored");
