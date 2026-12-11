// diff_26b66.rhai - ROM-vs-C differential for the $26B66 queue
// push, ported as sis_qpush. Stages the cursor long, calls the
// entry, then asserts the byte landed and the cursor advanced.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26b66.rhai \
//     --machine marblemadness <roms>
//
// The entry writes its byte at the cursor held in the long at
// $400408, advances the cursor by one, and clamps it to $40040F.
// The clamp is the whole of the overflow handling: a full queue
// keeps overwriting its last cell rather than growing.
//
// The clamp is a signed pointer compare at $26B7A, and it is an
// upper clamp only, so a cursor already past the cap is pulled
// back to it. Q3 and Q4 pin both halves of that.
//
// The geometry is tight and worth stating: the cursor long
// occupies $400408 to $40040B and the cap is $40040F, so the
// queue is the four bytes $40040C to $40040F. A cursor pointed
// into the cursor long itself would have the entry overwrite its
// own pointer, which is why every case below starts at $40040C
// or later.

import "mach" as h;

const CURSOR = 0x400408;
const CAP = 0x40040F;

fn check(m, label, cur, v, want_at, want_cur) {
    for i in 0..24 {
        h::poke8(m, 0x400400 + i, 0);
    }
    h::poke32(m, 0x400408, cur);
    h::plant(m, 0x401280, 0x26B66, label, 30, [v]);
    let got = m.read(0, want_at);
    if got != v {
        throw label + ": byte at " + want_at + " want " + v + " got " + got;
    }
    let c = h::rd32(m, 0x400408);
    if c != want_cur {
        throw label + ": cursor want " + want_cur + " got " + c;
    }
}

h::arm_trap(m);

// Q0: a cursor well inside the queue advances by one.
check(m, "26b66", 0x40040C, 0x11, 0x40040C, 0x40040D);
check(m, "26b66-next", 0x40040D, 0x22, 0x40040D, 0x40040E);

// Q1: the last cell before the cap.
check(m, "26b66-last", 0x40040E, 0x33, 0x40040E, 0x40040F);

// Q2: at the cap, the write still happens and the cursor holds.
check(m, "26b66-cap", 0x40040F, 0x44, 0x40040F, 0x40040F);

// Q3: past the cap, the cursor is pulled back to it.
check(m, "26b66-past", 0x400410, 0x55, 0x400410, 0x40040F);

// Q4: the clamp is an upper bound only, so a cursor below the
// queue advances normally. $400404 is below the cursor long, so
// the entry does not tread on itself.
check(m, "26b66-below", 0x400404, 0x66, 0x400404, 0x400405);

// Q5: a high byte goes through whole.
check(m, "26b66-high", 0x40040C, 0xFF, 0x40040C, 0x40040D);

print("26b66 ok: 7 vectors");
