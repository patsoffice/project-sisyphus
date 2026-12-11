// diff_15d10.rhai - ROM-vs-C differential for the $15D10
// nearest-record search, ported as sis_nearest. Stages a
// stride-6 record table and the slot position, calls the entry,
// then asserts the record address it parks at +0x6E. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15d10.rhai \
//     --machine marblemadness <roms>
//
// The entry walks stride-6 records from +0x72, stopping at a
// record whose first two bytes are both -1, and parks the
// closest record's address at +0x6E. The score is the same one
// $15C46 uses: the larger axis weighted by $10 and the smaller
// masked to 12 bits and weighted by 6, compared unsigned. Here
// the running best starts at $400 rather than $800.
//
// Not asserted, deliberately: the case where no record beats
// $400. The ROM stores a register it never initialised on that
// path, so there is nothing to compare against, and sis_nearest
// writes 0 instead with a comment saying so. Every case below
// keeps a winner in range.
//
// The terminator is either byte at -1, not both: $15D1A and
// $15D20 test them separately and the loop continues only while
// both differ from -1. N4 pins that by putting a half
// terminator ahead of a record that would otherwise win, and
// showing the walk never reaches it.

import "mach" as h;

const SLOT = 0x400900;
const TAB = 0x400B00;

fn s16(v) {
    if v > 0x7FFF { return v - 0x10000; }
    v
}

fn s8(v) {
    if v > 0x7F { return v - 0x100; }
    v
}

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

// `recs` is a list of [x, y] byte pairs; the table is terminated
// after them with a -1 pair.
fn check(m, label, posx, posy, recs) {
    for i in 0..0x100 {
        h::poke8(m, 0x400900 + i, 0);
    }
    for i in 0..0x80 {
        h::poke8(m, 0x400B00 + i, 0);
    }
    h::poke32(m, 0x400900 + 0x72, 0x400B00);
    h::poke32(m, 0x400900 + 0x0C, posx);
    h::poke32(m, 0x400900 + 0x10, posy);
    h::poke32(m, 0x400900 + 0x6E, 0x5A5A5A5A);
    for i in 0..recs.len() {
        h::poke8(m, 0x400B00 + i * 6, recs[i][0]);
        h::poke8(m, 0x400B00 + i * 6 + 1, recs[i][1]);
    }
    h::poke8(m, 0x400B00 + recs.len() * 6, 0xFF);
    h::poke8(m, 0x400B00 + recs.len() * 6 + 1, 0xFF);

    let sx = posx;
    if sx > 0x7FFFFFFF { sx -= 0x100000000; }
    let sy = posy;
    if sy > 0x7FFFFFFF { sy -= 0x100000000; }
    let px = (sx >> 19) & 0xFFFF;
    let py = (sy >> 19) & 0xFFFF;

    let best = 0x400;
    let at = -1;
    for i in 0..recs.len() {
        // Either byte at -1 ends the walk.
        if recs[i][0] == 0xFF || recs[i][1] == 0xFF {
            break;
        }
        let sc = score(px, py, s8(recs[i][0]) & 0xFFFF, s8(recs[i][1]) & 0xFFFF);
        if sc < best {
            best = sc;
            at = i;
        }
    }
    if at < 0 {
        throw label + ": the fixture has no winner, which this " +
            "script does not assert";
    }

    h::plant(m, 0x401280, 0x15D10, label, 60, [0x400900]);
    let want = 0x400B00 + at * 6;
    let got = h::rd32(m, 0x400900 + 0x6E);
    if got != want {
        throw label + ": +0x6E want " + want + " got " + got;
    }
}

h::arm_trap(m);

// N0: the first record is on the position.
check(m, "15d10-first", 0, 0, [[0, 0], [10, 10], [20, 20]]);

// N1 and N2: a later record wins.
check(m, "15d10-mid", 0x00500000, 0x00500000, [[0, 0], [10, 10], [20, 20]]);
check(m, "15d10-last", 0x00A00000, 0x00A00000, [[0, 0], [10, 10], [20, 20]]);

// N3: a single record, so the walk ends at once.
check(m, "15d10-one", 0, 0, [[1, 1]]);

// N4: either byte at -1 ends the walk. Record 2 would win on
// score if it were reached, so the answer naming record 0 is
// what says the half terminator stopped the walk.
check(m, "15d10-halfterm", 0, 0, [[5, 5], [0xFF, 5], [0, 0]]);
check(m, "15d10-halfterm2", 0, 0, [[5, 5], [5, 0xFF], [0, 0]]);

// N5: a tie does not displace the earlier record.
check(m, "15d10-tie", 0, 0, [[3, 3], [3, 3]]);

// N6: negative record bytes, read signed.
check(m, "15d10-neg", 0, 0, [[0xFE, 0xFE], [1, 1]]);

print("15d10 ok: 8 vectors");
