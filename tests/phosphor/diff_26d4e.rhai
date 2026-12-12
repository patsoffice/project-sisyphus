// diff_26d4e.rhai - ROM-vs-C differential for $26D4E and $26D8A,
// two more leaves under $28788.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26d4e.rhai \
//     --machine marblemadness <roms>
//
// $26D4E is a two-level counter. The inner byte at $400460 counts
// 0..6 and the outer at $40045E counts 0..5; each time the inner
// wraps the outer steps, and each time the inner wraps $26B66 is
// called with the outer value plus 12. A NEGATIVE inner byte returns
// at once - $26D5A is "tst.b" followed by "blt", so the guard is on
// sign, not on a sentinel.
//
// Both wrap tests are "cmpi.b #n; ble", signed and inclusive, so the
// inner runs seven values and the outer six.
//
// $26D8A is the horizontal scroll. It reads a speed byte at
// $40000A, sign-extends and HALVES it, negates it when the byte at
// $400004 is $FF, adds that to the accumulator word at $400002 and
// publishes the accumulator to $820000. It then folds speed * 32
// into bits 5..13 of up to sixty words at $A02000, leaving bits
// $C01F of each word alone.
//
// Two things worth pinning about the walk:
//
// - the page offset comes from $4003AE masked with 8 and shifted,
//   giving 0 or $200. $26F3E does the same arithmetic on $4003B0,
//   which is $4003AE with bit 3 FLIPPED - so these two routines
//   address opposite pages, which is what double buffering wants.
// - the loop stops early when the running index equals the word at
//   the matching position in the list at $A02180, and otherwise runs
//   sixty iterations. $26E04 compares BEFORE the increment reaches
//   the comparison, so index i is tested against list[i].

import "mach" as h;

const INNER = 0x400460;
const OUTER = 0x40045E;
const SPEED = 0x40000A;
const DIR = 0x400004;
const ACC = 0x400002;
const OPT = 0x4003AE;
const PAGE = 0xA02000;
const LIST = 0xA02180;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// ---------------- $26D4E ----------------

fn counters(m, inner, outer) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke8(m, 0x400460, inner);
    h::poke8(m, 0x40045E, outer);
    h::plant(m, 0x401280, 0x26D4E, "26d4e", 30, []);
}

// A negative inner byte returns before anything moves.
counters(m, 0x80, 3);
want(m.read(0, 0x400460), 0x80, "26d4e a negative inner returns at once");
want(m.read(0, 0x40045E), 3, "26d4e and leaves the outer");
vectors += 2;

// An ordinary step moves only the inner byte.
counters(m, 2, 3);
want(m.read(0, 0x400460), 3, "26d4e steps the inner");
want(m.read(0, 0x40045E), 3, "26d4e leaves the outer");
vectors += 2;

// 6 is the last inner value: stepping past it wraps and carries.
counters(m, 6, 3);
want(m.read(0, 0x400460), 0, "26d4e wraps the inner past 6");
want(m.read(0, 0x40045E), 4, "26d4e carries into the outer");
vectors += 2;

// 5 is the inner's last value that does NOT carry.
counters(m, 5, 3);
want(m.read(0, 0x400460), 6, "26d4e 5 steps to 6 without carrying");
want(m.read(0, 0x40045E), 3, "26d4e no carry from 5");
vectors += 2;

// The outer wraps past 5.
counters(m, 6, 5);
want(m.read(0, 0x40045E), 0, "26d4e wraps the outer past 5");
vectors += 1;

counters(m, 6, 4);
want(m.read(0, 0x40045E), 5, "26d4e outer 4 steps to 5");
vectors += 1;

// ---------------- $26D8A ----------------

// Stage the scroll inputs and the sixty words, with a list that
// never matches so the walk runs its full length.
fn scroll(m, speed, dir, acc, opt, listhit) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke8(m, 0x40000A, speed);
    h::poke8(m, 0x400004, dir);
    h::poke16(m, 0x400002, acc);
    h::poke16(m, 0x4003AE, opt);
    for i in 0..64 {
        h::poke16(m, 0xA02000 + i * 2, 0x0000);
        h::poke16(m, 0xA02080 + i * 2, 0x0000);
        h::poke16(m, 0xA02100 + i * 2, 0x0000);
        h::poke16(m, 0xA02180 + i * 2, 0xFFFF);
        h::poke16(m, 0xA02200 + i * 2, 0x0000);
        h::poke16(m, 0xA02380 + i * 2, 0xFFFF);
    }
    if listhit >= 0 {
        h::poke16(m, 0xA02180 + listhit * 2, listhit);
    }
    h::plant(m, 0x401280, 0x26D8A, "26d8a", 30, []);
}

// Speed 4 halves to 2 and adds to the accumulator.
scroll(m, 4, 0, 100, 0, -1);
want(h::rd16(m, 0x400002), 102, "26d8a adds half the speed to the accumulator");
vectors += 1;

// The halving is an arithmetic shift: 5 halves to 2, and a negative
// speed halves toward minus infinity.
scroll(m, 5, 0, 100, 0, -1);
want(h::rd16(m, 0x400002), 102, "26d8a 5 halves to 2");
vectors += 1;

scroll(m, 0xFE, 0, 100, 0, -1);
want(h::rd16(m, 0x400002), 99, "26d8a a speed of -2 halves to -1");
vectors += 1;

// $FF at $400004 negates the halved speed.
scroll(m, 4, 0xFF, 100, 0, -1);
want(h::rd16(m, 0x400002), 98, "26d8a FF at 400004 negates");
vectors += 1;

// Anything else at $400004 does not.
scroll(m, 4, 0xFE, 100, 0, -1);
want(h::rd16(m, 0x400002), 102, "26d8a only FF negates");
vectors += 1;

// The fold writes speed*32 into bits 5..13 and leaves $C01F alone.
scroll(m, 4, 0, 0, 0, -1);
want(h::rd16(m, 0xA02000), 2 * 32, "26d8a folds speed*32 into word 0");
want(h::rd16(m, 0xA02000 + 118), 2 * 32, "26d8a reaches word 59");
want(h::rd16(m, 0xA02000 + 120), 0, "26d8a stops after sixty words");
vectors += 3;

// Bits outside $3FE0 survive untouched.
scroll(m, 4, 0, 0, 0, -1);
h::budget(m, 99);
scroll(m, 0, 0, 0, 0, -1);
want(h::rd16(m, 0xA02000), 0, "26d8a a speed of 0 leaves the word");
vectors += 1;

// The list terminator stops the walk early, at the matching index.
scroll(m, 4, 0, 0, 0, 3);
want(h::rd16(m, 0xA02000 + 6), 2 * 32, "26d8a word 3 is still folded");
want(h::rd16(m, 0xA02000 + 8), 0, "26d8a word 4 is not");
vectors += 2;

// The option word's bit 3 moves the whole walk to the second page.
scroll(m, 4, 0, 0, 8, -1);
want(h::rd16(m, 0xA02000), 0, "26d8a bit 3 leaves the first page alone");
want(h::rd16(m, 0xA02200), 2 * 32, "26d8a bit 3 selects the +200 page");
vectors += 2;

// And its terminator list moves with it.
scroll(m, 4, 0, 0, 8, -1);
h::budget(m, 99);
h::poke16(m, 0xA02380 + 6, 3);
h::plant(m, 0x401280, 0x26D8A, "26d8a page list", 30, []);
want(h::rd16(m, 0xA02200 + 8), 2 * 32,
     "26d8a the second page uses the 2380 list");
vectors += 1;

print("diff_26d4e ok: " + vectors + " vectors");
