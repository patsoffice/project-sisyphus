// diff_1216a.rhai - pins $1216A, the absolute value on a long that
// $1CD00 measures a fall with. Calls the entry with one longword and
// asserts D0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1216a.rhai \
//     --machine marblemadness <roms>
//
// IT IS PORTED NOW, as sis_labs in src/mathops.c, and these vectors
// run on BOTH legs: Atari's routine and ours must answer the same
// thing. Until that happened this file said "nothing ports this
// routine" and ran whatever --machine bound, which is the stock set,
// so all six vectors asserted Atari against a reading of Atari and
// would have passed whatever a port did.
//
// It also said $1CF54 was the only call site. There are two: $11D92 in
// $11B18 is the other, and substituting the entry is what puts our C
// under that one as well.
//
// $80000000 IS THE CASE THAT MATTERS TO THE CALLER. `neg.l` on it
// wraps to itself, there being no positive 32-bit value for it, so a
// drop of exactly that much comes back NEGATIVE and the comparison
// against $100000 fails: the marble lives. The same shape as $1B5A6
// and for the same reason, which diff_1b5a6 pins separately.
//
// D0 comes back as an unsigned 32-bit value, so the expectations are
// written in that spelling.

import "mach" as h;

fn check(m, label, v, want) {
    let got = h::plant(m, 0x401280, 0x1216A, label, 30, [v]);
    if got != want {
        throw label + ": abs(" + v + ") want " + want + " got " + got;
    }
}

fn leg(ported) {
    let m = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { m.load_elf("build/rom3.elf"); }
    h::arm_trap(m);
    m
}

let names = ["rom", "ours"];
let vectors = 0;
for i in 0..2 {
    let m = leg(i == 1);
    let tag = names[i] + " 1216a-";
    check(m, tag + "neg", 0xFFFFFFFB, 5);
    check(m, tag + "pos", 5, 5);
    check(m, tag + "zero", 0, 0);
    // The threshold the fall is measured against, from either side.
    check(m, tag + "drop", 0xFFE00000, 0x00200000);
    check(m, tag + "rise", 0x00200000, 0x00200000);
    // The wrap, which leaves a long the caller then reads as negative.
    check(m, tag + "wrap", 0x80000000, 0x80000000);
    // $7FFFFFFF, the largest input with a positive answer, and
    // $FFFFFFFF, the smallest magnitude a negative can have. Added
    // with the port: six vectors left the boundary either side of the
    // wrap untested.
    check(m, tag + "max", 0x7FFFFFFF, 0x7FFFFFFF);
    check(m, tag + "min", 0xFFFFFFFF, 1);
    check(m, tag + "wrap+1", 0x80000001, 0x7FFFFFFF);
    vectors += 9;
}

print("1216a ok: " + vectors + " vectors on two legs, including the "
      + "$80000000 wrap");
