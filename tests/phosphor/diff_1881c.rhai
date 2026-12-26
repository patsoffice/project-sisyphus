// diff_1881c.rhai - ROM-vs-C differential for the $1881C
// marble gate leaf. Pokes fixtures into work RAM, calls
// the entry, then asserts registers and memory. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1881c.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// routine touches only its fixture, the stack, and live
// globals. $1881C takes the slot long off the stack (no
// link frame). Sound latch effects stay host-tested,
// except the response values that do not depend on the
// RNG draws.
//
// NOTE (coverage): the level gate, the column miss, the
// far-height fold, and the full plant with its publish
// pair, ground fold, and mode byte. The two RNG draws
// feed the live $4003A6 state, so the velocity halves
// stay host-tested.

import "mach" as h;

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const REC = 0x401650;

// Call the $1881C entry with the slot long.
fn call_1881c(m, slot) {
    h::plant(m, 0x400190, 0x1881C, "1881c", 30, [slot])
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1881C is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// Shared zeroing: the leaf reads the level word, the
// enable byte, the column/row bytes, the G684/688
// publish longs, and the slot words.
fn zero_all(m) {
    h::poke16(m, 0x400394, 0);
    m.poke(0, 0x400760, 0);
    m.poke(0, 0x400697, 0);
    m.poke(0, 0x400699, 0);
    h::poke32(m, 0x400684, 0);
    h::poke32(m, 0x400688, 0);
    h::poke32(m, 0x400800, 0);
    h::poke32(m, 0x400800 + 4, 0);
    h::poke32(m, 0x400800 + 8, 0);
    h::poke32(m, 0x400800 + 0x0C, 0);
    h::poke32(m, 0x400800 + 0x10, 0);
    h::poke32(m, 0x400800 + 0x14, 0);
    m.poke(0, 0x400800 + 0x36, 0);
    m.poke(0, 0x400800 + 0x58, 0);
    m.poke(0, 0x400A9C + 0x18, 0);
    m.poke(0, 0x401650 + 0x18, 0);
}

// Level gate shut returns 0.
zero_all(m);
if call_1881c(m, SLOT) != 0 {
    throw "gate: want D0 0";
}
print("gate ok");

// Column miss: the +0x02 word is not -1.
zero_all(m);
h::poke16(m, 0x400394, 3);
m.poke(0, 0x400760, 1);
m.poke(0, 0x401650 + 0x18, 1);
if call_1881c(m, SLOT) != 0 {
    throw "miss: want D0 0";
}
print("miss ok");

// Far-height fold: the column matches but the height
// word misses, and the difference clears the 12 bar,
// so both velocities negate.
zero_all(m);
h::poke16(m, 0x400394, 3);
m.poke(0, 0x400760, 1);
m.poke(0, 0x400697, 5);
m.poke(0, 0x400699, 7);
m.poke(0, 0x401650 + 0x18, 1);
h::poke16(m, 0x401650 + 2, 0xFFFF);
m.poke(0, 0x401650 + 4, 5);
m.poke(0, 0x401650 + 5, 7);
h::poke16(m, 0x401650 + 6, 9);
h::poke32(m, 0x400800, 5);
h::poke32(m, 0x400800 + 4, 6);
h::poke32(m, 0x400800 + 0x14, 0x00090000);
if call_1881c(m, SLOT) != 1 {
    throw "fold: want D0 1";
}
if h::rd32(m, SLOT) != 0xFFFFFFFB {
    throw "fold: want +0 -5";
}
if h::rd32(m, SLOT + 4) != 0xFFFFFFFA {
    throw "fold: want +4 -6";
}
print("fold ok");

// Full plant: the tile math lines up, so +0x08 and the
// folded ground land with mode 2. The response draws
// stay host-tested: they fold the live RNG state.
zero_all(m);
h::poke16(m, 0x400394, 3);
m.poke(0, 0x400760, 1);
m.poke(0, 0x400697, 5);
m.poke(0, 0x400699, 7);
h::poke32(m, 0x400684, 0x280000);
h::poke32(m, 0x400688, 0x380000);
m.poke(0, 0x401650 + 0x18, 1);
h::poke16(m, 0x401650 + 2, 0xFFFF);
m.poke(0, 0x401650 + 4, 5);
m.poke(0, 0x401650 + 5, 7);
h::poke16(m, 0x401650 + 6, 9);
h::poke32(m, 0x400800, 0x00010000);
h::poke32(m, 0x400800 + 4, 0x00020000);
h::poke32(m, 0x400800 + 0x14, 0x00090000);
if call_1881c(m, SLOT) != 1 {
    throw "plant: want D0 1";
}
if h::rd32(m, SLOT + 8) != 0x70000 {
    throw "plant: want +0x08 70000";
}
if h::rd32(m, SLOT + 0x14) != 0x150000 {
    throw "plant: want +0x14 150000";
}
if m.read(0, SLOT + 0x36) != 2 {
    throw "plant: want +0x36 2";
}
print("plant ok");
