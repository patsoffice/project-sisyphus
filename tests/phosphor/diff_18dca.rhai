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
// THE ORDER IS THE INTERESTING PART. The commit test runs after the
// negations but uses the candidate computed from the ORIGINAL
// velocity, so a frame that bounces does NOT move: the position
// stays and only the velocity flips. A port that commits first, or
// that recomputes the candidate after negating, moves the object
// into the wall. Both are vectors below.
//
// Each bounce also needs its velocity to agree in sign: an object
// already heading back in-bounds is left alone even when its
// candidate is outside the window. That is what stops a bounce
// repeating every frame while the object climbs out.
//
// Note on $4003E2: diff_26f3e.rhai stages the same cell as $26F3E's
// nosort flag. Here it is a loop count. Both readings are of a bare
// byte and both are board-confirmed in their own routine, so the
// cell is either dual-purpose or one of the two names is loose. The
// port takes it as a count here and a flag there, which is what
// each routine does with it; nothing below depends on resolving it.

import "mach" as h;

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

// Already heading right at the left edge: no flip, and no commit
// either, because the candidate is still outside.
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

print("diff_18dca ok: " + vectors + " vectors");
