// diff_1b5a6.rhai - ROM-vs-C differential for the $1B5A6
// absolute value, ported as sis_abs32. Calls the entry with one
// longword and asserts D0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1b5a6.rhai \
//     --machine marblemadness <roms>
//
// The entry is four instructions: take the long at 4(SP), test
// it, and NEG.L it when negative. The first three cases mirror
// tests/test_slots.c's abs32 vectors.
//
// The last cases are the ones the host test does not reach:
// NEG.L on $80000000 wraps to itself, since there is no positive
// 32-bit value for it. sis_abs32's doc comment names that wrap,
// so this pins it against the board rather than the comment.
//
// D0 comes back as an unsigned 32-bit value, so the expectations
// are written in that spelling: $80000000 rather than its signed
// name. sis_abs32 returns the same bits as an int32_t.

import "mach" as h;

fn run_abs(m, label, v) {
    h::plant(m, 0x401280, 0x1B5A6, label, 30, [v])
}

fn check(m, label, v, want) {
    let got = run_abs(m, label, v);
    if got != want {
        throw label + ": abs(" + v + ") want " + want + " got " + got;
    }
}

h::arm_trap(m);

check(m, "abs32-neg", 0xFFFFFFFB, 5);
check(m, "abs32-pos", 5, 5);
check(m, "abs32-zero", 0, 0);

// The most negative long negates to itself.
check(m, "abs32-wrap", 0x80000000, 0x80000000);

// One either side of the wrap, to show it is only the extreme.
check(m, "abs32-near", 0x80000001, 0x7FFFFFFF);

print("1b5a6 ok: 5 vectors");
