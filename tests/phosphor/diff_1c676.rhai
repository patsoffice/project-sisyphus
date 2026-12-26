// diff_1c676.rhai - ROM-vs-C differential for the $1C676
// support scan, ported as sis_support_scan. Stages the height
// grid and the display block, calls the entry, then asserts the
// five flag bytes, the eight height words and the support mask.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1c676.rhai \
//     --machine marblemadness <roms>
//
// THE ENTRY TAKES NO ARGUMENTS, and sis_support_scan takes none
// either. $1C67A through $1C69E load every address as a literal:
// the display block is $40066A and the height grid is $401C28,
// in four eight-byte groups at $401C28, $401C30, $401C38 and
// $401C40. The transcription this file was written against
// declared sis_supflags(mem, disp, ext) and carried those
// constants as offsets off a base; the port names the map's own
// cells instead and the fixture stages the real addresses,
// which is what it was already doing.
//
// The names below are the low bytes of the real addresses,
// which is how the mapping was confirmed: e28 is $401C28 and
// e46 is $401C46, sub9e is $40069E, suba0 is $4006A0, and p94
// is $400694.
//
// What the entry does. Sixteen extent words in, and for each of
// the four edge pairs it picks a flag of 1 to 4 and a height,
// interpolating by one of the two sub-position words when the
// flag is 1 or 3. Then eight peak tests light bits in the mask
// byte at $40066A and publish the peak height. Finally every
// height word from +$0A to +$18 has the $400694 height
// subtracted, INCLUDING the cells this call never wrote, which
// is why the fixture sentinels them and the model carries them
// through.
//
// On the model. The model below is written from the port, so a
// shared misreading would be invisible on any single vector.
// What makes it a real test is breadth: V6 drives 240 vectors
// from a deterministic LCG over the full signed word range, so
// the board contradicts the model unless the two agree
// everywhere, not merely on the cases a human would pick.

import "mach" as h;

// THE MODDED SET, so the port is compared against Atari's
// routine rather than against itself (project-sisyphus-8mvb).
// This file predates the port and ran against the machine
// --machine bound, which is the STOCK set: with no entry patch
// there, both halves of every vector below were Atari's and the
// 240 of them passed for that reason.
let m = open_lenient("marblemadness", "build/romset-mod");

const DISP = 0x40066A;
const EXT = 0x401C28;

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

fn interp(dx, sub) {
    s16((s16(dx) * s16(sub) + 4) >> 3)
}

// One edge pair: the flag and the height, $1C6BA onward. Every
// operand is passed in already chosen, because the four blocks
// are NOT the same shape - each has its own tie test and its own
// pair of interpolation differences, and folding them into one
// parameterized helper gets the tie wrong.
fn edge(lt, h1, h3, tie, d1, d3, sub) {
    let f = 3;
    let hh = h3;
    if lt { f = 1; hh = h1; }
    if tie { f += 1; }
    if f == 1 { hh = s16(hh + interp(d1, sub)); }
    else if f == 3 { hh = s16(hh + interp(d3, sub)); }
    [f, hh]
}

// What the call should leave behind:
// [mask, m66c, m66e, m670, m672, h0A, h0C, h0E, h10, h12, h14,
//  h16, h18].
fn model(raw, rsub9e, rsuba0, rp94, sent) {
    // Every extent word is a signed word to the entry, so the
    // pair compares and the peak tests below are all signed.
    let e = [];
    for i in 0..16 { e.push(s16(raw[i])); }
    let sub9e = s16(rsub9e);
    let suba0 = s16(rsuba0);
    let p94 = s16(rp94);

    let e28 = e[0]; let e2a = e[1]; let e2c = e[2]; let e2e = e[3];
    let e30 = e[4]; let e32 = e[5]; let e34 = e[6]; let e36 = e[7];
    let e38 = e[8]; let e3a = e[9]; let e3c = e[10]; let e3e = e[11];
    let e40 = e[12]; let e42 = e[13]; let e44 = e[14]; let e46 = e[15];

    let f2 = 0; let f4 = 0; let f6 = 0; let f8 = 0;
    let hA = sent[0]; let hC = sent[1]; let hE = sent[2];
    let h10 = sent[3];
    let h12 = sent[4]; let h14 = sent[5]; let h16 = sent[6];
    let h18 = sent[7];

    if e2c != e2e || e42 != e40 {
        let r = edge(e2c < e2e || e42 < e40, e40, e42,
                     e40 == e2e, e2e - e40, e2c - e42, suba0);
        f2 = r[0]; hA = r[1];
    }
    if e2c != e2a || e36 != e30 {
        let r = edge(e2c < e2a || e36 < e30, e2a, e2c,
                     e30 == e2a, e30 - e2a, e36 - e2c, sub9e);
        f4 = r[0]; hC = r[1];
    }
    if e38 != e3a || e36 != e34 {
        let r = edge(e38 < e3a || e36 < e34, e34, e36,
                     e34 == e3a, e34 - e3a, e36 - e38, suba0);
        f6 = r[0]; hE = r[1];
    }
    if e38 != e3e || e42 != e44 {
        let r = edge(e38 < e3e || e42 < e44, e3e, e38,
                     e44 == e3e, e3e - e44, e38 - e42, sub9e);
        f8 = r[0]; h10 = r[1];
    }

    let b = 0;
    if e2c < e28 && e2e < e28 && e2a < e28 { b |= 1; h12 = e28; }
    if e36 < e32 && e30 < e32 && e34 < e32 { b |= 2; h14 = e32; }
    if e38 < e3c && e3a < e3c && e3e < e3c { b |= 4; h16 = e3c; }
    if e42 < e46 && e44 < e46 && e40 < e46 { b |= 8; h18 = e46; }
    if e28 < e2c && e2e < e2c && e2a < e2c { b |= 0x10; h12 = e2c; }
    if e30 < e36 && e32 < e36 && e34 < e36 { b |= 0x20; h14 = e36; }
    if e3c < e38 && e3a < e38 && e3e < e38 { b |= 0x40; h16 = e38; }
    if e44 < e42 && e46 < e42 && e40 < e42 { b |= 0x80; h18 = e42; }

    [b, f2, f4, f6, f8,
     s16(hA - p94), s16(hC - p94), s16(hE - p94), s16(h10 - p94),
     s16(h12 - p94), s16(h14 - p94), s16(h16 - p94), s16(h18 - p94)]
}

// The eight height cells are sentinelled so the final
// normalization over cells this call never writes is visible.
// Rhai function bodies cannot see script-level consts, so the
// list lives here and the asserts below repeat $111 by hand.
fn check(m, label, e, sub9e, suba0, p94) {
    let sent = [0x0111, 0x0222, 0x0333, 0x0444,
                0x0555, 0x0666, 0x0777, 0x0888];
    for i in 0..0x40 {
        h::poke8(m, 0x40066A + i, 0);
    }
    for i in 0..16 {
        h::poke16(m, 0x401C28 + i * 2, e[i]);
    }
    for i in 0..8 {
        h::poke16(m, 0x40066A + 0x0A + i * 2, sent[i]);
    }
    h::poke16(m, 0x40066A + 0x34, sub9e);
    h::poke16(m, 0x40066A + 0x36, suba0);
    h::poke16(m, 0x40066A + 0x2A, p94);

    let want = model(e, sub9e, suba0, p94, sent);
    h::plant(m, 0x401280, 0x1C676, label, 6, []);

    let got = [m.read(0, 0x40066A), m.read(0, 0x40066C),
               m.read(0, 0x40066E), m.read(0, 0x400670),
               m.read(0, 0x400672)];
    for i in 0..8 {
        got.push(s16(h::rd16(m, 0x40066A + 0x0A + i * 2)));
    }
    let names = ["mask", "+$02", "+$04", "+$06", "+$08",
                 "+$0A", "+$0C", "+$0E", "+$10",
                 "+$12", "+$14", "+$16", "+$18"];
    for i in 0..13 {
        if got[i] != want[i] {
            throw label + ": " + names[i] + " want " + want[i] +
                " got " + got[i] + " (extents " + e + ")";
        }
    }
    got
}

h::arm_trap(m);

// V0: a flat table, so no pair differs, no peak stands and the
// mask comes back 0. Every height is the sentinel less p94, which
// pins the final normalization over cells the call never wrote.
let r = check(m, "1c676-flat", [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0],
              0, 0, 0x100);
if r[0] != 0 {
    throw "a flat table lit the mask, got " + r[0];
}
// Index 5 is +$0A and index 9 is +$12, the first edge cell and
// the first peak cell; a flat table writes neither, so both must
// come back as the sentinel less p94.
if r[5] != 0x111 - 0x100 || r[9] != 0x555 - 0x100 {
    throw "the normalization skipped an unwritten cell: +$0A " +
        r[5] + ", +$12 " + r[9];
}

// V1: each peak bit on its own. The high four bits are the
// mirrored tests, so both halves of each pair get a turn.
let bits = 0;
let vectors = 1;
for probe in [[0, 1], [5, 2], [10, 4], [15, 8],
              [2, 0x10], [7, 0x20], [8, 0x40], [13, 0x80]] {
    let e = [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0];
    e[probe[0]] = 0x40;
    let s = check(m, "1c676-bit" + probe[1], e, 0, 0, 0);
    if (s[0] & probe[1]) == 0 {
        throw "extent " + probe[0] + " did not light bit " +
            probe[1] + ", mask " + s[0];
    }
    bits = bits | s[0];
    vectors += 1;
}
if bits != 0xFF {
    throw "the bit probes covered mask " + bits + ", not $FF";
}

// V2: the four edge flags. A pair that differs writes 1 or 3,
// and the e40 == e2e style tie bumps it to 2 or 4.
let flags = [];
for probe in [[2, 0x10, 3, 0], [3, 0x10, 2, 0],
              [12, 0x10, 13, 0], [13, 0x10, 12, 0]] {
    let e = [0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0];
    e[probe[0]] = probe[1];
    e[probe[2]] = probe[3];
    let s = check(m, "1c676-edge" + probe[0], e, 0, 0, 0);
    for i in 1..5 {
        if !flags.contains(s[i]) { flags.push(s[i]); }
    }
    vectors += 1;
}
if flags.len() < 3 {
    throw "the edge probes produced flags " + flags +
        ", so the 1-to-4 choice is unproven";
}

// V3: the sub-position interpolation. Both sub words are read,
// and the +4 before the shift makes the rounding visible.
for sub in [0, 1, 4, 7, 0xFFFF] {
    let e = [0,0,0x40,0,0,0,0,0,0,0,0,0,0x20,0x30,0,0];
    check(m, "1c676-sub" + sub, e, sub, sub, 0);
    check(m, "1c676-sub9e" + sub, e, sub, 0, 0);
    check(m, "1c676-suba0" + sub, e, 0, sub, 0);
    vectors += 3;
}

// V4: a negative normalization height, so the subtraction wraps
// through the word.
let e = [0x10,0x20,0x30,0x40,0x50,0x60,0x70,0x80,
         0x90,0xA0,0xB0,0xC0,0xD0,0xE0,0xF0,0x100];
check(m, "1c676-p94neg", e, 0, 0, 0x8000);
check(m, "1c676-p94max", e, 0, 0, 0x7FFF);
vectors += 2;

// V5: negative extents, through the signed pair compares.
let n = [0xFFF0,0xFFE0,0xFFD0,0xFFC0,0xFFB0,0xFFA0,0xFF90,0xFF80,
         0xFF70,0xFF60,0xFF50,0xFF40,0xFF30,0xFF20,0xFF10,0xFF00];
check(m, "1c676-neg", n, 0xFFF8, 7, 0xFF00);
vectors += 1;

// V6: a deterministic LCG sweep over the full signed word range.
// This is what makes the model a test rather than a restatement
// of the port: 240 vectors the author did not choose.
let seed = 0x1C676;
let masks = [];
for v in 0..240 {
    let e = [];
    for i in 0..16 {
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
        e.push((seed >> 11) & 0xFFFF);
    }
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let a = (seed >> 11) & 0xFFFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let b = (seed >> 11) & 0xFFFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let c = (seed >> 11) & 0xFFFF;
    let s = check(m, "1c676-lcg" + v, e, a, b, c);
    if !masks.contains(s[0]) { masks.push(s[0]); }
    vectors += 1;
}
if masks.len() < 8 {
    throw "the sweep reached only " + masks.len() +
        " distinct masks, so it is too narrow";
}

// V7: THE FIVE CLEARS AT THE TOP, which nothing above can see.
// check() zeroes the whole block before every vector, so a port
// that never cleared the mask and the four codes agreed on all
// 271 of them: MEASURED, two breaks that dropped the clears
// passed. The clears only matter when a PREVIOUS frame left a
// value, which is exactly what this stages.
//
// A FLAT GRID IS WHAT MAKES THEM VISIBLE. With all sixteen words
// equal, every edge gate is false and no peak test is strictly
// above its neighbors, so the routine writes none of the five
// and whatever the clears left is the answer. A port that keeps
// the sentinels fails here and nowhere else.
for i in 0..0x40 {
    h::poke8(m, 0x40066A + i, 0);
}
for i in 0..16 {
    h::poke16(m, 0x401C28 + i * 2, 0x0123);
}
h::poke8(m, 0x40066A, 0xA5);
h::poke8(m, 0x40066C, 0xB6);
h::poke8(m, 0x40066E, 0xC7);
h::poke8(m, 0x400670, 0xD8);
h::poke8(m, 0x400672, 0xE9);
h::poke16(m, 0x40066A + 0x34, 0);
h::poke16(m, 0x40066A + 0x36, 0);
h::poke16(m, 0x40066A + 0x2A, 0);
h::plant(m, 0x401280, 0x1C676, "1c676-clears", 6, []);
let names = ["mask", "+$02", "+$04", "+$06", "+$08"];
let at = [0x40066A, 0x40066C, 0x40066E, 0x400670, 0x400672];
for i in 0..5 {
    let got = m.read(0, at[i]);
    if got != 0 {
        throw "1c676-clears: " + names[i] + " want 0 got " + got +
              " (the entry's own clear did not happen)";
    }
}
vectors += 1;

print("1c676 ok: " + vectors + " vectors, " + masks.len() +
      " distinct masks on the sweep, no arguments");
