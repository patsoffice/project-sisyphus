// diff_15c46.rhai - ROM-vs-C differential for the $15C46
// waypoint pick, ported as sis_waypick. Stages the four waypoint
// records and the reference position, calls the entry, then
// asserts the index it returns. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15c46.rhai \
//     --machine marblemadness <roms>
//
// The entry scores four waypoints against a reference position
// and answers the index of the closest. The reference comes from
// the record the live $1EFF6 table names at the slot's +0x7A
// index; each waypoint is a pair of bytes in a stride-6 record
// at +0x72, selected by the byte at (+0x6E) + 2 + i.
//
// The score is not a plain distance and that is the point of
// pinning it. Both axis distances are made positive, then the
// larger axis is weighted by $10 and the smaller by 6 after
// masking to 12 bits, and the comparison between them is an
// unsigned word compare of the two weighted values. The running
// best starts at $800, so a scan where nothing scores below
// that answers 0 by falling through rather than by winning.
//
// W4 is that fall-through case, and W5 pins the first-wins rule:
// a tie does not displace an earlier index, because the test is
// strictly less than.

import "mach" as h;

const SLOT = 0x400900;
const REC = 0x400A00;
const BASE = 0x400B00;
const EFF6 = 0x1EFF6;

fn s16(v) {
    if v > 0x7FFF { return v - 0x10000; }
    v
}

fn s8(v) {
    if v > 0x7F { return v - 0x100; }
    v
}

// The entry's own score for one waypoint.
fn score(px, py, wx, wy) {
    let dx = (px - wx) & 0xFFFF;
    if s16(dx) < 0 { dx = (-s16(dx)) & 0xFFFF; }
    let dy = (py - wy) & 0xFFFF;
    if s16(dy) < 0 { dy = (-s16(dy)) & 0xFFFF; }
    let ax = (dx * 0x10) & 0xFFFF;
    let ay = (dy * 0x10) & 0xFFFF;
    if ay < ax {
        return (ax + ((dy & 0xFFF) * 6)) & 0xFFFF;
    }
    (ay + ((dx & 0xFFF) * 6)) & 0xFFFF
}

// `pts` is four [x, y] byte pairs; `idxs` the four selector
// bytes that reach them.
fn check(m, label, posx, posy, idxs, pts) {
    for i in 0..0x100 {
        h::poke8(m, 0x400900 + i, 0);
    }
    for i in 0..0x40 {
        h::poke8(m, 0x400A00 + i, 0);
        h::poke8(m, 0x400B00 + i, 0);
    }
    h::poke32(m, 0x400900 + 0x72, 0x400B00);
    h::poke32(m, 0x400900 + 0x6E, 0x400A00);
    h::poke16(m, 0x400900 + 0x7A, 0);
    for i in 0..4 {
        h::poke8(m, 0x400A00 + 2 + i, idxs[i]);
        h::poke8(m, 0x400B00 + idxs[i] * 6, pts[i][0]);
        h::poke8(m, 0x400B00 + idxs[i] * 6 + 1, pts[i][1]);
    }
    let ref = h::rd32(m, 0x1EFF6);
    h::poke32(m, ref + 0x0C, posx);
    h::poke32(m, ref + 0x10, posy);

    // The reference tile pair, as the entry derives it.
    let sx = posx;
    if sx > 0x7FFFFFFF { sx -= 0x100000000; }
    let sy = posy;
    if sy > 0x7FFFFFFF { sy -= 0x100000000; }
    let px = (sx >> 19) & 0xFFFF;
    let py = (sy >> 19) & 0xFFFF;

    let best = 0x800;
    let at = 0;
    for i in 0..4 {
        let sc = score(px, py, s8(pts[i][0]) & 0xFFFF, s8(pts[i][1]) & 0xFFFF);
        if sc < best {
            best = sc;
            at = i;
        }
    }

    let got = h::plant(m, 0x401280, 0x15C46, label, 60, [0x400900]);
    if got != at {
        throw label + ": want " + at + " got " + got;
    }
}

h::arm_trap(m);

// W0: the reference sits on waypoint 0, which scores zero.
check(m, "15c46-first", 0, 0, [0, 1, 2, 3],
      [[0, 0], [10, 10], [20, 20], [30, 30]]);

// W1 to W3: each later waypoint in turn is the closest.
check(m, "15c46-second", 0x00500000, 0x00500000, [0, 1, 2, 3],
      [[0, 0], [10, 10], [20, 20], [30, 30]]);
check(m, "15c46-third", 0x00A00000, 0x00A00000, [0, 1, 2, 3],
      [[0, 0], [10, 10], [20, 20], [30, 30]]);
check(m, "15c46-fourth", 0x00F00000, 0x00F00000, [0, 1, 2, 3],
      [[0, 0], [10, 10], [20, 20], [30, 30]]);

// W4: everything far away, so nothing beats the $800 start and
// the answer falls through to 0.
check(m, "15c46-none", 0x7F000000, 0x7F000000, [0, 1, 2, 3],
      [[0, 0], [10, 10], [20, 20], [30, 30]]);

// W5: all four identical, so the first wins and a tie does not
// displace it.
check(m, "15c46-tie", 0, 0, [0, 1, 2, 3],
      [[5, 5], [5, 5], [5, 5], [5, 5]]);

// W6: negative waypoint bytes, read signed.
check(m, "15c46-neg", 0, 0, [0, 1, 2, 3],
      [[0xFF, 0xFF], [0xF0, 0xF0], [1, 1], [20, 20]]);

// W7: the selector bytes need not be in order.
check(m, "15c46-order", 0, 0, [3, 2, 1, 0],
      [[30, 30], [20, 20], [10, 10], [0, 0]]);

print("15c46 ok: 8 vectors");
