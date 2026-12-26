// diff_1cc62.rhai - ROM-vs-C differential for the $1CC62
// ground query. Takes the rebuild flag as a long on the
// stack: with a nonzero low byte it runs the $1CABA
// rebuild first, then folds the extent words at $401C28
// into $4006A4/$4006A6 and returns the scaled height in
// D0. Stages the extent words, the fold select word at
// $4006A2, and the scale words at $40069E/$4006A0, calls
// the entry with the rebuild long, then asserts D0 and
// the two fold outputs. Throws on mismatch.
//
// The prologue pushes seven registers, so with a7 set
// straight at the frame the rebuild long sits at stack+4
// and its low byte selects the rebuild. The stack sits at
// $401280, clear of the $401C28 blocks the rebuild
// writes. The $401C28 block is debugger backed: a
// poke-then-read round-trips, and the live probes below
// confirm the C vectors before asserting.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1cc62.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every fixture byte
// the routine reads. Expected values come from the
// /tmp C probe running the C port over the same staged
// bytes (G0 851968/12/16, G1 753664/24/4, G2/G3 zero),
// which the live ROM runs here confirm.
//
// Host vectors: v_wind_ground in tests/test_respawn.c.

import "mach" as h;

// Call the $1CC62 entry with the rebuild flag. The
// prologue pushes seven registers, so with a7 set
// straight at the frame the flag long sits at stack+4.
fn call_1cc62(m, rebuild) {
    h::plant(m, 0x401280, 0x1CC62, "1cc62", 300, [rebuild]);
}

// Rebuild scratch: G696=0 and G698=0x14 give s=0 with
// smax=0, so every $1CABA iteration takes the zero fill.
// Mirrors the diff_caba zero path; the video word stays
// staged but unread on this path.
fn stage_rebuild(m) {
    h::poke16(m, 0x400696, 0);
    h::poke16(m, 0x400698, 0x14);
    h::poke16(m, 0x400478, 0x100);
    h::poke32(m, 0x400474, 0x400C00);
    h::poke32(m, 0x400C00, 0x400D00);
    h::poke16(m, 0x400C00 + 0x18, 0);
    h::poke32(m, 0x40065A, 0x400B00);
    h::poke32(m, 0xA00066, 0x12345678);
    h::poke16(m, 0x400B00 + 0x2CE, 0);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1CC62 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// G0: no rebuild, fold arm zero. C38-C42 lands in G6A4
// and C36-C38 lands in G6A6; the scaled sum plus C42
// shifted up 16 returns 0xD0000. Mirrors host h0.
h::poke16(m, 0x4006A2, 0);
h::poke16(m, 0x401C38, 0x0010);
h::poke16(m, 0x401C42, 0x0004);
h::poke16(m, 0x401C36, 0x0020);
h::poke16(m, 0x401C2C, 0x0000);
h::poke16(m, 0x40069E, 0x0002);
h::poke16(m, 0x4006A0, 0x0003);
call_1cc62(m, 0);
if m.regs(0)["D0"] != 851968 {
    throw "g0: want D0 851968 got " + m.regs(0)["D0"];
}
if h::rd16(m, 0x4006A4) != 12 {
    throw "g0: want g4 12";
}
if h::rd16(m, 0x4006A6) != 16 {
    throw "g0: want g6 16";
}
print("g0 ok");

// G1: no rebuild, fold arm nonzero. C36-C2C lands in
// G6A4 and C2C-C42 lands in G6A6; the return is
// 0xB8000. Mirrors host h0b.
h::poke16(m, 0x4006A2, 1);
h::poke16(m, 0x401C36, 0x0020);
h::poke16(m, 0x401C2C, 0x0008);
h::poke16(m, 0x401C42, 0x0004);
h::poke16(m, 0x401C38, 0x0000);
h::poke16(m, 0x40069E, 0x0002);
h::poke16(m, 0x4006A0, 0x0003);
call_1cc62(m, 0);
if m.regs(0)["D0"] != 753664 {
    throw "g1: want D0 753664 got " + m.regs(0)["D0"];
}
if h::rd16(m, 0x4006A4) != 24 {
    throw "g1: want g4 24";
}
if h::rd16(m, 0x4006A6) != 4 {
    throw "g1: want g6 4";
}
print("g1 ok");

// G2: rebuild with the fold arm zero. The rebuild
// zero-fills the $401C28 blocks, so both folds read 0
// and the return is 0. Mirrors host h0c.
stage_rebuild(m);
h::poke16(m, 0x40069E, 0x0002);
h::poke16(m, 0x4006A0, 0x0003);
h::poke16(m, 0x4006A2, 0);
call_1cc62(m, 1);
if m.regs(0)["D0"] != 0 {
    throw "g2: want D0 0 got " + m.regs(0)["D0"];
}
if h::rd16(m, 0x4006A4) != 0 {
    throw "g2: want g4 0";
}
if h::rd16(m, 0x4006A6) != 0 {
    throw "g2: want g6 0";
}
if h::rd16(m, 0x401C28) != 0 {
    throw "g2: want out zero";
}
if h::rd16(m, 0x401C42) != 0 {
    throw "g2: want c42 zero";
}
print("g2 ok");

// G3: rebuild with the fold arm nonzero. Same zero
// fill, so the nonzero arm still folds to 0.
stage_rebuild(m);
h::poke16(m, 0x40069E, 0x0002);
h::poke16(m, 0x4006A0, 0x0003);
h::poke16(m, 0x4006A2, 1);
call_1cc62(m, 1);
if m.regs(0)["D0"] != 0 {
    throw "g3: want D0 0 got " + m.regs(0)["D0"];
}
if h::rd16(m, 0x4006A4) != 0 {
    throw "g3: want g4 0";
}
if h::rd16(m, 0x4006A6) != 0 {
    throw "g3: want g6 0";
}
print("g3 ok");
