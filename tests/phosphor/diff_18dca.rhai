// diff_18dca.rhai - ROM-vs-C differential for $18DCA, the bouncing
// object updater under $28788.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_18dca.rhai \
//     --machine marblemadness <roms>
//
// Walks ten-byte records at $400A9C, as many as the BYTE at $4003E2
// names. Each record is four words: x, y, dx, dy, with the
// positions in 16.4 fixed point - the candidate is shifted right by
// four with an asr to get pixels.
//
//   candidate_x = x + dx,  px = candidate_x >> 4
//   candidate_y = y + dy,  py = candidate_y >> 4
//
// Then two independent bounces and one commit:
//
//   px < 8   and dx < 0  -> dx = -dx
//   px > 328 and dx > 0  -> dx = -dx
//   py < 0   and dy < 0  -> dy = -dy
//   py > 224 and dy > 0  -> dy = -dy
//
//   commit x and y only when 8 <= px <= 328 and 0 <= py <= 224
//
// THE ORDER LOOKS INTERESTING AND IS NOT, and this was measured
// rather than reasoned. The commit test does run after the negations
// and does read the candidate built from the ORIGINAL velocity, so a
// bouncing frame leaves the position alone. But moving the commit
// ABOVE both bounces, or rebuilding the candidate from the flipped
// velocity, leaves every vector here green - and correctly, because
// the two are no-ops: per axis the bounce condition and the commit
// condition are mutually exclusive, so an axis that flipped is an
// axis the commit was never going to write. An earlier version of
// this header claimed both were vectors below. What does break the
// routine is committing WITHOUT the bounds test, which is caught.
//
// Each bounce also needs its velocity to agree in sign: an object
// already heading back in-bounds is left alone even when its
// candidate is outside the window. That is what stops a bounce
// repeating every frame while the object climbs out.
//
// WITNESSING THAT NEEDS A NONZERO VELOCITY, which is the one thing
// this file got wrong for a while. A record staged at the left edge
// with dx of ZERO was here under a comment about an object heading
// back inside, and it cannot see the sign test at all: negating zero
// gives zero, so dropping the test entirely leaves the assertion
// true. The four vectors at the end stage each wall with a velocity
// that points back in and is one pixel a frame.
//
// Note on $4003E2: diff_26f3e.rhai stages the same cell as $26F3E's
// nosort flag. Here it is a loop count. Both readings are of a bare
// byte and both are board-confirmed in their own routine, so the
// cell is either dual-purpose or one of the two names is loose. The
// port takes it as a count here and a flag there, which is what
// each routine does with it; nothing below depends on resolving it.

// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and every
// vector below passes with sis_attract_advance deleted.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

const REC = 0x400A9C;
const COUNT = 0x4003E2;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Stage one record and a count of 1.
fn one(m, x, y, dx, dy) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x40 {
        h::poke8(m, 0x400A9C + j, 0);
    }
    h::poke16(m, 0x400A9C + 0, x);
    h::poke16(m, 0x400A9C + 2, y);
    h::poke16(m, 0x400A9C + 4, dx);
    h::poke16(m, 0x400A9C + 6, dy);
    h::poke8(m, 0x4003E2, 1);
    h::plant(m, 0x401280, 0x18DCA, "18dca", 30, []);
}

// Well inside the window: the candidate commits and nothing flips.
// x = 100 << 4 is pixel 100; dx of 16 is one pixel a frame.
one(m, 100 * 16, 100 * 16, 16, 16);
want(h::rd16(m, 0x400A9C + 0), 101 * 16, "18dca commits x inside");
want(h::rd16(m, 0x400A9C + 2), 101 * 16, "18dca commits y inside");
want(h::rd16(m, 0x400A9C + 4), 16, "18dca leaves dx inside");
want(h::rd16(m, 0x400A9C + 6), 16, "18dca leaves dy inside");
vectors += 4;

// Candidate below the left edge while moving left: dx flips and the
// position does NOT move.
one(m, 8 * 16, 100 * 16, 0xFFF0, 16);
want(h::rd16(m, 0x400A9C + 4), 16, "18dca flips dx at the left edge");
want(h::rd16(m, 0x400A9C + 0), 8 * 16, "18dca does not move on a bounce");
vectors += 2;

// Pixel 8 itself is inside: moving left from pixel 9 to 8 commits.
one(m, 9 * 16, 100 * 16, 0xFFF0, 0);
want(h::rd16(m, 0x400A9C + 0), 8 * 16, "18dca pixel 8 is inside");
want(h::rd16(m, 0x400A9C + 4), 0xFFF0, "18dca and does not flip there");
vectors += 2;

// A zero dx at the left edge. This one is about the ZERO: neither
// bound is crossed by a standing object and nothing moves. It cannot
// witness the sign test, which is what the four vectors at the end
// are for.
one(m, 7 * 16, 100 * 16, 0, 0);
want(h::rd16(m, 0x400A9C + 4), 0, "18dca a zero dx does not flip");
want(h::rd16(m, 0x400A9C + 0), 7 * 16, "18dca and does not commit");
vectors += 2;

// Right edge: 328 is inside, 329 bounces when moving right.
one(m, 327 * 16, 100 * 16, 16, 0);
want(h::rd16(m, 0x400A9C + 0), 328 * 16, "18dca pixel 328 is inside");
want(h::rd16(m, 0x400A9C + 4), 16, "18dca no flip at 328");
vectors += 2;

one(m, 328 * 16, 100 * 16, 16, 0);
want(h::rd16(m, 0x400A9C + 4), 0xFFF0, "18dca flips dx past 328");
want(h::rd16(m, 0x400A9C + 0), 328 * 16, "18dca and holds the position");
vectors += 2;

// Moving LEFT past the right edge does not flip: the sign has to
// agree with the wall.
one(m, 329 * 16, 100 * 16, 0xFFF0, 0);
want(h::rd16(m, 0x400A9C + 4), 0xFFF0,
     "18dca no flip when already leaving the right edge");
vectors += 1;

// Top edge is 0, not 8: y is tested with tst.w rather than against
// a constant.
one(m, 100 * 16, 0, 0, 0xFFF0);
want(h::rd16(m, 0x400A9C + 6), 16, "18dca flips dy above the top");
vectors += 1;

one(m, 100 * 16, 1 * 16, 0, 0xFFF0);
want(h::rd16(m, 0x400A9C + 2), 0, "18dca pixel 0 is inside");
want(h::rd16(m, 0x400A9C + 6), 0xFFF0, "18dca no flip at 0");
vectors += 2;

// Bottom edge 224.
one(m, 100 * 16, 224 * 16, 0, 16);
want(h::rd16(m, 0x400A9C + 6), 0xFFF0, "18dca flips dy past 224");
vectors += 1;

one(m, 100 * 16, 223 * 16, 0, 16);
want(h::rd16(m, 0x400A9C + 2), 224 * 16, "18dca pixel 224 is inside");
vectors += 1;

// The axes are independent: an x bounce must not stop y flipping.
one(m, 8 * 16, 224 * 16, 0xFFF0, 16);
want(h::rd16(m, 0x400A9C + 4), 16, "18dca x flips");
want(h::rd16(m, 0x400A9C + 6), 0xFFF0, "18dca and y flips in the same pass");
vectors += 2;

// A bounce on ONE axis blocks the commit on BOTH, because the
// commit is a single gate over both coordinates.
one(m, 8 * 16, 100 * 16, 0xFFF0, 16);
want(h::rd16(m, 0x400A9C + 2), 100 * 16,
     "18dca an x bounce holds y as well");
vectors += 1;

// The count is a BYTE and names how many records are walked.
h::budget(m, 1);
h::arm_trap(m);
for j in 0..0x40 {
    h::poke8(m, 0x400A9C + j, 0);
}
h::poke16(m, 0x400A9C + 0, 100 * 16);
h::poke16(m, 0x400A9C + 4, 16);
h::poke16(m, 0x400A9C + 10, 100 * 16);
h::poke16(m, 0x400A9C + 14, 16);
h::poke16(m, 0x400A9C + 20, 100 * 16);
h::poke16(m, 0x400A9C + 24, 16);
h::poke8(m, 0x4003E2, 2);
h::plant(m, 0x401280, 0x18DCA, "18dca two", 30, []);
want(h::rd16(m, 0x400A9C + 0), 101 * 16, "18dca record 0 moves");
want(h::rd16(m, 0x400A9C + 10), 101 * 16, "18dca record 1 moves on a 10 stride");
want(h::rd16(m, 0x400A9C + 20), 100 * 16, "18dca record 2 does not");
vectors += 3;

// A count of zero walks nothing.
h::budget(m, 1);
h::arm_trap(m);
h::poke16(m, 0x400A9C + 0, 100 * 16);
h::poke16(m, 0x400A9C + 4, 16);
h::poke8(m, 0x4003E2, 0);
h::plant(m, 0x401280, 0x18DCA, "18dca none", 30, []);
want(h::rd16(m, 0x400A9C + 0), 100 * 16, "18dca a count of 0 walks nothing");
vectors += 1;

// THE SIGN AGREEMENT, one wall at a time and every velocity nonzero.
// Each candidate is OUTSIDE the window and each velocity carries the
// object back IN, so the ROM leaves both the velocity and the
// position alone: no flip because the sign disagrees with the wall,
// and no commit because the candidate is still out.
//
// NAME THE EDIT: drop either `&&` from the x bounce and the first
// two fail; drop either from the y bounce and the last two do.

// Left wall, heading right. 6 + 1 is pixel 7, still short of 8.
one(m, 6 * 16, 100 * 16, 16, 0);
want(h::rd16(m, REC + 4), 16, "18dca heading in at the left does not flip");
want(h::rd16(m, REC + 0), 6 * 16, "18dca and does not commit either");
vectors += 2;

// Right wall, heading left. 330 - 1 is pixel 329, still past 328.
one(m, 330 * 16, 100 * 16, 0xFFF0, 0);
want(h::rd16(m, REC + 4), 0xFFF0, "18dca heading in at the right does not flip");
want(h::rd16(m, REC + 0), 330 * 16, "18dca and holds its position");
vectors += 2;

// Top wall, heading down. -32 plus 16 is -16, whose pixel is -1.
one(m, 100 * 16, 0xFFE0, 0, 16);
want(h::rd16(m, REC + 6), 16, "18dca heading in at the top does not flip");
want(h::rd16(m, REC + 2), 0xFFE0, "18dca and holds its position");
vectors += 2;

// Bottom wall, heading up. 226 - 1 is pixel 225, still past 224.
one(m, 100 * 16, 226 * 16, 0, 0xFFF0);
want(h::rd16(m, REC + 6), 0xFFF0, "18dca heading in at the bottom does not flip");
want(h::rd16(m, REC + 2), 226 * 16, "18dca and holds its position");
vectors += 2;

print("diff_18dca ok: " + vectors + " vectors");
