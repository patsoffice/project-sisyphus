// diff_1a80a.rhai - ROM-vs-C differential for the $1A80A extent
// compare, ported as sis_overlap. Stages two records' extent
// shorts, calls the entry, then asserts the answer. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a80a.rhai \
//     --machine marblemadness <roms>
//
// The nine cases mirror tests/test_overlap.c byte for byte, in
// its order, so the two legs pin the same vectors.
//
// The entry takes two record pointers and reads six shorts from
// each at +2: [x0, y0, z0, x1, y1, z1]. It answers 0 when the
// first box is strictly before the second and 1 otherwise, which
// $1A7A8 turns into its swap decision (see diff_1a7a8.rhai).
//
// $1A8C8 sign-extends byte to word to long after the false path
// clears only D0b, so the answer is a clean 0 or 1 in the whole
// register.

import "mach" as h;

const A = 0x400900;
const B = 0x400940;

fn put(m, rec, v) {
    for i in 0..6 {
        h::poke16(m, rec + 2 + i * 2, v[i]);
    }
}

fn check(m, label, a, b, want) {
    put(m, 0x400900, a);
    put(m, 0x400940, b);
    let got = h::plant(m, 0x401280, 0x1A80A, label, 30, [0x400900, 0x400940]);
    if got != want {
        throw label + ": want " + want + " got " + got;
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1A80A is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

let same = [0, 0, 0, 10, 10, 10];
let box_a = [0, 0, 0, 4, 4, 4];
let box_b = [5, 0, 0, 9, 4, 4];
let touch_a = [0, 0, 0, 5, 5, 5];
let touch_b = [5, 0, 0, 9, 5, 5];
let ysep_a = [0, 0, 0, 9, 4, 4];
let ysep_b = [0, 5, 0, 9, 9, 4];
let zsep_a = [0, 0, 0, 9, 9, 4];
let zsep_b = [0, 0, 5, 9, 9, 9];
let zover_a = [0, 0, 0, 9, 9, 9];
let zover_b = [0, 0, 5, 9, 9, 12];
let lo = [0, 0, 0, 1, 1, 1];
let hi = [10, 10, 10, 11, 11, 11];

check(m, "same", same, same, 1);
check(m, "before", box_a, box_b, 0);
check(m, "after", box_b, box_a, 1);
check(m, "touch", touch_a, touch_b, 0);
check(m, "ysep", ysep_a, ysep_b, 0);
check(m, "zsep", zsep_a, zsep_b, 0);
check(m, "zover", zover_a, zover_b, 1);
check(m, "disjab", lo, hi, 0);
check(m, "disjba", hi, lo, 1);

print("1a80a ok: 9 vectors");
