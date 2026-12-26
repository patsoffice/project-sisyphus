// diff_1973c.rhai - ROM-vs-C differential for the $1973C chase,
// ported as sis_seek. Stages the enemy, the slot table and the
// collision map, calls the entry, then asserts the facing, the
// velocity pair and the restored position. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1973c.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of eight registers, so the one argument -
// the enemy slot pointer - is at SP+$24.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: the slot table base is $400018 ($19748) at stride
// $E2, and the count is the WORD at $400396 ($197D0), compared
// against a byte counter with a bne.
//
// NOT RNG-dependent, like $19692 and $198BC. The only draws in
// this family are in $1960E.
//
// PORT BUG this script's reading found, fixed in src/slots.c:
// $197D0 compares the walk's counter against the WORD at
// $400396, which is the same cell and the same loop shape
// sis_chase already uses. sis_seek read it as a BYTE through
// t->cnt, so on the real layout it would have seen the word's
// high half. The host fixture hid it by pointing t->cnt at a
// standalone byte; with the word read, that fixture walked past
// its own slot table and ASan caught it, which is how the cell's
// width got settled.
//
// What the entry does. Walk the slot table, skipping any slot
// whose +$18 is 0, and score each live one by the weighted gap
// to the enemy: the larger axis times $10, plus the smaller
// masked to 12 bits times 6, every step truncated to a word.
// The best under a starting bound of $140 wins. If NOTHING wins,
// the index stays 0 and the direction is taken against slot 0
// anyway - not skipped - which C1 pins.
//
// Then the direction ladder. A subtype of 7 at +$25 uses the
// finer quadrant form: the facing comes from comparing the two
// gaps shifted right 4, then 8 or 4 is added for the two
// negative-x quadrants, or 12 when the x gap is positive and
// the y gap is not. Any other subtype uses the coarse form and
// lands on 12, 8, 0 or 4. Either way it tails into $198BC.
//
// The score is $261BC's formula again, spelled the other way:
// $1979C does lsr.w #3 then mulu.w #3 on the already-times-$10
// value, which is the same number as the port's times-6 on the
// 12-bit mask because the times-$10 wraps in the word first.
//
// How the $198BC tail is handled. By equivalence, not by
// modelling: the script re-stages the enemy with the facing the
// ladder chose and calls $198BC directly, then requires the
// post-state to match what $1973C left. diff_198bc.rhai is what
// pins $198BC itself.

import "mach" as h;

const SLOT = 0x400900;
const BASE = 0x400018;
const NSLOTS = 0x400396;
const STRIDE = 0xE2;

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

fn wabs(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return (0x10000 - w) & 0xFFFF; }
    w
}

// tab is a list of [live, x, y] in integer positions; st is
// [sub, facing, px, py].
fn stage(m, tab, st) {
    h::budget(m, 4);
    for i in 0..9 {
        let rec = 0x401890 + i * 0x28;
        for j in 0..0x28 {
            h::poke8(m, rec + j, 0);
        }
    }
    h::poke16(m, 0x400396, tab.len());
    // Clear FOUR slots whatever the count. With a count of 0 the
    // walk never runs and the best-slot pointer stays at the
    // table base, so the direction is taken against slot 0's
    // bytes - which have to be staged even when the table is
    // nominally empty, or the answer comes from leftover RAM.
    for i in 0..4 {
        let at = 0x400018 + i * 0xE2;
        for j in 0..0xE2 {
            h::poke8(m, at + j, 0);
        }
    }
    for i in 0..tab.len() {
        let at = 0x400018 + i * 0xE2;
        h::poke8(m, at + 0x18, tab[i][0]);
        h::poke16(m, at + 0x0C, tab[i][1]);
        h::poke16(m, at + 0x10, tab[i][2]);
    }
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x25, st[0]);
    h::poke8(m, 0x400900 + 0x26, st[1]);
    h::poke32(m, 0x400900 + 0x0C, (st[2] << 16) & 0xFFFFFFFF);
    h::poke32(m, 0x400900 + 0x10, (st[3] << 16) & 0xFFFFFFFF);
    // The slot table runs over $400160.
    h::arm_trap(m);
}

// The facing the ladder should choose.
fn choose(tab, st) {
    let best = 0x140;
    let bi = 0;
    let px = st[2];
    let py = st[3];
    for i in 0..tab.len() {
        if (tab[i][0] & 0xFF) == 0 { continue; }
        let ux = wabs(s16(px) - s16(tab[i][1]));
        let uy = wabs(s16(py) - s16(tab[i][2]));
        let ax = (ux * 0x10) & 0xFFFF;
        let ay = (uy * 0x10) & 0xFFFF;
        let mm = 0;
        if ax < ay {
            mm = (ay + (((ux & 0xFFF) * 6) & 0xFFFF)) & 0xFFFF;
        } else {
            mm = (ax + (((uy & 0xFFF) * 6) & 0xFFFF)) & 0xFFFF;
        }
        if mm < best {
            best = mm;
            bi = i;
        }
    }
    // The direction is taken against the best slot, which is
    // slot 0 when nothing beat the bound.
    let bx = if tab.len() > 0 { tab[bi][1] } else { 0 };
    let by = if tab.len() > 0 { tab[bi][2] } else { 0 };
    let sdx = s16(s16(px) - s16(bx));
    let sdy = s16(s16(py) - s16(by));

    let f = 0;
    if (st[0] & 0xFF) == 7 {
        let ax = if sdx < 0 { -sdx } else { sdx };
        let ay = if sdy < 0 { -sdy } else { sdy };
        let q = (ay & 0xFFFF) >> 4;
        if q == 0 { f = 0; }
        else if q < ((ax & 0xFFFF) >> 4) { f = 1; }
        else if ((ax & 0xFFFF) >> 4) < q { f = 3; }
        else { f = 2; }
        if sdx < 1 || sdy > -1 {
            if sdx < 0 && sdy < 0 { f = (f + 8) & 0xFF; }
            else if sdx < 0 && sdy > 0 { f = (f + 4) & 0xFF; }
        } else {
            f = (f + 12) & 0xFF;
        }
    } else {
        let d = sdy >> 4;
        if d < 1 {
            if d < 0 { f = 12; }
            else if (sdx >> 4) < 1 { f = 8; }
            else { f = 0; }
        } else {
            f = 4;
        }
    }
    [f, bi]
}

fn check(m, label, tab, st) {
    let want = choose(tab, st);

    // What $198BC does from that chosen facing.
    stage(m, tab, [st[0], want[0], st[2], st[3]]);
    h::plant(m, 0x401280, 0x198BC, label + "-tail", 6, [0x400900]);
    let via = [m.read(0, 0x400900 + 0x26), h::rd32(m, 0x400900),
               h::rd32(m, 0x400900 + 4),
               h::rd32(m, 0x400900 + 0x0C),
               h::rd32(m, 0x400900 + 0x10)];

    stage(m, tab, st);
    h::plant(m, 0x401280, 0x1973C, label, 6, [0x400900]);
    let got = [m.read(0, 0x400900 + 0x26), h::rd32(m, 0x400900),
               h::rd32(m, 0x400900 + 4),
               h::rd32(m, 0x400900 + 0x0C),
               h::rd32(m, 0x400900 + 0x10)];

    let names = ["+$26", "+0", "+4", "+$0C", "+$10"];
    for i in 0..5 {
        if got[i] != via[i] {
            throw label + ": " + names[i] + " came back " + got[i] +
                " from $1973C but " + via[i] +
                " from $198BC on the chosen facing " + want[0] +
                " (best slot " + want[1] + ", state " + st + ")";
        }
    }
    if got[3] != ((st[2] << 16) & 0xFFFFFFFF) ||
        got[4] != ((st[3] << 16) & 0xFFFFFFFF) {
        throw label + ": the position was not restored";
    }
    [want[0], want[1]]
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1973C is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// An open cell for the tail to succeed in, found the way
// diff_19692.rhai finds it.
fn here(m, px, py) {
    for i in 0..9 {
        let rec = 0x401890 + i * 0x28;
        for j in 0..0x28 {
            h::poke8(m, rec + j, 0);
        }
    }
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke32(m, 0x400900 + 0x0C, (px << 16) & 0xFFFFFFFF);
    h::poke32(m, 0x400900 + 0x10, (py << 16) & 0xFFFFFFFF);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x1937C, "1973c-here", 6, [0x400900]) != 0
}

h::budget(m, 4);
let px = -1;
let py = -1;
for cy in 0..16 {
    if px >= 0 { break; }
    for cx in 0..16 {
        h::budget(m, 4);
        let x = 0x2C8 + cx * 8;
        let y = 0x2D0 + cy * 8;
        if !here(m, x, y) {
            px = x;
            py = y;
            break;
        }
    }
}
if px < 0 {
    throw "no in-grid cell came back open";
}

// C0: one live slot in each of the eight directions around the
// enemy, for both ladders.
let vectors = 0;
let coarse = [];
let fine = [];
for d in [[16, 0], [16, 16], [0, 16], [-16, 16], [-16, 0],
          [-16, -16], [0, -16], [16, -16]] {
    let tab = [[1, px + d[0], py + d[1]]];
    let a = check(m, "1973c-c" + d[0] + "x" + d[1], tab,
                  [0, 0, px, py]);
    if !coarse.contains(a[0]) { coarse.push(a[0]); }
    let b = check(m, "1973c-f" + d[0] + "x" + d[1], tab,
                  [7, 0, px, py]);
    if !fine.contains(b[0]) { fine.push(b[0]); }
    vectors += 2;
}
if coarse.len() < 3 {
    throw "the coarse ladder reached only " + coarse.len() +
        " facings over eight directions";
}
if fine.len() <= coarse.len() {
    throw "the fine ladder reached " + fine.len() +
        " facings and the coarse one " + coarse.len() +
        ", so the subtype-7 quadrant form is unproven";
}

// C1: NOTHING WINS. Every live slot further than the $140 bound,
// so the index stays 0 and the direction is taken against slot 0
// regardless - which is what makes the bound's failure visible.
let far = [[1, px + 0x400, py + 0x400], [1, px + 0x500, py]];
let r = check(m, "1973c-nowin", far, [0, 0, px, py]);
if r[1] != 0 {
    throw "a table with nothing under the bound picked slot " +
        r[1];
}
// A dead slot 0 with a live far slot: the index still stays 0,
// so the direction is taken against a DEAD slot's position.
let mixed = [[0, px, py], [1, px + 0x400, py + 0x400]];
let r2 = check(m, "1973c-deadzero", mixed, [0, 0, px, py]);
if r2[1] != 0 {
    throw "the dead-slot-0 vector picked slot " + r2[1];
}
vectors += 2;

// C2: an empty table. The count is 0, so the walk never runs,
// the best-slot pointer stays at the table base, and the
// direction is taken against slot 0's staged bytes - which the
// fixture zeroes, so the gap is the enemy's own position.
check(m, "1973c-empty", [], [0, 0, px, py]);
check(m, "1973c-empty7", [], [7, 0, px, py]);
vectors += 2;

// C3: the walk skips dead slots and keeps the CLOSEST, not the
// last. Three slots at increasing distance in both orders, all
// of them UNDER the bound - a pure-x gap scores the gap times
// $10, so the gaps have to stay below $14 for the choice to be
// between competitors rather than against the bound.
let near_first = [[1, px + 8, py], [1, px + 0x10, py],
                  [1, px + 0x12, py]];
let near_last = [[1, px + 0x12, py], [1, px + 0x10, py],
                 [1, px + 8, py]];
let a = check(m, "1973c-nearfirst", near_first, [0, 0, px, py]);
if a[1] != 0 {
    throw "the closest-first table picked slot " + a[1];
}
let b = check(m, "1973c-nearlast", near_last, [0, 0, px, py]);
if b[1] != 2 {
    throw "the closest-last table picked slot " + b[1];
}
let c = check(m, "1973c-skipdead",
              [[0, px + 8, py], [1, px + 0x10, py]],
              [0, 0, px, py]);
if c[1] != 1 {
    throw "a dead nearer slot was still picked";
}
vectors += 3;

// C4: the bound is strict and starts at $140, so a gap scoring
// exactly $140 loses. The score for a pure-x gap is the gap
// times $10, so a gap of $14 scores $140 and a gap of $13
// scores $130.
let at = check(m, "1973c-bound", [[1, px + 0x14, py]],
               [0, 0, px, py]);
let under = check(m, "1973c-under", [[1, px + 0x13, py]],
                  [0, 0, px, py]);
if at[1] != 0 || under[1] != 0 {
    throw "the bound probes did not both land on slot 0";
}
// With a second slot behind them the bound becomes visible: the
// one at $140 cannot displace slot 0, the one at $130 can.
let v1 = check(m, "1973c-bound2",
               [[0, px, py], [1, px + 0x14, py]], [0, 0, px, py]);
if v1[1] != 0 {
    throw "a gap scoring exactly $140 won, so the bound is not " +
        "strict";
}
let v2 = check(m, "1973c-under2",
               [[0, px, py], [1, px + 0x13, py]], [0, 0, px, py]);
if v2[1] != 1 {
    throw "a gap scoring $130 did not win";
}
vectors += 4;

// C5: a sweep over the table and the enemy, so the score and the
// ladder are exercised more widely than the eight directions.
let seed = 0x1973C;
let faces = [];
for v in 0..90 {
    let tab = [];
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let n = 1 + ((seed >> 13) % 3);
    for k in 0..n {
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
        let live = (seed >> 13) & 1;
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
        let x = px + (((seed >> 11) % 0x200) - 0x100);
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
        let y = py + (((seed >> 11) % 0x200) - 0x100);
        tab.push([live, x & 0xFFFF, y & 0xFFFF]);
    }
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let sub = if ((seed >> 13) & 1) == 0 { 0 } else { 7 };
    let s = check(m, "1973c-lcg" + v, tab, [sub, 0, px, py]);
    if !faces.contains(s[0]) { faces.push(s[0]); }
    vectors += 1;
}
if faces.len() < 6 {
    throw "the sweep reached only " + faces.len() + " facings";
}

print("1973c ok: " + vectors + " vectors at " + px + "," + py +
      ", coarse " + coarse.len() + " and fine " + fine.len() +
      " facings, sweep " + faces.len());
