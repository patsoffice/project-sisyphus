// diff_175c8.rhai - ROM-vs-C differential for the $175C8
// acid-home leaf. Pokes fixtures into work RAM, calls
// the entry, then asserts registers and memory. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_175c8.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// routine touches only its fixture, the stack, and live
// globals. $175C8 takes the slot long at (A6+8). Sound
// latch effects stay host-tested, except the planted
// bytes the leaf itself owns.
//
// NOTE (coverage): the level gate, the all-dead walk,
// the -1 record hit with its sub-9 plant, and the live
// miss. The last two also preset D2 to a marker to pin
// the no-hit return register: the disassembly falls out
// with the D2 scratch byte still set, so a nonzero D0
// there would show the hardware leaking scratch.

import "mach" as h;

// THE PATCHED IMAGE, AND NOT THE ONE ON THE COMMAND LINE. check-phosphor
// runs this with --machine marblemadness $(MAME_ROMS), which is Atari's
// stock set, so a script that never opens a romset compares Atari with
// the model and says nothing about our port. This line was missing when
// $13D38 was ported: its differential passed green with a deliberate bug
// in the port, which is how the omission came to light.
let m = open_lenient("marblemadness", "build/romset-mod");

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const REC = 0x401482;
const AP = 0x400A30;

// Call the $175C8 entry with the slot long.
fn call_175c8(m, slot) {
    h::plant(m, 0x400190, 0x175C8, "175c8", 30, [slot])
}

h::arm_trap(m);

// Shared zeroing: the leaf reads the level word, the
// marble publish words, and the slot bytes.
fn zero_all(m) {
    h::poke16(m, 0x400394, 0);
    h::poke16(m, 0x400690, 0);
    h::poke16(m, 0x400692, 0);
    h::poke32(m, 0x400800, 0);
    h::poke32(m, 0x400800 + 4, 0);
    m.poke(0, 0x400800 + 0x18, 0);
    m.poke(0, 0x400800 + 0x1A, 0);
    m.poke(0, 0x400800 + 0x57, 0);
    m.poke(0, 0x400800 + 0x58, 0);
    m.poke(0, 0x400800 + 0x59, 0);
    m.poke(0, 0x400800 + 0x5A, 0);
    m.poke(0, 0x400800 + 0x5A + 1, 0);
    m.poke(0, 0x400800 + 0x5A + 2, 0);
    m.poke(0, 0x400800 + 0x5A + 3, 0);
    m.poke(0, 0x400800 + 0x5F, 0);
    m.poke(0, 0x400800 + 0x60, 0);
    m.poke(0, 0x401482 + 0x18, 0);
}

// Level gate shut returns 0.
zero_all(m);
if call_175c8(m, SLOT) != 0 {
    throw "gate: want D0 0";
}
print("gate ok");

// ALL-DEAD WALK: NONZERO, AND NOT THE REGISTER. With no record live
// the ROM never writes D2 in the loop and hands back the CALLER'S,
// which a full playthrough measures as $400692 on all 539 such calls,
// so $123DA reads $FFFFFF92 and runs the query. Our caller is our own
// C and has no such leftover, so what the port reproduces is the only
// part the caller can see: a nonzero answer.
//
// TWO DIFFERENT D2 VALUES, which is the assertion the old vector could
// not make. It staged $12345678 and demanded $78 back, pinning Atari's
// register; this stages two and demands the SAME nonzero answer from
// both, so a port that went back to reading the register fails here
// and so does one that answers zero.
zero_all(m);
h::poke16(m, 0x400394, 2);
m.set_reg(0, "D2", 0x12345678);
let dead_a = call_175c8(m, SLOT);

zero_all(m);
h::poke16(m, 0x400394, 2);
m.set_reg(0, "D2", 0x00000000);
let dead_b = call_175c8(m, SLOT);

if dead_a == 0 {
    throw "dead: answered zero, so the caller would skip the query " +
          "the ROM runs on every acid-free level";
}
if dead_a != dead_b {
    throw "dead: the answer followed D2 - got $" + dead_a.to_hex() +
          " then $" + dead_b.to_hex() + ", so the port is reading the " +
          "caller's register rather than its own flag";
}
print("dead nonzero ok");

// -1 record hit: the window overlaps, the sub-9 plants,
// the record stamps 0x1C, and D0 is 1.
zero_all(m);
h::poke16(m, 0x400394, 2);
m.poke(0, 0x401482 + 0x18, 1);
h::poke32(m, 0x401482 + 0x3A, 0x400A30);
h::poke32(m, 0x400A30, 0xFFFFFFFF);
m.poke(0, 0x401482 + 0x19, 0x0B);
if call_175c8(m, SLOT) != 1 {
    throw "hit: want D0 1";
}
if m.read(0, SLOT + 0x58) != 0x0B {
    throw "hit: want +0x58 0B";
}
if m.read(0, SLOT + 0x1A) != 9 {
    throw "hit: want +0x1A 9";
}
if m.read(0, 0x401482 + 0x25) != 0x1C {
    throw "hit: want rec +0x25 1C";
}
print("hit ok");

// Live miss with a zeroed D2: the column is far
// outside the window, and the live record stamps its
// window low byte, 0x6E, over the scratch.
zero_all(m);
h::poke16(m, 0x400394, 2);
m.set_reg(0, "D2", 0);
m.poke(0, 0x401482 + 0x18, 1);
h::poke32(m, 0x401482 + 0x3A, 0x400A30);
h::poke32(m, 0x400A30, 0xFFFFFFFF);
h::poke16(m, 0x401482 + 0x0C, 100);
if call_175c8(m, SLOT) != 0x6E {
    throw "miss: want D0 6E";
}
print("miss ok");

// Live miss with a D2 marker: the live record stamps
// its window low byte over the scratch, so the
// fall-through returns 0x6E.
zero_all(m);
h::poke16(m, 0x400394, 2);
m.set_reg(0, "D2", 0x12345678);
m.poke(0, 0x401482 + 0x18, 1);
h::poke32(m, 0x401482 + 0x3A, 0x400A30);
h::poke32(m, 0x400A30, 0xFFFFFFFF);
h::poke16(m, 0x401482 + 0x0C, 100);
m.poke(0, 0x401482 + 0x19, 7);
if call_175c8(m, SLOT) != 0x6E {
    throw "missmark: want D0 6E";
}
print("miss leak ok");
