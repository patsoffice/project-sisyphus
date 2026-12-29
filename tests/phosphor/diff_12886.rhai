// diff_12886.rhai - ROM-vs-C differential for the $12886
// velocity swap, ported as sis_swapvel. Stages a slot's first
// two longs, calls the entry, then asserts they exchanged and
// nothing around them moved. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12886.rhai \
//     --machine marblemadness <roms>
//
// Four instructions: read the two longs at the slot pointer and
// write each back to the other's place. The first case mirrors
// tests/test_slots.c's swapvel vectors.

// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and every
// vector below passes with sis_swap_vel deleted.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

const SLOT = 0x400900;

fn check(m, label, a, b) {
    h::poke32(m, 0x400900, a);
    h::poke32(m, 0x400900 + 4, b);
    // Guards either side, to catch a swap that runs wide.
    h::poke32(m, 0x400900 - 4, 0x5A5A5A5A);
    h::poke32(m, 0x400900 + 8, 0xA5A5A5A5);
    h::plant(m, 0x401280, 0x12886, label, 30, [0x400900]);
    if h::rd32(m, 0x400900) != b {
        throw label + ": first long want " + b + " got " +
            h::rd32(m, 0x400900);
    }
    if h::rd32(m, 0x400900 + 4) != a {
        throw label + ": second long want " + a + " got " +
            h::rd32(m, 0x400900 + 4);
    }
    if h::rd32(m, 0x400900 - 4) != 0x5A5A5A5A {
        throw label + ": wrote below the pair";
    }
    if h::rd32(m, 0x400900 + 8) != 0xA5A5A5A5 {
        throw label + ": wrote above the pair";
    }
}

h::arm_trap(m);

check(m, "12886", 0x11111111, 0x22222222);

// Equal longs. THIS ONE PROVES LESS THAN IT READS: with both
// longs the same, a port that dropped half the exchange passes
// every assertion here, guards included, because the guards only
// watch the four bytes either side. The case that catches a half
// swap is the first one, and it does. Kept because a degenerate
// input is still worth running, not because it is a witness.
check(m, "12886-equal", 0x33333333, 0x33333333);

// High bits set, to show the longs move whole.
check(m, "12886-high", 0x80000000, 0xFFFFFFFF);

// Zero against non-zero, either way round.
check(m, "12886-zero", 0, 0x12345678);
check(m, "12886-zero-rev", 0x12345678, 0);

print("12886 ok: 5 vectors");
