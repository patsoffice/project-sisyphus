// diff_1b5b4.rhai - ROM-vs-C differential for the $1B5B4
// negative absolute value, ported as sis_negabs32. Calls the
// entry with one longword and asserts D0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1b5b4.rhai \
//     --machine marblemadness <roms>
//
// The twin of $1B5A6 (see diff_1b5a6.rhai), differing in one
// branch: BLE instead of BGE, so it negates positives and leaves
// zero and negatives alone.
//
// D0 comes back unsigned, so the expectations are written that
// way. $80000000 negates to itself here too, but by the other
// route: it is already negative, so the branch skips the NEG
// rather than wrapping through it.
//
// IT RUNS BOTH LEGS NOW, the routine being ported as sis_negabs32.
// Before that it ran whatever --machine bound, which is the stock
// set, so all six vectors compared Atari's routine with a reading
// of it and would have passed whatever a port did.

import "mach" as h;

fn run_nabs(m, label, v) {
    h::plant(m, 0x401280, 0x1B5B4, label, 30, [v])
}

fn check(m, label, v, want) {
    let got = run_nabs(m, label, v);
    if got != want {
        throw label + ": negabs(" + v + ") want " + want + " got " + got;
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
    let tag = names[i] + " nabs32-";
    check(m, tag + "pos", 5, 0xFFFFFFFB);
    check(m, tag + "neg", 0xFFFFFFFB, 0xFFFFFFFB);
    check(m, tag + "zero", 0, 0);

    // Zero takes the skip branch, which BLE covers and BGE would
    // not: this is the one input that tells the two entries apart.
    check(m, tag + "one", 1, 0xFFFFFFFF);
    check(m, tag + "min", 0x80000000, 0x80000000);
    check(m, tag + "max", 0x7FFFFFFF, 0x80000001);

    // -1, WHICH SEPARATES A `ble` FROM A `blt`: both leave it alone,
    // and a port that negated it would answer 1. Its twin's -1 vector
    // does the same job from the other side.
    check(m, tag + "minus-one", 0xFFFFFFFF, 0xFFFFFFFF);
    vectors += 7;
}

print("1b5b4 ok: " + vectors + " vectors on two legs");
