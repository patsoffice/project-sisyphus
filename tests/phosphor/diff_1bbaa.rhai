// diff_1bbaa.rhai - ROM-vs-C differential for the $1BBAA
// slot-loop guard leaf. Pokes the live threshold and
// class tables with scratch slots, calls the entry, then
// asserts the flag plus the +0xCB marks. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1bbaa.rhai \
//     --machine marblemadness <roms>
//
// No boot is needed or wanted. $1BBAA takes no arguments.
// Every case re-pokes each byte the guard reads: the latch,
// the roll the threshold is compared against, the count, and
// both slots.
//
// BOTH LEGS. $1BBAA is substituted, so a run on the stock set
// compares Atari's code with itself. The three tables stay
// LIVE on both: sis_markodds, sis_markregion and
// sis_markregtab are read at Atari's addresses, so a port
// that indexed any of them differently diverges here rather
// than agreeing with a staged copy of its own reading.
//
// State 4 reads the live $24A94 threshold 0x7D against
// the zeroed compare and the live $24AA8 list (14,
// first byte non--1), so the fire path runs over live
// tables.

import "mach" as h;

const TRAP = 0x400160;
const STK = 0x400190;
const S0 = 0x400018;
const S1 = 0x4000FA;

// Call the $1BBAA entry with no arguments.
fn call_1bbaa(m) {
    h::plant(m, 0x400190, 0x1BBAA, "1bbaa", 5, []);
}


// Shared zeroing: the latch, the roll, the count, the level,
// and both slots the guard scans.
fn zero_all(m) {
    m.poke(0, 0x40076C, 0);
    m.poke(0, 0x400444, 0);
    h::poke16(m, 0x400396, 0);
    h::poke16(m, 0x400394, 0);
    m.poke(0, 0x400018 + 0x18, 0);
    m.poke(0, 0x400018 + 0x1A, 0);
    m.poke(0, 0x400018 + 0x1B, 0);
    h::poke16(m, 0x400018 + 0x6A, 0);
    m.poke(0, 0x400018 + 0xCB, 0);
    m.poke(0, 0x4000FA + 0x18, 0);
    m.poke(0, 0x4000FA + 0x1A, 0);
    m.poke(0, 0x4000FA + 0x1B, 0);
    h::poke16(m, 0x4000FA + 0x6A, 0);
    m.poke(0, 0x4000FA + 0xCB, 0);
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported {
        mm.load_elf("build/rom3.elf");
    }
    mm
}

// One probe: stage the two slots, call, and report the latch
// and both marks so the caller can compare whole outcomes.
fn probe(m, lv, cnt, arm, roll, st0, md0, rg0, cl0, st1, md1, rg1, cl1) {
    zero_all(m);
    m.poke(0, 0x40076C, arm);
    m.poke(0, 0x400444, roll);
    h::poke16(m, 0x400394, lv);
    h::poke16(m, 0x400396, cnt);
    m.poke(0, 0x400018 + 0x18, st0);
    m.poke(0, 0x400018 + 0x1A, md0);
    m.poke(0, 0x400018 + 0x1B, rg0);
    h::poke16(m, 0x400018 + 0x6A, cl0);
    m.poke(0, 0x4000FA + 0x18, st1);
    m.poke(0, 0x4000FA + 0x1A, md1);
    m.poke(0, 0x4000FA + 0x1B, rg1);
    h::poke16(m, 0x4000FA + 0x6A, cl1);
    h::plant(m, 0x400190, 0x1BBAA, "1bbaa", 20000, []);
    [m.read(0, 0x40076C), m.read(0, 0x400018 + 0xCB),
     m.read(0, 0x4000FA + 0xCB)]
}

// THE CASES, EACH NAMED FOR THE ONE THING IT MOVES off the
// firing case above it. Level 5 (word 4) is the window: its
// threshold is $7D and its list is the single region $14.
let CASES = [
    // name, level, count, arm, roll, slot 0, slot 1,
    // where a slot is [status, mode, region, clock]. A CLOCK OF 5 IS
    // THE DEFAULT AND IT IS NOT INCIDENTAL: the window at $1BC20 and
    // $1BC28 is open at both ends, so a clock of 0 - which is what the
    // first draft of this table staged everywhere - fails every case
    // and the whole set comes out identical and vacuous.
    ["fires",        4, 2, 1, 0, [1, 0, 0x14, 5], [1, 0, 8, 5]],
    ["latch clear",  4, 2, 0, 0, [1, 0, 0x14, 5], [1, 0, 8, 5]],
    // $7D against $7D: the compare is `bls`, so equal does NOT pass.
    ["roll equal",   4, 2, 1, 0x7D, [1, 0, 0x14, 5], [1, 0, 8, 5]],
    ["roll one under", 4, 2, 1, 0x7C, [1, 0, 0x14, 5], [1, 0, 8, 5]],
    ["roll over",    4, 2, 1, 0xFE, [1, 0, 0x14, 5], [1, 0, 8, 5]],
    // Level 1's threshold byte is 0 and its list is a bare $FF, so it
    // is shut twice whatever the roll and the regions are.
    ["level 1",      0, 2, 1, 0, [1, 0, 0x14, 5], [1, 0, 8, 5]],
    // Level 2's list is $09/$0A, so $14 misses there and $09 hits:
    // the list is indexed per level, not shared.
    ["level 2 miss", 1, 2, 1, 0, [1, 0, 0x14, 5], [1, 0, 8, 5]],
    ["level 2 hit",  1, 2, 1, 0, [1, 0, 0x09, 5], [1, 0, 8, 5]],
    ["level 2 second entry", 1, 2, 1, 0, [1, 0, 0x0A, 5], [1, 0, 8, 5]],
    ["region miss",  4, 2, 1, 0, [1, 0, 9, 5], [1, 0, 8, 5]],
    // The clock window: 2 and 7 are out, 3 and 6 are in. Four vectors,
    // because one bound read as inclusive passes any test that only
    // probes the other.
    ["clock 2",      4, 2, 1, 0, [1, 0, 0x14, 2], [1, 0, 8, 5]],
    ["clock 3",      4, 2, 1, 0, [1, 0, 0x14, 3], [1, 0, 8, 5]],
    ["clock 6",      4, 2, 1, 0, [1, 0, 0x14, 6], [1, 0, 8, 5]],
    ["clock 7",      4, 2, 1, 0, [1, 0, 0x14, 7], [1, 0, 8, 5]],
    // status and mode, the two record gates.
    ["status 0",     4, 2, 1, 0, [0, 0, 0x14, 5], [1, 0, 8, 5]],
    ["status 2",     4, 2, 1, 0, [2, 0, 0x14, 5], [1, 0, 8, 5]],
    ["mode set",     4, 2, 1, 0, [1, 1, 0x14, 5], [1, 0, 8, 5]],
    // A count of zero visits nothing; a count of one cannot see slot 1,
    // so the sweep marks only slot 0 when it fires there.
    ["count 0",      4, 0, 1, 0, [1, 0, 0x14, 5], [1, 0, 8, 5]],
    ["count 1",      4, 1, 1, 0, [1, 0, 0x14, 5], [1, 0, 8, 5]],
    // SLOT 1 IS THE MATCHER, which separates "the marble that matched"
    // from "every live marble": the mark lands on BOTH, and slot 0 is
    // what a port marking only the matcher would leave clear.
    ["slot 1 matches", 4, 2, 1, 0, [1, 0, 9, 5], [1, 0, 0x14, 5]],
    // And a dead slot is skipped by the sweep as well as the scan.
    ["slot 1 matches, slot 0 dead", 4, 2, 1, 0,
     [0, 0, 9, 5], [1, 0, 0x14, 5]],
];

let seen = [];

for pass in 0..2 {
    let m = leg(pass == 1);
    let tag = if pass == 1 { "mod" } else { "rom" };
    h::arm_trap(m);

    let got = [];
    for row in CASES {
        let s0 = row[5];
        let s1 = row[6];
        let r = probe(m, row[1], row[2], row[3], row[4],
                     s0[0], s0[1], s0[2], s0[3],
                     s1[0], s1[1], s1[2], s1[3]);
        got.push(r);
        print("  " + tag + " " + row[0] + ": latch " + r[0] +
              " marks " + r[1] + "/" + r[2]);
    }
    seen.push(got);
}

// THE TWO LEGS AGAINST EACH OTHER, case for case. Nothing in
// this file states an expected outcome: the ROM's own answer is
// the expectation, which is what keeps a wrong reading of the
// bounds from being written into both sides.
for i in 0..CASES.len() {
    if seen[0][i] != seen[1][i] {
        throw CASES[i][0] + ": rom " + seen[0][i] + " vs ported " +
            seen[1][i];
    }
}

// AND THE SET MUST NOT BE ALL ONE ANSWER, or every case above
// could agree while proving only that nothing ever happens.
// COUNTED ON THE MARKS AND NOT ON THE LATCH. The first draft
// counted a clear latch as a firing, which the "latch clear"
// case satisfies by never arming it: that read 1 of 21 as
// proof the table separated something while NOTHING fired at
// all, every clock having been staged outside the window.
let fired = 0;
for r in seen[0] {
    if r[1] != 0 || r[2] != 0 { fired += 1; }
}
if fired == 0 || fired == CASES.len() {
    throw "no case marked a record, or all of them did (" + fired +
        " of " + CASES.len() + "), so the table separates nothing";
}

print("diff_1bbaa: " + CASES.len() + " cases across two legs, " +
      fired + " of them firing");
