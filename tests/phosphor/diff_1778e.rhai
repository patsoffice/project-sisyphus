// diff_1778e.rhai - ROM-vs-C differential for the $1778E
// scroll packer. Stages a scratch slot plus the height
// cell, calls the entry, then asserts the packed slot
// long and the shared publish words. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1778e.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS romset-mod EXPLICITLY, because the machine
// --machine builds is Atari's own chips. NAME THE EDIT:
// drop the open and every vector below passes with
// sis_project deleted.
//
// No boot is needed or wanted: each case re-pokes every
// work-RAM byte and long the routine reads. The slot
// lives at $400500 scratch; the bias is the low half of
// the camera long at $40097C. $1778E takes the slot
// address as one stack long and returns nothing; all
// three effects land in memory.

import "mach" as h;

// Stage the slot words and the camera long. The bias
// parameter is the WHOLE long, not the word: $177BC
// reads ($40097E), its low half, and w4 below leans on
// that by giving the high half a value of its own.
fn stage(m, x, y, g, cam) {
    h::poke16(m, 0x400500 + 0x0C, x);
    h::poke16(m, 0x400500 + 0x10, y);
    h::poke32(m, 0x400500 + 0x14, g);
    h::poke32(m, 0x40097C, cam);
    h::poke16(m, 0x400690, 0xDEAD);
    h::poke16(m, 0x400692, 0xBEEF);
}

// The two cells the routine publishes THROUGH: $177A6 and
// $177AC write the pair out and $177AE reads them back to
// form the column, so a port that kept the values in
// registers and never wrote them would still pack the
// right long. stage() seeds both with a sentinel so every
// case can tell a write from a leftover.
fn want_published(m, x, y, label) {
    if h::rd16(m, 0x400690) != x {
        throw label + ": x not published: got $" +
            h::rd16(m, 0x400690).to_hex();
    }
    if h::rd16(m, 0x400692) != y {
        throw label + ": y not published: got $" +
            h::rd16(m, 0x400692).to_hex();
    }
}

// Call the $1778E entry with the scratch slot address.
fn call_1778e(m) {
    h::plant(m, 0x401280, 0x1778E, "1778e", 30, [0x400500]);
}

let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// W0: zero-ground pack.
stage(m, 0x24, 0x2C, 0, 0);
call_1778e(m);
if h::rd32(m, 0x400500 + 0x28) != 0x90002C {
    throw "w0: want pack";
}
want_published(m, 0x24, 0x2C, "w0");
print("w0 ok");

// W1: wrapped hi pack.
stage(m, 0x3FC, 0x04, 0, 0);
call_1778e(m);
if h::rd32(m, 0x400500 + 0x28) != 0xFC90FE54 {
    throw "w1: want pack";
}
want_published(m, 0x3FC, 0x04, "w1");
print("w1 ok");

// W2: ground-fed pack.
stage(m, 0x24, 0x2C, 0x10000, 0x10);
call_1778e(m);
if h::rd32(m, 0x400500 + 0x28) != 0x90003D {
    throw "w2: want pack";
}
want_published(m, 0x24, 0x2C, "w2");
print("w2 ok");

// W3: THE ROW SHIFT IS ARITHMETIC. $177D2 is `asr.l #1`
// on the sign extended sum, so a pair summing to a
// NEGATIVE ODD number rounds down and C's `/ 2` would
// round toward zero. x of -5 and y of 0 sum to -5: the
// shift gives -3 and the divide would give -2, so the row
// is $57 one way and $56 the other. Every vector above
// sums to an even number and cannot tell them apart.
stage(m, 0xFFFB, 0x0000, 0, 0);
call_1778e(m);
if h::rd32(m, 0x400500 + 0x28) != 0x8D0057 {
    throw "w3: want an arithmetic shift, got $" +
        h::rd32(m, 0x400500 + 0x28).to_hex();
}
want_published(m, 0xFFFB, 0x0000, "w3");
print("w3 ok");

// W4: THE BIAS VALUE, with the camera long's high half
// carrying something of its own. $40097C cannot be split
// by the map, and build/memmap.h records that a reader
// wanting the bias casts to int16_t rather than owning a
// cell.
//
// WHAT THIS CANNOT SHOW, said plainly because the obvious
// reading of it is wrong: it does NOT prove the routine
// reads two bytes rather than four. The row is truncated
// to 16 bits at the end, so reading the whole long and
// reading its low half give the same answer at EVERY
// input - a port that drops the int16_t cast passes this
// and every other vector, and no vector can be written
// that fails it. What w4 pins is the bias's value
// reaching the row at all, which w2 also covers.
stage(m, 0x24, 0x2C, 0, 0x00120034);
call_1778e(m);
if h::rd32(m, 0x400500 + 0x28) != 0x900060 {
    throw "w4: want only the low half read, got $" +
        h::rd32(m, 0x400500 + 0x28).to_hex();
}
print("w4 ok");

print("diff_1778e: 5 vectors ok");
