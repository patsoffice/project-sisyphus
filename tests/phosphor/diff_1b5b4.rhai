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

h::arm_trap(m);

check(m, "nabs32-pos", 5, 0xFFFFFFFB);
check(m, "nabs32-neg", 0xFFFFFFFB, 0xFFFFFFFB);
check(m, "nabs32-zero", 0, 0);

// Zero takes the skip branch, which BLE covers and BGE would
// not: this is the one input that tells the two entries apart.
check(m, "nabs32-one", 1, 0xFFFFFFFF);
check(m, "nabs32-min", 0x80000000, 0x80000000);
check(m, "nabs32-max", 0x7FFFFFFF, 0x80000001);

print("1b5b4 ok: 6 vectors");
