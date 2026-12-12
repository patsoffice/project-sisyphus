// diff_1abd4.rhai - ROM-vs-C differential for $1ABD4, the table
// search the terrain chain uses.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1abd4.rhai \
//     --machine marblemadness <roms>
//
// A binary search over a word table whose base and end come from
// the longs at $40065A and $40065E. The cursor starts at the base
// with a step of 1024 BYTES, moves a whole step toward the key,
// clamps to the two bounds, halves the step, and repeats. On an
// exact match it answers (cursor - base) / 2 - the word index.
//
// The comparison is "cmp.w (a2),d1" with a BCC, so it is UNSIGNED
// and the table has to be sorted that way.
//
// IT DOES NOT TERMINATE WHEN THE KEY IS ABSENT. The step halves
// 1024, 512, ... 2, 1, 0, and once it reaches zero the cursor
// stops moving while the loop keeps comparing the same cell. There
// is no miss path and no bound on the iterations. Every vector
// below therefore searches for a key that IS present, which is
// also the only thing the ROM's own caller does - $1AA38 derives
// its key from a table lookup that has already matched.
//
// The argument is read as a LONG at sp+4 but only its low word
// ever reaches the comparison, so a key with rubbish in its high
// half finds the same entry. That is a vector too.

import "mach" as h;

const BASE = 0x40065A;
const END = 0x40065E;
const TAB = 0x400C00;
const N = 512;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// A sorted table of N words, entry i holding i.
fn stage(m, n) {
    h::budget(m, 1);
    h::arm_trap(m);
    for i in 0..n {
        h::poke16(m, 0x400C00 + i * 2, i);
    }
    h::poke32(m, 0x40065A, 0x400C00);
    h::poke32(m, 0x40065E, 0x400C00 + (n - 1) * 2);
}

fn find(m, key) {
    h::plant(m, 0x401280, 0x1ABD4, "1abd4", 30, [key])
}

// The first entry, the last, and several in between.
stage(m, N);
want(find(m, 0), 0, "1abd4 finds the first entry");
vectors += 1;

stage(m, N);
want(find(m, N - 1), N - 1, "1abd4 finds the last entry");
vectors += 1;

stage(m, N);
want(find(m, 100), 100, "1abd4 finds an entry in the middle");
vectors += 1;

stage(m, N);
want(find(m, 1), 1, "1abd4 finds the second entry");
vectors += 1;

stage(m, N);
want(find(m, N - 2), N - 2, "1abd4 finds the one before last");
vectors += 1;

stage(m, N);
want(find(m, 256), 256, "1abd4 finds the halfway entry");
vectors += 1;

// The answer is a word INDEX, not a byte offset: the routine
// halves the difference before returning. Entry 100 sits 200 bytes
// in and still answers 100.
stage(m, N);
want(find(m, 300), 300, "1abd4 answers an index, not a byte offset");
vectors += 1;

// Only the low word of the argument is compared, so a key with a
// dirty high half finds the same entry.
stage(m, N);
want(find(m, 0x12340064), 100, "1abd4 ignores the high half of the key");
vectors += 1;

// A table that is not a power of two still works - the clamping is
// what keeps the cursor inside it.
stage(m, 300);
want(find(m, 299), 299, "1abd4 finds the last entry of an odd-sized table");
vectors += 1;

stage(m, 300);
want(find(m, 7), 7, "1abd4 finds a low entry of an odd-sized table");
vectors += 1;

// A table of values that are not their own index, to show the
// answer is the position and not the value.
h::budget(m, 1);
h::arm_trap(m);
for i in 0..64 {
    h::poke16(m, 0x400C00 + i * 2, 1000 + i * 3);
}
h::poke32(m, 0x40065A, 0x400C00);
h::poke32(m, 0x40065E, 0x400C00 + 63 * 2);
want(h::plant(m, 0x401280, 0x1ABD4, "1abd4 spaced", 30, [1000 + 20 * 3]),
     20, "1abd4 answers the position, not the value");
vectors += 1;

print("diff_1abd4 ok: " + vectors + " vectors");
