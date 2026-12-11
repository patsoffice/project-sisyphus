// diff_182ba.rhai - ROM-vs-C differential for the $182BA
// velocity mover. Takes the slot address on the stack:
// with no match in the free table it falls through to
// the fall clamp when +0x36 holds 2, else it steers from
// the $1EFF6 record and dampens. Stages the scratch slot
// at $4001DC, the count word, and the chase slots, lays
// a trap return plus the slot long, sets pc to the entry,
// runs until the trap, then asserts the steered record.
// Throws on mismatch.
//
// The $1EFF6 table and the $400018 chase slots stay live
// ROM and RAM: the mover reads the table pointer at
// slot+0x6E and the chase scans slot 0 onward, so the
// vectors stage a synthetic free entry and live chase
// records. The scratch slot sits at $4001DC, clear of
// every pool the arms scan. A fault mid-call throws out
// of run_until, and the exceptions assert below follows
// sight_1800f.rhai.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_182ba.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every fixture byte
// the routine reads. The stack sits at $401280; the trap
// cell holds $4AFC and run_until stops before executing
// it.

import "mach" as h;

// Call the $182BA entry with the slot address. The
// prologue pushes four registers, so with a7 set straight
// at the frame the slot long sits at +0x14.
fn call_182ba(m, slot) {
    h::plant(m, 0x401280, 0x182BA, "182ba", 300, [slot]);
}

h::arm_trap(m);

// Stage a dead chase slot: +0x18 clear skips every other
// read on the scan path.
fn stage_dead(m, base) {
    h::poke8(m, base + 0x18, 0);
    h::poke8(m, base + 0x19, 0);
    h::poke8(m, base + 0x1A, 0);
    h::poke8(m, base + 0x1B, 0);
    h::poke8(m, base + 0x36, 0);
    h::poke32(m, base + 0x0C, 0);
    h::poke32(m, base + 0x10, 0);
    h::poke8(m, base + 0x56, 0);
    h::poke32(m, base + 0x68, 0);
    h::poke16(m, base + 0x7A, 0);
}

// M0: fall clamp. No chase hit (dead slots), +0x36 holds
// 2, so +0x08 steps down 0x6000 and pins at -0x50000
// while the quiet tail changes nothing else. +0x08 is
// staged at -0x5C0000, already past the floor, so the
// step lands below it and the clamp has to fire: the
// field must be poked, since cold-boot RAM leaves a
// value the step keeps inside the floor. The free
// table lives at scratch $4002C0: low $400 is ROM.
h::poke8(m, 0x4002C0, 0xFF);
h::poke8(m, 0x4002C1, 0);
h::poke8(m, 0x4002C2, 0);
h::poke8(m, 0x4002C3, 0);
h::poke16(m, 0x400396, 2);
stage_dead(m, 0x400018);
stage_dead(m, 0x4000FA);
h::poke32(m, 0x4001DC + 0x00, 0x00010000);
h::poke32(m, 0x4001DC + 0x04, 0);
h::poke32(m, 0x4001DC + 0x08, 0xFFA40000);
h::poke32(m, 0x4001DC + 0x0C, 0x00010000);
h::poke32(m, 0x4001DC + 0x10, 0);
h::poke8(m, 0x4001DC + 0x18, 1);
h::poke8(m, 0x4001DC + 0x19, 0);
h::poke8(m, 0x4001DC + 0x1B, 5);
h::poke8(m, 0x4001DC + 0x1A, 0x20);
h::poke8(m, 0x4001DC + 0x36, 2);
h::poke8(m, 0x4001DC + 0x56, 0);
h::poke32(m, 0x4001DC + 0x6E, 0x4002C0);
h::poke32(m, 0x4001DC + 0x68, 0x12345678);
h::poke16(m, 0x4001DC + 0x7A, 0);
call_182ba(m, 0x4001DC);
if h::rd32(m, 0x4001DC + 0x08) != 0xFFFB0000 {
    throw "m0: want clamp";
}
if m.read(0, 0x4001DC + 0x1A) != 0x20 {
    throw "m0: want quiet mode";
}
if h::rd32(m, 0x4001DC + 0x68) != 0x12345678 {
    throw "m0: want kept word";
}
if h::rd32(m, 0x4001DC + 0x00) != 0x00010000 {
    throw "m0: want kept vel";
}
print("m0 ok");

// M1: record-path adjust. Slot 0 matches, the chase sets
// 0x21 and the index, the live V0 record steers the
// velocity, and the dampen pass leaves it alone. Same
// scratch free table as M0.
h::poke32(m, 0x4002C0, 0);
h::poke16(m, 0x400396, 1);
h::poke32(m, 0x400018 + 0x0C, 0x00030000);
h::poke32(m, 0x400018 + 0x10, 0x00010000);
h::poke8(m, 0x400018 + 0x18, 1);
h::poke8(m, 0x400018 + 0x19, 2);
h::poke8(m, 0x400018 + 0x1B, 5);
h::poke8(m, 0x400018 + 0x1A, 0);
h::poke8(m, 0x400018 + 0x36, 0);
h::poke8(m, 0x4009A4 + 0x18, 1);
h::poke8(m, 0x4009A4 + 0x19, 7);
h::poke8(m, 0x4009A4 + 0x1A, 1);
h::poke8(m, 0x4009A4 + 0x1B, 5);
h::poke32(m, 0x4009A4 + 0x0C, 0x00030000);
h::poke32(m, 0x4009A4 + 0x10, 0x00010000);
h::poke32(m, 0x4001DC + 0x00, 0);
h::poke32(m, 0x4001DC + 0x04, 0);
h::poke32(m, 0x4001DC + 0x08, 0);
h::poke32(m, 0x4001DC + 0x0C, 0x00010000);
h::poke32(m, 0x4001DC + 0x10, 0);
h::poke8(m, 0x4001DC + 0x18, 1);
h::poke8(m, 0x4001DC + 0x19, 0);
h::poke8(m, 0x4001DC + 0x1B, 5);
h::poke8(m, 0x4001DC + 0x1A, 0x20);
h::poke16(m, 0x4001DC + 0x6C, 1);
h::poke32(m, 0x4001DC + 0x68, 0);
h::poke16(m, 0x4001DC + 0x7A, 0);
h::poke32(m, 0x4001DC + 0x6E, 0x4002C0);
h::poke8(m, 0x4001DC + 0x36, 0);
h::poke8(m, 0x4001DC + 0x56, 0);
call_182ba(m, 0x4001DC);
if m.read(0, 0x4001DC + 0x1A) != 0x21 {
    throw "m1: want rec mode";
}
if h::rd32(m, 0x4001DC + 0x68) != 0x00010000 {
    throw "m1: want rec scale";
}
if h::rd16(m, 0x4001DC + 0x7A) != 2 {
    throw "m1: want rec index";
}
if h::rd32(m, 0x4001DC + 0x00) != 0x6BC {
    throw "m1: want rec vx";
}
if h::rd32(m, 0x4001DC + 0x04) != 0x35E {
    throw "m1: want rec vy";
}
print("m1 ok");
