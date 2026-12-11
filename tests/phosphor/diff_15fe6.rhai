// diff_15fe6.rhai - ROM-vs-C differential for the $15FE6 pair
// comparison, ported as sis_paircmp. Stages two slots, calls the
// entry, then asserts D0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15fe6.rhai \
//     --machine marblemadness <roms>
//
// The entry answers 1 only when both slots are live at +0x18,
// and then either the second's class at +0x1B is smaller, or the
// classes match and the second's tile sum is smaller. The sum is
// the +0x0C and +0x10 longs each shifted right 19 as a signed
// long, truncated to a word, then added as words.
//
// P0 to P3 mirror tests/test_slots.c's paircmp vectors in order,
// carrying the same staged values. P4 onward cover what those
// do not: the class compare is signed, so a high class byte on
// the second slot loses rather than wins, and the sum compare is
// a word add that can wrap.

import "mach" as h;

const A = 0x400900;
const B = 0x400A00;

fn stage(m, live_a, live_b, cls_a, cls_b, ax, ay, bx, by) {
    for i in 0..0x40 {
        h::poke8(m, 0x400900 + i, 0);
        h::poke8(m, 0x400A00 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x18, live_a);
    h::poke8(m, 0x400A00 + 0x18, live_b);
    h::poke8(m, 0x400900 + 0x1B, cls_a);
    h::poke8(m, 0x400A00 + 0x1B, cls_b);
    h::poke32(m, 0x400900 + 0x0C, ax);
    h::poke32(m, 0x400900 + 0x10, ay);
    h::poke32(m, 0x400A00 + 0x0C, bx);
    h::poke32(m, 0x400A00 + 0x10, by);
}

fn check(m, label, live_a, live_b, cls_a, cls_b, ax, ay, bx, by, want) {
    stage(m, live_a, live_b, cls_a, cls_b, ax, ay, bx, by);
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

// P2: a smaller class wins outright, whatever the sums.
check(m, "15fe6-class", 1, 1, 2, 1, 0x00100000, 0, 0x00080000, 0, 1);

// P3: an idle first slot never wins.
check(m, "15fe6-idle", 0, 1, 2, 1, 0x00100000, 0, 0x00080000, 0, 0);

// P4: an idle second slot likewise.
check(m, "15fe6-idle-b", 1, 0, 2, 1, 0x00100000, 0, 0x00080000, 0, 0);

// P5: only 1 counts as live. A 2 in +0x18 is not live.
check(m, "15fe6-live2", 2, 1, 2, 1, 0x00100000, 0, 0x00080000, 0, 0);

// P6: the class compare is signed. $FF on the second reads as
// -1, which is smaller than 2, so it wins.
check(m, "15fe6-class-neg", 1, 1, 2, 0xFF, 0, 0, 0, 0, 1);

// P7: and the other way. A first class of $FF is -1, so a
// second class of 2 is larger and loses.
check(m, "15fe6-class-pos", 1, 1, 0xFF, 2, 0, 0, 0, 0, 0);

// P8: a larger sum on the second loses.
check(m, "15fe6-bigger", 1, 1, 2, 2, 0x00080000, 0, 0x00100000, 0, 0);

// P9: the shift is arithmetic, so a negative long gives a
// negative term and the second wins on sum.
check(m, "15fe6-neg-sum", 1, 1, 2, 2, 0, 0, 0xFF800000, 0, 1);

print("15fe6 ok: 10 vectors");
