// diff_15fe6.rhai - ROM-vs-C differential for the $15FE6 pair
// comparison, ported as sis_player_ahead. Stages two player
// records, calls the entry, then asserts D0. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15fe6.rhai \
//     --machine marblemadness <roms>
//
// The entry answers 1 only when both players are live at +0x18,
// and then either the second's REGION at +0x1B is smaller, or
// the regions match and the second's tile sum is smaller. The
// sum is the +0x0C and +0x10 longs each shifted right 19 as a
// signed long, truncated to a word, then added as words.
//
// P0 to P3 came from tests/test_slots.c's paircmp vectors, which
// went to old-ports/ with that module; P4 onward cover what they
// did not. The region compare is signed, so a high region byte
// on the second player loses rather than wins.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");

const A = 0x400900;
const B = 0x400A00;

fn stage(m, live_a, live_b, reg_a, reg_b, ax, ay, bx, by) {
    for i in 0..0x40 {
        h::poke8(m, 0x400900 + i, 0);
        h::poke8(m, 0x400A00 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x18, live_a);
    h::poke8(m, 0x400A00 + 0x18, live_b);
    h::poke8(m, 0x400900 + 0x1B, reg_a);
    h::poke8(m, 0x400A00 + 0x1B, reg_b);
    h::poke32(m, 0x400900 + 0x0C, ax);
    h::poke32(m, 0x400900 + 0x10, ay);
    h::poke32(m, 0x400A00 + 0x0C, bx);
    h::poke32(m, 0x400A00 + 0x10, by);
}

fn check(m, label, live_a, live_b, reg_a, reg_b, ax, ay, bx, by, want) {
    stage(m, live_a, live_b, reg_a, reg_b, ax, ay, bx, by);
    let got = h::plant(m, 0x401280, 0x15FE6, label, 30,
                       [0x400900, 0x400A00]);
    if got != want {
        throw label + ": want " + want + " got " + got;
    }
}

h::arm_trap(m);

// P0: equal sums tie at 0.
check(m, "15fe6-tie", 1, 1, 2, 2, 0x00100000, 0, 0, 0x00100000, 0);

// P1: a smaller sum on the second wins.
check(m, "15fe6-sum", 1, 1, 2, 2, 0x00100000, 0, 0x00080000, 0, 1);

// P2: a smaller region wins outright, whatever the sums.
check(m, "15fe6-region", 1, 1, 2, 1, 0x00100000, 0, 0x00080000, 0, 1);

// P3: an idle first slot never wins.
check(m, "15fe6-idle", 0, 1, 2, 1, 0x00100000, 0, 0x00080000, 0, 0);

// P4: an idle second slot likewise.
check(m, "15fe6-idle-b", 1, 0, 2, 1, 0x00100000, 0, 0x00080000, 0, 0);

// P5: only 1 counts as live. A 2 in +0x18 is not live.
check(m, "15fe6-live2", 2, 1, 2, 1, 0x00100000, 0, 0x00080000, 0, 0);

// P6: the region compare is signed. $FF on the second reads as
// -1, which is smaller than 2, so it wins.
check(m, "15fe6-region-neg", 1, 1, 2, 0xFF, 0, 0, 0, 0, 1);

// P7: and the other way. A first region of $FF is -1, so a
// second region of 2 is larger and loses.
check(m, "15fe6-region-pos", 1, 1, 0xFF, 2, 0, 0, 0, 0, 0);

// P8: a larger sum on the second loses.
check(m, "15fe6-bigger", 1, 1, 2, 2, 0x00080000, 0, 0x00100000, 0, 0);

// P9: the shift is arithmetic, so a negative long gives a
// negative term and the second wins on sum.
check(m, "15fe6-neg-sum", 1, 1, 2, 2, 0, 0, 0xFF800000, 0, 1);

// THE WORD WIDTH OF THE SUM HAS NO VECTOR, AND CANNOT HAVE
// ONE. A pair was written for it and removed: $7FFFFFFF >> 19
// is $FFF and $80000000 >> 19 is -$1000, so a term is always
// inside 13 bits and a pair is always inside [-8192, 8190].
// The `move.w` truncations at $16016 and $1602C and the
// `add.w` at $16022 therefore agree with a long add on every
// input the instruction can be handed. MEASURED: with the port
// adding longs instead, all ten vectors above still pass.
//
// This file's header used to say the add "can wrap", which is
// what the instruction says and not what the routine can do.

print("15fe6 ok: 10 vectors");
