// diff_176d2.rhai - ROM-vs-C differential for $176D2, ported as
// sis_acid_pull. Throws on mismatch.
//
// Usage:
//   make check-phosphor-diff_176d2 MAME_ROMS=<roms>
//
// A leaf. The slot's +0x58 picks a record in the table at
// $401482, the record names a pool, and the slot's tile position
// steps ONE toward that pool's center.
//
// THEY ARE ACID POOLS. This file used to call them pens, which is
// a porter's invention: $401482 is sis_acidrec, seven type $0E
// records on a $42 stride, and sis_acid_touch is what puts a
// marble into the state that reaches here, storing the pool's own
// index in the cls byte this routine reads back.
//
// THE STRIDE IS $42, which is 66 and not a power of two: the ROM
// doubles the mode byte, shifts that left five and adds the
// double back. J4 uses a non-zero mode byte, because every
// stride looks alike at record 0.
//
// THE CENTER COMES FROM THE RECORD'S +4 THROUGH +7, held
// through the pointer at the table entry's +0x3A and ONE MORE
// indirection: half the +6 byte plus the +4 byte plus the
// entry's own +0x0C word, and likewise +7, +5 and +0x10. A
// pointer that derefs to -1 substitutes a fixed +4 on both
// axes, which J0 pins.
//
// THE HALVES ARE ARITHMETIC SHIFTS, so a negative extent rounds
// down rather than toward zero: -5 halves to -3. J5 takes that.
//
// THE STEP IS ONE TILE AT MOST, and writing it back CLEARS THE
// LOW HALF of each position long. J3 stages a dirty low half on
// a slot already centered, where nothing else would show.

import "mach" as h;

const SLOT = 0x401E00;
const TAB = 0x401482;
const POOL = 0x401D00;
const REC = 0x401D80;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// One table entry: its pool words and the double pointer to the
// record that carries the extents.
fn entry(m, at, px, py, rec) {
    h::poke16(m, at + 0x0C, px & 0xFFFF);
    h::poke16(m, at + 0x10, py & 0xFFFF);
    h::poke32(m, at + 0x3A, 0x401D00);
    h::poke32(m, 0x401D00, rec);
}

fn rec4(m, at, b4, b5, b6, b7) {
    h::poke8(m, at + 4, b4 & 0xFF);
    h::poke8(m, at + 5, b5 & 0xFF);
    h::poke8(m, at + 6, b6 & 0xFF);
    h::poke8(m, at + 7, b7 & 0xFF);
}

fn stage(m, slot, mode, x, y) {
    for k in 0..0x80 {
        h::poke8(m, slot + k, 0);
    }
    h::poke8(m, slot + 0x58, mode & 0xFF);
    h::poke32(m, slot + 0x0C, x);
    h::poke32(m, slot + 0x10, y);
}

fn nudge(m, slot, label) {
    h::plant(m, 0x401280, 0x176D2, label, 200000, [slot]);
    [h::rd32(m, slot + 0x0C), h::rd32(m, slot + 0x10)]
}

// OUR CHIPS AND NOT ATARI'S. Without this the script runs the
// implicit --machine set, the genuine ROM with no entry patches,
// so the plant would land on Atari's own $176D2 and this file
// would compare Atari with Atari. It read that way for as long as
// the entry was unported.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// J0: a record pointer of -1 means a fixed center of the pool
// plus 4 on both axes. The slot sits below it, so both axes
// step up one.
entry(m, TAB, 0x100, 0x200, 0xFFFFFFFF);
stage(m, SLOT, 0, 0x01000000, 0x02000000);
let r0 = nudge(m, SLOT, "j0");
want(r0[0], 0x01010000, "j0 a -1 record centers at the pool plus 4");
want(r0[1], 0x02010000, "j0 and the other axis with it");
vectors += 1;
print("j0 ok");

// J1: a real record. The center is half the extent plus the
// offset plus the pool word: x is 4/2 + 10 + $100 = $10C, so the
// slot at $100 climbs, and y is 8/2 + 20 + $200 = $218.
entry(m, TAB, 0x100, 0x200, REC);
rec4(m, REC, 10, 20, 4, 8);
stage(m, SLOT, 0, 0x01000000, 0x02000000);
let r1 = nudge(m, SLOT, "j1");
want(r1[0], 0x01010000, "j1 the record's center is above the slot");
want(r1[1], 0x02010000, "j1 and on the other axis too");
vectors += 1;
print("j1 ok");

// J2: a slot above the center steps DOWN one, which is the only
// case that tells the two comparisons apart.
stage(m, SLOT, 0, 0x02000000, 0x03000000);
let r2 = nudge(m, SLOT, "j2");
want(r2[0], 0x01FF0000, "j2 a slot above the center steps down");
want(r2[1], 0x02FF0000, "j2 and so does the other axis");
vectors += 1;
print("j2 ok");

// J3: a slot already centered does not move, but the write back
// still clears the low half of both longs.
entry(m, TAB, 0x100, 0x200, REC);
rec4(m, REC, 10, 20, 4, 8);
stage(m, SLOT, 0, 0x010C5A5A, 0x02185A5A);
let r3 = nudge(m, SLOT, "j3");
want(r3[0], 0x010C0000, "j3 a centered slot holds, low half cleared");
want(r3[1], 0x02180000, "j3 and the second long too");
vectors += 1;
print("j3 ok");

// J4: the stride is $42 per mode byte. Entry 3 sits at $4014C8,
// and a port striding by $40 or $E2 would read somewhere else
// entirely - here, a pool that pulls the other way.
entry(m, TAB, 0x100, 0x200, REC);
entry(m, TAB + 3 * 0x42, 0x400, 0x500, REC);
rec4(m, REC, 0, 0, 0, 0);
stage(m, SLOT, 3, 0x01000000, 0x02000000);
let r4 = nudge(m, SLOT, "j4");
want(r4[0], 0x01010000, "j4 entry 3 is $42 up the table");
want(r4[1], 0x02010000, "j4 and its pool pulls up on both axes");
vectors += 1;
print("j4 ok");

// J5: the halving is an arithmetic shift, so -5 halves to -3,
// not -2. With a pool of $100 and an offset of 3 the center
// lands on $100 exactly, and the slot there must not move; a
// port rounding toward zero would place it at $101 and step.
entry(m, TAB, 0x100, 0x100, REC);
rec4(m, REC, 3, 3, 0xFB, 0xFB);
stage(m, SLOT, 0, 0x01000000, 0x01000000);
let r5 = nudge(m, SLOT, "j5");
want(r5[0], 0x01000000, "j5 a negative extent rounds down");
want(r5[1], 0x01000000, "j5 and the second axis agrees");
vectors += 1;
print("j5 ok");

print("diff_176d2: " + vectors + " vectors ok");
