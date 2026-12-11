// diff_13334.rhai - ROM-vs-C differential for the $13334
// publish-request driver, ported as sis_pubreq. Stages a slot,
// calls the entry, then asserts the published words, the packed
// +0x4E long and the +0x42 copy. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13334.rhai \
//     --machine marblemadness <roms>
//
// Scope: the publish path. The entry has three other arms that
// hand off elsewhere, and asserting them here would assert those
// routines instead:
//
// - a +0x1E of 1 or 2 stages an upload request at $400970 and
//   $400974, which is $1344C's input (diff_1344c.rhai)
// - a +0x1F of 6 calls $1D06A
// - a +0x1F of 3 calls $26B66 (diff_26b66.rhai) with a byte from
//   the $1DF18 table
//
// So every case below sets +0x1E outside 1 and 2, which falls
// straight through to the publish, and +0x1F outside 3 and 6.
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

print("13334 ok: 6 vectors");
