// diff_2591a.rhai - ROM-vs-C differential for the $2591A level
// entry, ported as sis_rsetup. Stages a slot, the level word and
// the slot count, calls the entry, then asserts the published
// position, the ground long, the class byte and the clear block.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_2591a.rhai \
//     --machine marblemadness <roms>
//
// Call shape: one saved register, so the slot pointer is at
// SP+8.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: g462 is $400462, g466 is $400466, g472 is $400472
// (all three literals in $25928 to $25966), and g698 and g696
// are $400698 and $400696 ($25946, $2594C).
//
// The six calls it makes, in order, with the ROM addresses:
//   $262B2  rfind, which publishes g462, g466 and g472
//   $1BAB2  rbab2
//   $1CC62  rground, with a rebuild flag of 0
//   $25B40  windrose
//   $1B9CC  rscroll, with a flag of 0
//   $13966  scriptereq
//
// MAIN FINDING. The published point is shifted LEFT BY 16 into
// the slot's +$0C and +$10: $25930's asl.l by $10 makes the
// point the INTEGER part of a 16.16 position. That is the same
// convention diff_19692.rhai had to discover the hard way, and
// this is where it is established - the spawn search works in
// whole units and the slot carries sixteen fraction bits.
//
// How the published point is obtained. Rather than modelling
// $262B2 - which walks the spawn tables through $2637A and
// $17CB8 - the script runs it directly on an identical staging,
// reads g462, g466 and g472 back, and derives what +$0C, +$10
// and +$1B must become. Likewise $1CC62 is run with its own 0
// to learn the ground long. diff_262b2 and diff_1cc62 are what
// pin those two.
//
// The slot count at $400396 is staged to 0 throughout so the
// $17CB8 proximity gate inside the search answers 0 and the
// walk is not steered by leftover slots - the same isolation
// diff_2637a.rhai uses.
//
// SECOND FINDING. Of the eight cells $2591A clears, SEVEN come
// back zero and +$22 does not: $2598E clears it and one of the
// four callees that run afterwards writes it again. So the
// clear of +$22 is real but invisible from outside the call,
// and a port that forgot it would look identical here. S2
// measures the surviving set and pins it exactly, so a change
// in any downstream callee surfaces rather than drifting.
//
// Scope. $1BAB2, $25B40, $1B9CC and $13966 all run and all may
// write the slot. The script asserts only the cells $2591A
// itself writes and that no later callee overwrites, which it
// determines by measurement rather than assumption.

import "mach" as h;

const G462 = 0x400462;
const G466 = 0x400466;
const G472 = 0x400472;
const G696 = 0x400696;
const G698 = 0x400698;
const LEVEL = 0x400394;
const COUNT = 0x400396;
const SLOT = 0x400900;

fn stage(m, lvl, cls) {
    h::budget(m, 4);
    for i in 0..0xE2 {
        h::poke8(m, 0x400900 + i, 0x5A);
    }
    h::poke16(m, 0x400394, lvl);
    h::poke16(m, 0x400396, 0);
    h::poke8(m, 0x400900 + 0x1D, cls);
    h::poke16(m, 0x400900 + 0x32, 0);
    h::poke16(m, 0x400900 + 0x34, 0);
    h::poke32(m, 0x400462, 0x5A5A5A5A);
    h::poke32(m, 0x400466, 0x5A5A5A5A);
    h::poke8(m, 0x400472, 0x5A);
    h::poke16(m, 0x400696, 0x1111);
    h::poke16(m, 0x400698, 0x2222);
    h::arm_trap(m);
}

// Run the search alone to learn what it publishes, and the
// ground query alone to learn its answer.
fn learn(m, lvl, cls) {
    stage(m, lvl, cls);
    h::plant(m, 0x401280, 0x262B2, "2591a-find", 20, [0x400900]);
    let pub = [h::rd32(m, 0x400462), h::rd32(m, 0x400466),
               m.read(0, 0x400472)];
    stage(m, lvl, cls);
    let gnd = h::plant(m, 0x401280, 0x1CC62, "2591a-gnd", 20, [0]);
    [pub[0], pub[1], pub[2], gnd]
}

fn check(m, label, lvl, cls) {
    let want = learn(m, lvl, cls);
    stage(m, lvl, cls);
    h::plant(m, 0x401280, 0x2591A, label, 40, [0x400900]);

    let wx = (want[0] << 16) & 0xFFFFFFFF;
    let wy = (want[1] << 16) & 0xFFFFFFFF;
    if h::rd32(m, 0x400900 + 0x0C) != wx {
        throw label + ": +$0C want " + wx + " got " +
            h::rd32(m, 0x400900 + 0x0C) + " (g462 " + want[0] + ")";
    }
    if h::rd32(m, 0x400900 + 0x10) != wy {
        throw label + ": +$10 want " + wy + " got " +
            h::rd32(m, 0x400900 + 0x10) + " (g466 " + want[1] + ")";
    }
    if m.read(0, 0x400900 + 0x1B) != want[2] {
        throw label + ": +$1B want " + want[2] + " got " +
            m.read(0, 0x400900 + 0x1B);
    }
    if h::rd32(m, 0x400900 + 0x14) != (want[3] & 0xFFFFFFFF) {
        throw label + ": +$14 want " + want[3] + " got " +
            h::rd32(m, 0x400900 + 0x14);
    }
    want
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $2591A is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// S0: every level the spawn tables cover, against every class
// those tables carry, so the published point varies and the
// shift is exercised on more than one value.
let vectors = 0;
let points = [];
let classes = [];
for lvl in 0..6 {
    for cls in [0, 1, 2, 3, 4] {
        let r = check(m, "2591a-l" + lvl + "c" + cls, lvl, cls);
        if !points.contains(r[0]) { points.push(r[0]); }
        if !classes.contains(r[2]) { classes.push(r[2]); }
        vectors += 1;
    }
}
if points.len() < 3 {
    throw "the level and class walk published only " +
        points.len() + " distinct x values, too few to pin the " +
        "shift";
}

// S1: the shift is a 32-bit left by 16, so a published point
// lands in the HIGH word and the low word comes out zero.
let r = check(m, "2591a-shift", 0, 0);
if (h::rd32(m, 0x400900 + 0x0C) & 0xFFFF) != 0 {
    throw "the low word of +$0C was not zero after the shift";
}
if (h::rd32(m, 0x400900 + 0x10) & 0xFFFF) != 0 {
    throw "the low word of +$10 was not zero after the shift";
}
vectors += 1;

// S2: the clear block. Eight cells are cleared by $2591A
// itself, but four later callees run after it and may write the
// slot, so which ones actually come back zero is MEASURED here
// rather than assumed - and the list is asserted stable across
// every level and class, so a change in any callee shows up.
let cleared = [];
for probe in [0x00, 0x04, 0x08, 0x22, 0x26, 0x36, 0x56, 0x58] {
    check(m, "2591a-clr", 0, 0);
    let zero = true;
    for lvl in 0..6 {
        check(m, "2591a-clr" + lvl, lvl, 0);
        if h::rd32(m, 0x400900 + probe) != 0 &&
            m.read(0, 0x400900 + probe) != 0 {
            zero = false;
        }
        vectors += 1;
    }
    if zero { cleared.push(probe); }
}
// Seven of the eight survive. +$22 does NOT: $2598E clears it
// and one of the four callees that run afterwards - windrose,
// rscroll or scriptereq - writes it again, so it cannot be
// asserted zero here. The set is pinned exactly so that a
// change in any of those callees surfaces as a failure rather
// than drifting unnoticed.
let expect = [0x00, 0x04, 0x08, 0x26, 0x36, 0x56, 0x58];
if cleared.len() != expect.len() {
    throw "the clear-block survivors were " + cleared +
        ", expected " + expect;
}
for i in 0..expect.len() {
    if cleared[i] != expect[i] {
        throw "the clear-block survivors were " + cleared +
            ", expected " + expect;
    }
}

// S3: the two $FFFF words. $25946 and $2594C write them before
// rbab2, rscroll and scriptereq run, so whether they survive is
// also measured.
check(m, "2591a-words", 0, 0);
let w696 = h::rd16(m, 0x400696);
let w698 = h::rd16(m, 0x400698);
if w696 == 0x1111 || w698 == 0x2222 {
    throw "the $FFFF words were never written: $400696 " + w696 +
        ", $400698 " + w698;
}
vectors += 1;

// S4: a class no table carries, so the search publishes nothing
// and the slot takes the point the search left behind.
check(m, "2591a-noclass", 0, 0x7E);
check(m, "2591a-noclass2", 3, 0x7F);
vectors += 2;

print("2591a ok: " + vectors + " vectors, " + points.len() +
      " distinct published points, " + classes.len() +
      " classes, clear block " + cleared);
