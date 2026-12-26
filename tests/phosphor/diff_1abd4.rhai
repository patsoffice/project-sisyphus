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

// OUR IMAGE AND NOT THE STOCK ONE: $1ABD4 is substituted, so without
// this the eleven vectors below would be Atari's code agreeing with
// itself. It was dormant until the port landed and did exactly that.
let m = open_lenient("marblemadness", "build/romset-mod");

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

// ---------------------------------------------------------------
// WHAT THE ELEVEN VECTORS ABOVE DO NOT REACH. Measured by breaking
// the port nine ways once it was substituted: four passed. Every
// table above holds small ascending values and starts at its own
// minimum, which leaves the sort order, the initial step and the low
// clamp all unchecked. These are those three.
// ---------------------------------------------------------------

// A: THE COMPARISON IS UNSIGNED, and nothing above tests it because
// no staged value reaches $8000. $1ABF0 is `bcc`, so an entry of
// $8004 orders ABOVE one of $7FFC; read as signed it orders below,
// and the search walks the wrong way. A signed compare answered
// every vector above correctly.
h::budget(m, 1);
h::arm_trap(m);
for i in 0..64 {
    h::poke16(m, 0x400C00 + i * 2, 0x7F00 + i * 8);
}
h::poke32(m, 0x40065A, 0x400C00);
h::poke32(m, 0x40065E, 0x400C00 + 63 * 2);
want(h::plant(m, 0x401280, 0x1ABD4, "1abd4 signed lo", 30, [0x7F00 + 20 * 8]),
     20, "1abd4 finds an entry below 8000");
want(h::plant(m, 0x401280, 0x1ABD4, "1abd4 signed hi", 30, [0x7F00 + 50 * 8]),
     50, "1abd4 finds an entry above 8000 by unsigned order");
want(h::plant(m, 0x401280, 0x1ABD4, "1abd4 signed last", 30, [0x7F00 + 63 * 8]),
     63, "1abd4 finds the last entry across the 8000 boundary");
vectors += 3;

// B: THE STEP STARTS AT 512 WORDS, and a table of 1024 is what shows
// it. The reachable indices from 0 are the sums of the halvings, so
// a step of 512 reaches 1023 and a step of 256 reaches only 511:
// entry 900 is found by the first and searched for forever by the
// second. Starting at 256 answered all eleven vectors above.
stage(m, 1024);
want(find(m, 900), 900, "1abd4 reaches index 900, so the step starts at 512");
vectors += 1;

stage(m, 1024);
want(find(m, 1023), 1023, "1abd4 reaches the last index of a full table");
vectors += 1;

// C: THE LOW CLAMP, with the memory below the table POISONED. The
// 300-entry search for 7 reaches index -85 on its way down, and the
// clamp is what pulls it back; without the clamp it reads whatever
// is below the base, and with an empty RAM there it wandered home
// and still answered 7. Filling those words with $FFFF means an
// unclamped cursor sees values above every key and keeps stepping
// DOWN, so it never comes back and the gate's own watchdog reports
// it.
h::budget(m, 1);
h::arm_trap(m);
for i in 0..300 {
    h::poke16(m, 0x400C00 + i * 2, i);
}
for i in 1..256 {
    h::poke16(m, 0x400C00 - i * 2, 0xFFFF);
}
h::poke32(m, 0x40065A, 0x400C00);
h::poke32(m, 0x40065E, 0x400C00 + 299 * 2);
want(h::plant(m, 0x401280, 0x1ABD4, "1abd4 poisoned", 30, [7]),
     7, "1abd4 clamps to the base rather than reading below it");
vectors += 1;

// AND THE SAME TABLE FROM THE TOP, so the descent that reaches -85
// is the one being checked rather than a short walk that never
// leaves the table.
want(h::plant(m, 0x401280, 0x1ABD4, "1abd4 poisoned low", 30, [1]),
     1, "1abd4 reaches index 1 past the poison");
vectors += 1;

// WHAT STILL IS NOT CHECKED HERE, said plainly rather than left to
// look covered: a step that starts TOO LARGE. Beginning at 1024
// words answers every vector in this file, because the first move
// clamps to the last entry and the remaining halvings still reach
// everything. It costs one wasted iteration and nothing else, so it
// is the cycle row that would show it, not an answer.

print("diff_1abd4 ok: " + vectors + " vectors");
