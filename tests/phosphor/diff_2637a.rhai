// diff_2637a.rhai - ROM-vs-C differential for the $2637A nearest
// spawn search, ported as sis_rnear. Stages the slot, calls the
// entry, then asserts the published point and class against a
// model built from the live ROM table. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_2637a.rhai \
//     --machine marblemadness <roms>
//
// The entry walks the spawn table the live $1EF1A pointer table
// names for the state word at $400394. Entries are four bytes -
// an x tile, a y tile and a class - and the walk ends on an x of
// $FF. Only entries whose class byte matches the slot's +0x1D are
// considered. Each is scored against the slot's tile pair at
// +0x32 and +0x34, gated by the $17CB8 proximity scan, and the
// best publishes its point to $400462 and $400466 and its class
// to $400472.
//
// The published point is not the table entry: it is the tile byte
// times 8 plus 4, so the table holds tiles and the result is a
// position. The score's inputs stay in tiles.
//
// The score is the larger weighted axis plus three times the
// smaller weighted axis shifted right by three, every step
// truncated to a word. The port spells the second term as
// 3 * (uint16_t)(x * 16 >> 3), which is the same number as
// (x & $FFF) * 2 * 3 because the times-$10 wraps in the word
// before the shift; the vectors below stay inside $FFF so the
// two spellings cannot be told apart here.
//
// The $17CB8 gate is diff_prox.rhai's subject. Here the record
// count at $400396 is staged to 0 so that scan finds nothing and
// answers 0, leaving every class-matching entry eligible. That
// isolates the search from the gate.
//
// The running best starts at $300, so a table whose every match
// scores at or above that publishes nothing, which N5 pins by
// leaving the published cells untouched.
//
// Not pinned here: the port sign-extends the slot's class byte
// but zero-extends the table's, so a slot class of $80 or over
// can never match. Every class byte in all six live tables is
// $23 or under, so no staging reaches that asymmetry from the
// board; test_respawn.c is the only place it is covered.

import "mach" as h;

const SLOT = 0x400900;
const STATE = 0x400394;
const COUNT = 0x400396;
const PTAB = 0x1EF1A;
const OUTX = 0x400462;
const OUTY = 0x400466;
const OUTC = 0x400472;

fn s16(v) {
    if v > 0x7FFF { return v - 0x10000; }
    v
}

fn wabs(v) {
    let w = v & 0xFFFF;
    if s16(w) < 0 { return (-s16(w)) & 0xFFFF; }
    w
}

fn score(tx, ty, ex, ey) {
    let xp = (wabs(tx - ex) * 0x10) & 0xFFFF;
    let xq = (wabs(ty - ey) * 0x10) & 0xFFFF;
    if xp <= xq {
        return xq + 3 * (xp >> 3);
    }
    xp + 3 * (xq >> 3)
}

// Stage a slot asking for `cls` from the tile at (tx, ty) on
// level `lvl`, with no records so the proximity gate is open.
fn stage(m, lvl, cls, tx, ty) {
    for i in 0..0x60 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke16(m, 0x400394, lvl);
    h::poke16(m, 0x400396, 0);
    h::poke8(m, 0x400900 + 0x1D, cls);
    h::poke16(m, 0x400900 + 0x32, tx);
    h::poke16(m, 0x400900 + 0x34, ty);
    h::poke32(m, 0x400462, 0x5A5A5A5A);
    h::poke32(m, 0x400466, 0x5A5A5A5A);
    h::poke8(m, 0x400472, 0x5A);
}

// The same walk the entry makes, over the same live bytes.
fn model(m, lvl, cls, tx, ty) {
    let at = h::rd32(m, 0x1EF1A + ((lvl * 4) & 0xFFFF));
    let best = 0x300;
    let out = [];
    while m.read(0, at) != 0xFF {
        if m.read(0, at + 2) == cls {
            let sc = score(tx, ty, m.read(0, at), m.read(0, at + 1));
            if sc < best {
                best = sc;
                out = [m.read(0, at) * 8 + 4, m.read(0, at + 1) * 8 + 4,
                       m.read(0, at + 2)];
            }
        }
        at += 4;
    }
    out
}

fn check(m, label, lvl, cls, tx, ty) {
    // Up to 159 entries and a $17CB8 call per match, so a
    // vector costs a visible slice of a frame and 71 of them
    // outrun the watchdog.
    h::budget(m, 5);
    stage(m, lvl, cls, tx, ty);
    let want = model(m, lvl, cls, tx, ty);
    h::plant(m, 0x401280, 0x2637A, label, 6, [0x400900]);

    if want.is_empty() {
        if h::rd32(m, 0x400462) != 0x5A5A5A5A ||
            h::rd32(m, 0x400466) != 0x5A5A5A5A ||
            m.read(0, 0x400472) != 0x5A {
            throw label + ": published with no match under the start";
        }
        return false;
    }
    if h::rd32(m, 0x400462) != want[0] {
        throw label + ": $400462 want " + want[0] + " got " +
            h::rd32(m, 0x400462);
    }
    if h::rd32(m, 0x400466) != want[1] {
        throw label + ": $400466 want " + want[1] + " got " +
            h::rd32(m, 0x400466);
    }
    if m.read(0, 0x400472) != want[2] {
        throw label + ": $400472 want " + want[2] + " got " +
            m.read(0, 0x400472);
    }
    true
}

// The class bytes level `lvl`'s table actually carries.
fn classes(m, lvl) {
    let at = h::rd32(m, 0x1EF1A + ((lvl * 4) & 0xFFFF));
    let seen = [];
    while m.read(0, at) != 0xFF {
        let c = m.read(0, at + 2);
        if !seen.contains(c) { seen.push(c); }
        at += 4;
    }
    seen
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $2637A is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// N0: every class every live table carries, searched from the
// tile origin. Six levels; $1EF1A's seventh long is not a table.
let hits = 0;
let misses = 0;
let vectors = 0;
for lvl in 0..6 {
    for cls in classes(m, lvl) {
        if check(m, "2637a-l" + lvl + "c" + cls, lvl, cls, 0, 0) {
            hits += 1;
        } else {
            misses += 1;
        }
        vectors += 1;
    }
}
if hits == 0 {
    throw "no vector published, so the publish path is unproven";
}
if misses == 0 {
    throw "no vector held, so the $300 start bound is unproven";
}

// N1: the slot walked across level 3's tiles, which has the
// densest table, so the winner changes under the score.
let seen = [];
for step in 0..12 {
    let tx = step * 10;
    let ty = 0x40 - step * 4;
    check(m, "2637a-walk" + step, 3, 2, tx, ty);
    let at = h::rd32(m, 0x400462);
    if !seen.contains(at) { seen.push(at); }
    vectors += 1;
}
if seen.len() < 2 {
    throw "the walk never changed the winner, so the score is unproven";
}

// N2: a class no table carries publishes nothing.
check(m, "2637a-noclass", 0, 0x7E, 0, 0);

// N3: the class is matched on the whole byte, so a neighbour of
// a live class still finds nothing when the table lacks it.
check(m, "2637a-class13", 0, 0x0D, 0, 0);

// N4: the slot far from every entry leaves the start bound
// standing, so nothing publishes.
check(m, "2637a-far", 3, 2, 0x7F00, 0x7F00);

// N5: a negative tile pair, through the word absolute.
check(m, "2637a-neg", 3, 2, 0xFFF0, 0xFFF8);

print("2637a ok: " + vectors + " vectors (" + hits +
      " published, " + misses + " held), " + seen.len() +
      " distinct winners on the walk");
