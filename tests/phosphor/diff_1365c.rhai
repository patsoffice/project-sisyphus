// diff_1365c.rhai - ROM-vs-C differential for the $1365C
// crossing detector, ported as sis_region_update. Stages the
// level word
// and the four position words, calls the entry, then asserts the
// class byte the walk picked. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1365c.rhai \
//     --machine marblemadness <roms>
//
// Call shape: link.w then movem.l of nine registers, so the one
// argument - the slot pointer - is at A6+8.
//
// Addresses the port carries as named cells but the ROM
// hardcodes: the LEVEL is the word at $400394 ($13668) - this
// file called it a state, which is the reading $400394 drew for
// months before it was pinned as the zero-based level - the
// transition table is $1EB16 ($13672), and the four position
// words are $400696, $400698, $40069A and $40069C ($13680 to
// $13694) - the first two being the same cells $2591A and
// $259B4 set to $FFFF.
//
// The table is ROM DATA, so it cannot be staged: this script
// reads it live and models the walk from whatever the ROM holds,
// with the four position words as the only inputs. $1EB16 holds
// six real pointers - one per level, 11 to 23 records each - and
// the seventh long is not a table, the same shape $2637A's
// $1EF1A has.
//
// What the entry does. If the current pair equals the new pair
// it returns at once. Otherwise it walks 6-byte records from the
// level's table. Each record is a signed x byte, a signed y
// byte, a limit byte and two class bytes.
//
// The sign of the FIRST byte picks the axis. Negative means the
// record is vertical: the span runs over x from the negation of
// that byte up to the limit, and the record is a candidate when
// the y byte matches either the current or the new y. Positive
// means horizontal: the span runs over y from the y byte to the
// limit, and the record is a candidate when the x byte matches
// either current or new x.
//
// A candidate transitions only when the NEW pair lies inside its
// span and the CURRENT pair does not - crossing in, not sitting
// still and not crossing out. Then the class comes from +3 or
// +4 depending on whether the moving coordinate was at or below
// the record's own byte, the slot's +$1B takes it, and unless
// that leaves +$1B where it started the requester runs.
//
// The walk ends on a record whose BOTH class bytes are $FF, and
// that test comes AFTER the transition test - so a terminator
// record can still transition if it matches.
//
// Scope. The finish arm (reached on a region of $FF), the level
// 3 region 4 arm and $13966 all run. None of them writes
// +$1B, so the class assertion holds across all of them; their
// own effects are their own beads, diff_13966 included.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared against
// Atari's rather than against itself (project-sisyphus-8mvb).
// This file predates the port and ran against the STOCK romset,
// where the entry patch is absent, so as committed it compared
// Atari with Atari and its vectors passed for that reason.
let m = open_lenient("marblemadness", "build/romset-mod");

const STATE = 0x400394;
const TAB = 0x1EB16;
const S696 = 0x400696;
const S698 = 0x400698;
const S69A = 0x40069A;
const S69C = 0x40069C;
const SLOT = 0x400900;

fn s8(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

fn stage(m, state, a1, a4, c0, c1, saved) {
    h::budget(m, 2);
    for i in 0..0xE2 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke16(m, 0x400394, state);
    h::poke16(m, 0x400696, a1);
    h::poke16(m, 0x400698, a4);
    h::poke16(m, 0x40069A, c0);
    h::poke16(m, 0x40069C, c1);
    h::poke8(m, 0x400900 + 0x1B, saved);
    h::arm_trap(m);
}

// The class the walk should leave in +$1B.
fn model(m, state, ra1, ra4, rc0, rc1, saved) {
    let a1 = s16(ra1);
    let a4 = s16(ra4);
    let c0 = s16(rc0);
    let c1 = s16(rc1);
    if a1 == c0 && a4 == c1 {
        return saved & 0xFF;
    }
    let base = h::rd32(m, 0x1EB16 + ((state * 4) & 0xFFFF));
    let at = base;
    let guard = 0;
    while guard < 64 {
        guard += 1;
        let d5 = s8(m.read(0, at));
        let d6raw = s8(m.read(0, at + 1));
        let lim = s8(m.read(0, at + 2));
        let d6 = if d6raw < 0 { -d6raw } else { d6raw };
        let d3 = 0;
        let local = 0;
        let hit = false;
        if d5 < 0 {
            d3 = 1;
            local = -d5;
            hit = d6 == a4 || d6 == c1;
        } else {
            d3 = 0;
            local = d6;
            hit = d5 == a1 || d5 == c0;
        }
        if hit {
            let found_cur = false;
            let found_new = false;
            let a = local;
            while a <= lim {
                let l6 = a;
                let l8 = a;
                if d3 == 1 { l8 = d6; } else { l6 = d5; }
                if l6 == a1 && l8 == a4 { found_cur = true; }
                if l6 == c0 && l8 == c1 { found_new = true; }
                a += 1;
            }
            if found_new && !found_cur {
                let take3 = if d3 == 1 { a4 <= d6 } else { a1 <= d5 };
                return if take3 { m.read(0, at + 3) }
                       else { m.read(0, at + 4) };
            }
        }
        if m.read(0, at + 3) == 0xFF && m.read(0, at + 4) == 0xFF {
            return saved & 0xFF;
        }
        at += 6;
    }
    throw "the model walked 64 records without a terminator";
}

fn check(m, label, state, a1, a4, c0, c1, saved) {
    let want = model(m, state, a1, a4, c0, c1, saved);
    stage(m, state, a1, a4, c0, c1, saved);
    h::plant(m, 0x401280, 0x1365C, label, 7, [0x400900]);
    let got = m.read(0, 0x400900 + 0x1B);
    if got != want {
        throw label + ": +$1B want " + want + " got " + got +
            " (state " + state + ", " + a1 + "," + a4 + " to " +
            c0 + "," + c1 + ", saved " + saved + ")";
    }
    got
}

h::arm_trap(m);

// T0: the standing-still early return. An equal pair returns
// with +$1B untouched, whatever the state.
let vectors = 0;
for state in 0..6 {
    for p in [[0, 0], [3, 4], [0x0A, 0x0B], [0xFFFF, 0xFFFF]] {
        let r = check(m, "1365c-still" + state, state, p[0], p[1],
                      p[0], p[1], 0x5A);
        if r != 0x5A {
            throw "an equal pair changed +$1B to " + r;
        }
        vectors += 1;
    }
}

// T1 and T2: vectors DERIVED FROM THE LIVE TABLE. Guessing a
// range does not work - the real records sit between 26 and 116
// on both axes, so a sweep over 0 to 10 fires nothing at all,
// which is how this script first failed. Instead, for every
// record of every level, build a move that crosses INTO its
// span from just outside: for a vertical record that is x from
// its low bound less one up to the bound with y on the record's
// own byte, and for a horizontal one the same on the other axis.
let classes = [];
let vclasses = [];
for state in 0..6 {
    let base = h::rd32(m, 0x1EB16 + state * 4);
    let at = base;
    let n = 0;
    while n < 30 {
        let d5 = s8(m.read(0, at));
        let d6raw = s8(m.read(0, at + 1));
        let lim = s8(m.read(0, at + 2));
        let d6 = if d6raw < 0 { -d6raw } else { d6raw };
        if d5 < 0 {
            // Vertical: span over x from -d5 to lim at y == d6.
            let lo = -d5;
            let r = check(m, "1365c-vin" + state + "-" + n, state,
                          lo - 1, d6, lo, d6, 0x5A);
            if r != 0x5A && !vclasses.contains(r) {
                vclasses.push(r);
            }
            // And in from the far end.
            let r2 = check(m, "1365c-vin2" + state + "-" + n, state,
                           lim + 1, d6, lim, d6, 0x5A);
            if r2 != 0x5A && !vclasses.contains(r2) {
                vclasses.push(r2);
            }
            // Crossing OUT must not transition on this record.
            check(m, "1365c-vout" + state + "-" + n, state, lo, d6,
                  lo - 1, d6, 0x5A);
            vectors += 3;
        } else {
            // Horizontal: span over y from d6 to lim at x == d5.
            let r = check(m, "1365c-hin" + state + "-" + n, state,
                          d5, d6 - 1, d5, d6, 0x5A);
            if r != 0x5A && !classes.contains(r) {
                classes.push(r);
            }
            let r2 = check(m, "1365c-hin2" + state + "-" + n, state,
                           d5, lim + 1, d5, lim, 0x5A);
            if r2 != 0x5A && !classes.contains(r2) {
                classes.push(r2);
            }
            check(m, "1365c-hout" + state + "-" + n, state, d5, d6,
                  d5, d6 - 1, 0x5A);
            vectors += 3;
        }
        if m.read(0, at + 3) == 0xFF && m.read(0, at + 4) == 0xFF {
            break;
        }
        at += 6;
        n += 1;
    }
}
if classes.len() < 2 {
    throw "the horizontal records produced " + classes.len() +
        " classes, too few to pin the walk";
}
if vclasses.len() < 2 {
    throw "the vertical records produced " + vclasses.len() +
        " classes";
}

// T3: a step along each axis across the whole real range, so
// the walk is driven past every record rather than only at the
// edges the records name.
for state in 0..6 {
    let y = 60;
    for x in 25..120 {
        check(m, "1365c-walkx" + state + "-" + x, state, x, y,
              x + 1, y, 0x5A);
        vectors += 1;
    }
}

// T4: the saved class matters - a transition to the class
// already in +$1B leaves it there and skips the requester, which
// is invisible in +$1B but must not change the answer.
for saved in [0, 1, 3, 4, 0xFF, 0x5A] {
    for state in 0..6 {
        check(m, "1365c-saved" + saved + "-" + state, state, 42,
              60, 43, 60, saved);
        vectors += 1;
    }
}

// T5: negative and large position words, through the signed
// word reads and the signed byte compares.
for p in [[0xFFFF, 0, 0, 0], [0, 0xFFFF, 0, 0],
          [0xFFFE, 0xFFFE, 0xFFFF, 0xFFFF],
          [0x7FFF, 0, 0x7FFE, 0], [0x8000, 0, 0x8001, 0],
          [0x1E, 0x1E, 0x1F, 0x1E], [60, 60, 61, 60],
          [43, 60, 44, 60]] {
    for state in 0..6 {
        check(m, "1365c-neg" + state + "-" + p[0], state, p[0],
              p[1], p[2], p[3], 0x5A);
        vectors += 1;
    }
}

// T6: an LCG sweep of SINGLE-STEP moves.
//
// This sweep is NOT the breadth instrument, and saying so is the
// point. Each record covers a single line - one exact y for a
// vertical record, one exact x for a horizontal one - so a
// random position almost never sits on one, and 200 random
// steps reach just one class. Random unrelated PAIRS reach two,
// and neither number means anything. The breadth here comes
// from T1 and T2, which derive their vectors from the live
// table and so cross every record deliberately; those carry the
// real guards. This sweep is kept because it drives the walk
// over combinations nobody chose and would catch a fault or a
// hang, and its class count is reported rather than asserted.
// T3: THE TILE CELLS ARE COMPARED SIGNED, and nothing above
// says so. $121FC plants $FFFF in sis_tile_x before the motion
// chain runs, so the value is one the game really produces, and
// the direction test at $13786 is a `cmpa.w` into A1 followed by
// `bgt`: sign-extended, so $FFFF compares as -1.
//
// MEASURED: masking the sign bit off in the port passed every
// other vector in this file. Level 0's fifth record is x = +65,
// |y| = 51, limit 58, below 0, above 3; a previous tile of
// (65, 51) sits on that line and a current tile of ($FFFF, 51)
// does not, so the record fires and the direction test reads
// sis_tile_x against 65. Signed that is -1 <= 65 and takes
// `below`; unsigned it is 65535 <= 65 and takes `above`. Atari's
// own code answers 0.
{
    let r = check(m, "1365c-sign", 0, 0xFFFF, 51, 65, 51, 0x5A);
    if r != 0 {
        throw "1365c-sign: the signed compare should take `below`, got " + r;
    }
    vectors += 1;
}

// AND THE Y CELL, which the vector above does not reach: that
// record is x-positive, so its direction test reads sis_tile_x
// and masking the sign off sis_tile_y passed it. MEASURED.
//
// Level 0's FIRST record is x = -43, y = 60, limit 54, below 0,
// above 1, so its line runs along x at a fixed y of 60 and the
// direction test reads sis_tile_y. A previous tile of (43, 60)
// is on it and a current tile of (43, $FFFF) is not.
{
    let r = check(m, "1365c-sign-y", 0, 43, 0xFFFF, 43, 60, 0x5A);
    if r != 0 {
        throw "1365c-sign-y: the signed compare should take `below`, got " + r;
    }
    vectors += 1;
}

let seed = 0x1365C;
let swept = [];
for v in 0..200 {
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let state = (seed >> 13) % 6;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let a1 = 25 + (seed >> 13) % 95;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let a4 = 25 + (seed >> 13) % 95;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let dir = (seed >> 13) % 4;
    let c0 = a1;
    let c1 = a4;
    if dir == 0 { c0 += 1; }
    else if dir == 1 { c0 -= 1; }
    else if dir == 2 { c1 += 1; }
    else { c1 -= 1; }
    let r = check(m, "1365c-lcg" + v, state, a1, a4, c0, c1, 0x5A);
    if r != 0x5A && !swept.contains(r) { swept.push(r); }
    vectors += 1;
}
if swept.is_empty() {
    throw "the step sweep never transitioned at all, which " +
        "means it is not reaching the table";
}

print("1365c ok: " + vectors + " vectors, " + classes.len() +
      " horizontal and " + vclasses.len() +
      " vertical classes from the live table, " + swept.len() +
      " on the step sweep (reported, not asserted)");
