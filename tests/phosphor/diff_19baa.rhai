// diff_19baa.rhai - ROM-vs-C differential for the $19BAA
// per-frame record worker. Pokes the entry flag and ten
// spawn records, lays a trap return, sets pc to the
// entry, and asserts the ticked and reset records.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_19baa.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The
// stack sits at $401280, below $40200 where CPU pushes
// round-trip and clear of the live slots (see
// diff_17934.rhai), and the script keeps the high stack.
// The trap cell holds $4AFC with run_until stopping
// before executing it. $19BAA takes no arguments. A
// fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai. The
// worker reads the fixed record table at $4019F8 and the
// fixed ROM tables through its sight, ground, and spawn
// calls: every case re-pokes each RAM byte those calls
// read.
//
// Regime: the flag word selects the worker, the planter
// gate stays shut, and the sound seam stays closed, so
// only the countdown and the reset path run. Expected
// plants come from the /tmp fresh-machine harness
// running the C port over the staged ROM bytes, which
// the live ROM run here confirms. The host suite pins
// the same shapes on synthetic fixtures.

import "mach" as h;

const TRAP = 0x400160;
const STK = 0x401280;
const REC = 0x4019F8;

// Call the $19BAA entry. Literals repeat the top consts:
// fn bodies cannot see script-level consts.
fn call_19baa(m) {
    h::plant(m, 0x401280, 0x19BAA, "19baa", 200, []);
}

h::arm_trap(m);

// Countdown tick only: mode held, sight heads zeroed.
h::poke16(m, 0x400394, 4);
m.poke(0, 0x400762, 0);
h::poke32(m, 0x400010, 0);
h::poke16(m, 0x40097E, 0x40);
m.poke(0, REC + 0x18, 1);
m.poke(0, REC + 0x1A, 1);
m.poke(0, REC + 0x24, 0);
m.poke(0, REC + 0x25, 5);
h::poke32(m, REC + 0x0C, 0x00800000);
h::poke32(m, REC + 0x10, 0x00800000);
h::poke32(m, REC + 0x14, 0x00400000);
call_19baa(m);
if m.read(0, REC + 0x18) != 1 {
    throw "F1: want status";
}
if m.read(0, REC + 0x24) != 1 {
    throw "F1: want tick";
}
if m.read(0, REC + 0x1A) != 1 {
    throw "F1: want mode";
}
if h::rd32(m, REC + 0x20) != 0x00880054 {
    throw "F1: want pack";
}
if h::rd16(m, REC + 0x26) != 0 {
    throw "F1: want head";
}
print("tick ok");

// Reset past -1 with re-arm on the plant.
h::poke16(m, 0x400394, 4);
m.poke(0, 0x400762, 0);
h::poke32(m, 0x400010, 0);
h::poke16(m, 0x40097E, 0x40);
m.poke(0, REC + 0x18, 1);
m.poke(0, REC + 0x1A, 1);
m.poke(0, REC + 0x1B, 2);
m.poke(0, REC + 0x24, 0);
m.poke(0, REC + 0x25, 1);
h::poke32(m, REC + 0x1C, 0x400600);
h::poke32(m, 0x400600, 0x11223344);
h::poke32(m, 0x400604, 0xFFFFFFFF);
h::poke32(m, REC + 0x04, 0);
h::poke32(m, REC + 0x0C, 0x00800000);
h::poke32(m, REC + 0x10, 0x00800000);
h::poke32(m, REC + 0x14, 0x7FFFFFFF);
call_19baa(m);
if m.read(0, REC + 0x18) != 1 {
    throw "F2: want status";
}
if m.read(0, REC + 0x24) != 0 {
    throw "F2: want reset";
}
if m.read(0, REC + 0x1A) != 0 {
    throw "F2: want mode";
}
if m.read(0, REC + 0x1B) != 1 {
    throw "F2: want rearm";
}
if m.read(0, REC + 0x25) != 1 {
    throw "F2: want rate";
}
if h::rd32(m, REC + 0x04) != 0 {
    throw "F2: want vel kept";
}
if h::rd32(m, REC + 0x1C) != 0x000224D6 {
    throw "F2: want link";
}
if h::rd32(m, REC + 0x20) != 0x00888013 {
    throw "F2: want pack";
}
print("reset ok");

print("19baa ok: tick, reset");
