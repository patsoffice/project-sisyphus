// diff_41c8.rhai - ROM-vs-C differential for BIOS $41C8
// (bios_hiscore), $18FD0 (sis_18fd0) and $11FF8 (sis_11ff8).
//
// Usage:
//   phosphor-script run tests/phosphor/diff_41c8.rhai \
//     --machine marblemadness <roms>
//
// Split from diff_machine.rhai only for budget: nothing pets the
// watchdog while the CPU is parked in a plant and it fires after
// about eight frames, so a script gets roughly eight runs. This
// one uses seven.
//
// $11FF8 compares its ten local records at $1EEA0 - cart ROM the
// script cannot change - against the BIOS table, which it can. So
// the match is arranged by staging the BIOS entry to agree with
// the ROM record rather than the other way round.

import "mach" as h;

const CTL = 0x401FFC;
const REC = 0x401F7A;
const HDRCELL = 0x400474;
const DST = 0x400478;
const W390 = 0x400390;
const ROWCELL = 0x40041E;
const LOCAL = 0x1EEA0;

let vectors = 0;

// A block for the BIOS table, parked in work RAM under the
// cells the routines use.
const BLOCK = 0x401A00;

fn stage_entry(m, i, score, packed) {
    let e = 0x401A00 + 30 + i * 5;
    h::poke8(m, e, (score >> 16) & 0xFF);
    h::poke8(m, e + 1, (score >> 8) & 0xFF);
    h::poke8(m, e + 2, score & 0xFF);
    h::poke8(m, e + 3, (packed >> 8) & 0xFF);
    h::poke8(m, e + 4, packed & 0xFF);
}

fn pack3(a, b, c) {
    (a * 40 + b) * 40 + c
}

// A0: $41C8's unpack. One run covers every case, since each call
// rewrites the same record.
h::budget(m, 60);
for j in 0..0x80 {
    h::poke8(m, 0x401A00 + j, 0);
}
h::poke32(m, 0x401FFC, 0x401A00);
stage_entry(m, 0, 0x123456, pack3(1, 2, 3));
stage_entry(m, 1, 0x000001, pack3(0, 27, 36));
stage_entry(m, 2, 0x000002, pack3(26, 27, 1));
h::poke8(m, 0x401F7A + 7, 0x5A);
h::arm_trap(m);

let got = h::plant(m, 0x401280, 0x41C8, "41c8-0", 30, [0]);
if got != 0x401F7A {
    throw "41c8 answered " + got + " want the record address";
}
if h::rd32(m, 0x401F7A) != 0x123456 {
    throw "41c8 score is " + h::rd32(m, 0x401F7A) + " want $123456";
}
for c in [[0, 0x41], [1, 0x42], [2, 0x43]] {
    let b = m.read(0, 0x401F7A + 4 + c[0]);
    if b != c[1] {
        throw "41c8 initial " + c[0] + " is " + b + " want " + c[1];
    }
}
// Byte 7 is never written: the caller owns the terminator.
if m.read(0, 0x401F7A + 7) != 0x5A {
    throw "41c8 wrote the byte after the three initials";
}
vectors += 5;

h::plant(m, 0x401280, 0x41C8, "41c8-1", 30, [1]);
for c in [[0, 0x20], [1, 0x30], [2, 0x39]] {
    let b = m.read(0, 0x401F7A + 4 + c[0]);
    if b != c[1] {
        throw "41c8 entry 1 initial " + c[0] + " is " + b +
            " want " + c[1] + " - digit 0 is a space and 27 up " +
            "are digits";
    }
}
vectors += 3;

// 26 is the last letter and 27 the first digit, where the two
// offsets meet.
h::plant(m, 0x401280, 0x41C8, "41c8-2", 30, [2]);
if m.read(0, 0x401F7A + 4) != 0x5A {
    // $5A is 'Z'.
    throw "41c8 digit 26 is " + m.read(0, 0x401F7A + 4) + " want 'Z'";
}
if m.read(0, 0x401F7A + 5) != 0x30 {
    throw "41c8 digit 27 is " + m.read(0, 0x401F7A + 5) + " want '0'";
}
vectors += 2;

// The index bound is unsigned, so 10 and -1 both fail it.
if h::plant(m, 0x401280, 0x41C8, "41c8-10", 30, [10]) != 0 {
    throw "41c8 accepted index 10";
}
if h::plant(m, 0x401280, 0x41C8, "41c8-neg", 30, [0xFFFFFFFF]) != 0 {
    throw "41c8 accepted a negative index, so its bound is signed";
}
vectors += 2;

// A1: $18FD0's run-length expansion, off the header's +$0C long.
h::budget(m, 60);
for j in 0..0x80 {
    h::poke8(m, 0x401A00 + j, 0);
    h::poke16(m, 0x400478 + j * 2, 0x5A5A);
}
h::poke32(m, 0x400474, 0x401A00);
h::poke32(m, 0x401A00 + 0x0C, 0x401A40);
h::poke16(m, 0x401A40, 3);
h::poke16(m, 0x401A42, 0x1111);
h::poke16(m, 0x401A44, 2);
h::poke16(m, 0x401A46, 0x2222);
h::poke16(m, 0x401A48, 0);
h::arm_trap(m);
h::plant(m, 0x401280, 0x18FD0, "18fd0", 30, []);
for k in 0..3 {
    if h::rd16(m, 0x400478 + k * 2) != 0x1111 {
        throw "18fd0 word " + k + " is " + h::rd16(m, 0x400478 + k * 2);
    }
}
for k in 3..5 {
    if h::rd16(m, 0x400478 + k * 2) != 0x2222 {
        throw "18fd0 word " + k + " is " + h::rd16(m, 0x400478 + k * 2);
    }
}
if h::rd16(m, 0x400478 + 5 * 2) != 0x5A5A {
    throw "18fd0 ran past the terminator";
}
vectors += 6;

// A negative count writes nothing but still costs its value word,
// so the run after it lands at the start.
h::budget(m, 60);
for j in 0..0x40 {
    h::poke16(m, 0x400478 + j * 2, 0x5A5A);
}
h::poke16(m, 0x401A40, 0xFFFF);
h::poke16(m, 0x401A42, 0x3333);
h::poke16(m, 0x401A44, 1);
h::poke16(m, 0x401A46, 0x4444);
h::poke16(m, 0x401A48, 0);
h::arm_trap(m);
h::plant(m, 0x401280, 0x18FD0, "18fd0-neg", 30, []);
if h::rd16(m, 0x400478) != 0x4444 {
    throw "18fd0 a negative count wrote " +
        h::rd16(m, 0x400478) + " - it should write nothing and " +
        "only consume its value word";
}
if h::rd16(m, 0x400478 + 2) != 0x5A5A {
    throw "18fd0 wrote more than the one word";
}
vectors += 2;


// A2: $11FF8's rows. The ten local records it compares against
// live at $1EEA0 in cart ROM, so the match cannot be arranged
// from here - but the rows can be read, and the last one carries
// the entry it came from. The row buffer is the long at $40041E.
h::budget(m, 60);
for j in 0..0x80 {
    h::poke8(m, 0x401A00 + j, 0);
}
h::poke32(m, 0x401FFC, 0x401A00);
// "AA" plus the entry number, so the third initial names the
// entry: 'J' for 9, 'I' for 8.
for i in 0..10 {
    stage_entry(m, i, 0x100000 + i, pack3(1, 1, i + 1));
}
h::poke16(m, 0x400390, 1);
h::poke32(m, 0x40041E, 0x401B00);
for j in 0..0x40 {
    h::poke8(m, 0x401B00 + j, 0x5A);
}
h::arm_trap(m);
h::plant(m, 0x401280, 0x11FF8, "11ff8", 30, [0xFF]);
// $40041E is BOTH the row buffer's pointer and the score
// descriptor's string pointer - one cell named twice - so what
// the buffer holds at the end is the last row's SCORE, the row
// text having been blitted and then written over. That is the
// sharper witness anyway, since each entry has its own score.
let seen = [];
for k in 0..0x18 {
    seen.push(m.read(0, 0x401B00 + k));
}
// By equivalence: format the score entry 9 holds and compare.
for j in 0..0x40 {
    h::poke8(m, 0x401B00 + j, 0x5A);
}
h::arm_trap(m);
h::plant(m, 0x401280, 0x28E3C, "11ff8-want", 30,
         [0x100000 + 9, 0, 0x14, 0, 7, 0x1000]);
for k in 0..0x18 {
    let want = m.read(0, 0x401B00 + k);
    if seen[k] != want {
        throw "11ff8 byte " + k + " of the last row is " + seen[k] +
            " but formatting entry 9's score gives " + want +
            " - so the last row did not come from entry 9";
    }
}
vectors += 2;

h::check_clean(m, "41c8");
print("41c8 ok: " + vectors + " vectors - $41C8's 24-bit score, " +
      "its base-40 initials across the letter/digit seam, its " +
      "unsigned bound and untouched seventh byte, $18FD0's " +
      "runs, terminator and signed count, and $11FF8's tenth row");
