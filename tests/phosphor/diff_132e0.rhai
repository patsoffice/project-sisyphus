// diff_132e0.rhai - ROM-vs-C differential for the $132E0
// request cursor leaf. Pokes a scratch slot, calls the
// entry with the slot argument, then asserts the cursor,
// the count word, and the D0 return. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_132e0.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted. The stack sits at $401280, clear of
// the live slots: the nested $1CABA register save in the
// $13068 suite reaches about $80 below the call SP (see
// diff_17934.rhai). $132E0 takes the slot long at (SP+4)
// and returns 0 or 1 in D0. The leaf reads only the
// slot, so every case re-pokes the cursor, the flag,
// mode, and count cells.

// IT OPENS build/romset-mod. While this row was dormant it ran on the
// stock machine --machine binds, so all five cases below compared
// Atari's $132E0 with itself and would have passed whatever a port did.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const TRAP = 0x400160;
const STK = 0x401280;
const SLOT = 0x400800;
const CUR = 0x400A00;
const C46 = 0x400A10;
const C4A = 0x400A20;

// Call the $132E0 entry with the slot long, returning
// D0.
fn call_132e0(m, slot) {
    h::plant(m, 0x401280, 0x132E0, "132e0", 5, [slot])
}

h::arm_trap(m);

fn zero_all(m) {
    m.write_bytes(0, 0x400800, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, 0x400800 + 64, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
}

// Plain advance, no -1: mirrors the C E1 vector.
zero_all(m);
h::poke32(m, CUR, 5);
h::poke32(m, SLOT + 0x3E, CUR);
if call_132e0(m, SLOT) != 0 {
    throw "E1: want D0 0";
}
if h::rd32(m, SLOT + 0x3E) != CUR + 4 {
    throw "E1: want cursor advance";
}
print("advance ok");

// -1 with a nonzero count that stays nonzero: mirrors E2.
zero_all(m);
h::poke32(m, CUR, 0x11);
h::poke32(m, CUR + 4, 0xFFFFFFFF);
h::poke32(m, SLOT + 0x3E, CUR);
h::poke32(m, C4A, 0x77);
h::poke32(m, SLOT + 0x4A, C4A);
m.poke(0, SLOT + 0x1A, 1);
h::poke16(m, SLOT + 0x1C, 2);
if call_132e0(m, SLOT) != 0 {
    throw "E2: want D0 0";
}
if h::rd32(m, SLOT + 0x3E) != C4A {
    throw "E2: want reload";
}
if h::rd16(m, SLOT + 0x1C) != 1 {
    throw "E2: want count 1";
}
print("count ok");

// -1 with mode 2 reload and count to zero: mirrors E3.
zero_all(m);
h::poke32(m, CUR, 0x12);
h::poke32(m, CUR + 4, 0xFFFFFFFF);
h::poke32(m, SLOT + 0x3E, CUR);
h::poke32(m, C46, 0x78);
h::poke32(m, SLOT + 0x46, C46);
m.poke(0, SLOT + 0x1A, 2);
h::poke16(m, SLOT + 0x1C, 1);
if call_132e0(m, SLOT) != 1 {
    throw "E3: want D0 1";
}
if h::rd32(m, SLOT + 0x3E) != C46 {
    throw "E3: want reload";
}
if h::rd16(m, SLOT + 0x1C) != 0 {
    throw "E3: want count 0";
}
print("mode2 ok");

// -1 with mode 1 reload and count to zero: mirrors E4.
zero_all(m);
h::poke32(m, CUR, 0x13);
h::poke32(m, CUR + 4, 0xFFFFFFFF);
h::poke32(m, SLOT + 0x3E, CUR);
h::poke32(m, C4A, 0x79);
h::poke32(m, SLOT + 0x4A, C4A);
m.poke(0, SLOT + 0x1A, 1);
h::poke16(m, SLOT + 0x1C, 1);
if call_132e0(m, SLOT) != 1 {
    throw "E4: want D0 1";
}
if h::rd32(m, SLOT + 0x3E) != C4A {
    throw "E4: want reload";
}
if h::rd16(m, SLOT + 0x1C) != 0 {
    throw "E4: want count 0";
}
print("mode1 ok");

// Flag word doubles the advance: mirrors E5.
zero_all(m);
h::poke32(m, CUR, 7);
h::poke32(m, CUR + 4, 8);
h::poke32(m, SLOT + 0x3E, CUR);
m.poke(0, SLOT + 0x1E, 1);
if call_132e0(m, SLOT) != 0 {
    throw "E5: want D0 0";
}
if h::rd32(m, SLOT + 0x3E) != CUR + 8 {
    throw "E5: want double advance";
}
print("flag ok");

// A DELAY OF ZERO AT THE END OF THE TABLE, which answers 0. Every case
// above reaches the sentinel with a delay of 1 or 2, so a port that
// answered 1 here would pass all five: the arm is $1332A, reached when
// the `tst.w` before the decrement finds zero, and the decrement never
// happens. It is the arm romcall.h described as answering 1, which is
// how the case came to be written.
zero_all(m);
h::poke32(m, CUR, 0x14);
h::poke32(m, CUR + 4, 0xFFFFFFFF);
h::poke32(m, SLOT + 0x3E, CUR);
h::poke32(m, C4A, 0x7A);
h::poke32(m, SLOT + 0x4A, C4A);
m.poke(0, SLOT + 0x1A, 1);
h::poke16(m, SLOT + 0x1C, 0);
if call_132e0(m, SLOT) != 0 {
    throw "E6: want D0 0 on a zero delay";
}
if h::rd32(m, SLOT + 0x3E) != C4A {
    throw "E6: want reload even so";
}
if h::rd16(m, SLOT + 0x1C) != 0 {
    throw "E6: want the delay left alone";
}
print("zero delay ok");

print("132e0 ok: advance, count, mode2, mode1, flag, zero delay");
