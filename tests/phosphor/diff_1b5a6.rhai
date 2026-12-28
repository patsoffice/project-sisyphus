// diff_1b5a6.rhai - ROM-vs-C differential for the $1B5A6
// absolute value, ported as sis_abs32. Calls the entry with one
// longword and asserts D0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1b5a6.rhai \
//     --machine marblemadness <roms>
//
// The entry is six instructions: take the long at 4(SP), test it,
// NEG.L it when negative, and a `nop` the compiler left padding the
// branch. The first three cases mirror what was once
// tests/test_slots.c's abs32 vectors.
//
// IT RUNS BOTH LEGS NOW. The file used to run whatever --machine
// bound, which is the stock set, so every vector compared Atari's
// routine with a reading of Atari's routine and would have passed
// whatever a port did.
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
    let tag = names[i] + " abs32-";
    check(m, tag + "neg", 0xFFFFFFFB, 5);
    check(m, tag + "pos", 5, 5);
    check(m, tag + "zero", 0, 0);

    // The most negative long negates to itself.
    check(m, tag + "wrap", 0x80000000, 0x80000000);

    // One either side of the wrap, to show it is only the extreme.
    check(m, tag + "near", 0x80000001, 0x7FFFFFFF);
    check(m, tag + "max", 0x7FFFFFFF, 0x7FFFFFFF);

    // $1B5A6 TESTS WITH `bge` WHERE $1216A USES `bpl`, so -1 is the
    // vector that would separate them if either were read as the
    // other: both answer 1, and a port written with `bgt` answers -1.
    check(m, tag + "minus-one", 0xFFFFFFFF, 1);
    vectors += 7;
}

print("1b5a6 ok: " + vectors + " vectors on two legs");
