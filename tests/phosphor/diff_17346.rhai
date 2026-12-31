// diff_17346.rhai - ROM-vs-C differential for the $17346
// acid transition spawner. Stages the seven stride-$42
// acid records at $401482 (dead, plus sweep victims),
// the level word $400394, the RNG seed $4003A6, the
// ground cells, a zero-cap height table, an empty queue
// at $4003BC, and a zeroed spawn table at $4001DC, calls
// the entry with the two class bytes, then asserts the
// plant, the sweep, the shared cells, and the spawn
// slots. Throws on mismatch.
//
// The expectations below are tests/models/setup_model.py
// GH0/GH1 vectors: the fixed arms plant the live L5
// chains ($240E6/$2410A) and the random arm the live
// $23D66 table ($23FFE chain), all ROM reads. The $1CC62
// fold is 0: the zero height-table cap makes the rebuild
// zero the extent block, clobbering the staged ground
// cells the fold reads. The queue shift reads the live
// $1F0E2 box table, so only the spawn slots (first free
// takes, queue-independent) are asserted exactly; the
// host test pins the exact queue order with a controlled
// box table. The sweep unqueue finds no (0x0E, victim-id)
// entry, so it never fires. $17346 takes the two class
// bytes on the stack.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_17346.rhai \
//     --machine marblemadness <roms>
//
// ONE THING CANNOT FAIL HERE AND IS COVERED ELSEWHERE: the
// order of sis_publish_point and sis_ground. The ROM
// publishes the point FIRST and asks for the ground after,
// so the ground describes the new position. Swapping them
// was MEASURED against every vector below and changed
// nothing, because the zero-cap height table these fixtures
// stage makes sis_ground answer 0 either way, and the extent
// block a real table would rebuild sits outside the
// debugger-backed window. Group J of tests/test_acid.c stubs
// both calls and pins the order from out there instead.
//
// IT OPENS romset-mod ITSELF. This script used to take the
// machine --machine pre-binds, which is Atari's chips: with
// $17346 ported, every vector below would have compared
// Atari's code against Atari's and passed whatever the port
// did. No boot is needed or wanted even so: each case
// re-pokes every fixture byte the routine reads, and the
// entry table stays live ROM.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
// THE ROUTES ARE OURS NOW, so a planted cursor holds the address of a
// sis_acidchain or sis_acidpath in ROM3 and not Atari's $23Exx. Asking
// the ELF is the row's own claim; a literal would be asserting where
// Atari put the stops, which is tools/romdata.py's.
m.load_elf("build/rom3.elf");
let SYM = #{};
for nm in ["sis_acidpath0", "sis_acidpath1", "sis_acidchain1",
           "sis_acidchain8", "sis_acidchain12"] {
    let a = m.address(0, nm);
    if a == () {
        throw nm + " is not in build/rom3.elf, so --gc-sections dropped " +
              "it and this row would compare against nothing";
    }
    SYM[nm] = a;
}

// Stage the seven acid records: all dead with id 7,
// record 0 live with the given sweep words and id,
// record 1 live with idle words and id.
fn stage_recs(m, w0, w136, id0, id1) {
    for k in 0..7 {
        let s = 0x401482 + k * 0x42;
        h::poke8(m, s + 0x18, 0);
        h::poke8(m, s + 0x19, 7);
        h::poke32(m, s + 0x30, 0x00FF0000);
        h::poke16(m, s + 0x34, 0);
        h::poke16(m, s + 0x36, 0);
    }
    h::poke8(m, 0x401482 + 0x18, 1);
    h::poke16(m, 0x401482 + 0x34, w0);
    h::poke8(m, 0x401482 + 0x19, id0);
    h::poke32(m, 0x401482 + 0x30, 0x00FF0000);
    h::poke8(m, 0x401482 + 0x42 + 0x18, 1);
    h::poke16(m, 0x401482 + 0x42 + 0x34, 0x05);
    h::poke16(m, 0x401482 + 0x42 + 0x36, w136);
    h::poke8(m, 0x401482 + 0x42 + 0x19, id1);
    h::poke32(m, 0x401482 + 0x42 + 0x30, 0x00FF0000);
}

// Stage the shared environment: the fold inputs, the
// scroll, the publish height, the zero-cap table, the
// seed, an empty queue, and a zeroed spawn table. The
// $4001C28 extent block and the $4001Cxx ground cells
// are outside the debugger-backed window, so they stay
// unstaged: the zero cap forces the rebuild down the
// zero arm, which zeroes whatever they hold before the
// fold reads them, and the host test pins the exact
// zeroed extent words.
fn stage_env(m, seed) {
    h::poke16(m, 0x4006A2, 0);
    h::poke16(m, 0x40069E, 0x0002);
    h::poke16(m, 0x4006A0, 0x0003);
    h::poke16(m, 0x400696, 0);
    h::poke16(m, 0x400698, 0);
    h::poke16(m, 0x40097E, 0x0040);
    h::poke32(m, 0x400474, 0x400380);
    h::poke16(m, 0x400398, 0);
    h::poke16(m, 0x400396, 0);
    for o in 0..0x20 {
        h::poke8(m, 0x4003BC + o, 0xFF);
    }
    for o in 0..0x1B2 {
        h::poke8(m, 0x4001DC + o, 0);
    }
    h::poke16(m, 0x4003A6, seed);
}

// Call the $17346 entry with the two class bytes. The
// prologue reads the low bytes at (0x27,SP)/(0x2B,SP)
// after its eight-register push, so with a7 set straight
// at the frame the trap goes first, then the two longs.
fn call_17346(m, c1, c2) {
    h::plant(m, 0x401280, 0x17346, "17346", 300, [c1, c2]);
}

h::arm_trap(m);

// F0: two fixed spawns (level 5, c1 0x1A, c2 0) plus
// one sweep clear. No random arm: the seed stays put.
h::poke16(m, 0x400394, 5);
stage_recs(m, 0x1A, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
call_17346(m, 0x1A, 0);
if h::rd16(m, 0x4003A6) != 0x1234 {
    throw "f0: want seed untouched";
}
if m.read(0, 0x401482 + 0x18) != 0 {
    throw "f0: want victim cleared";
}
if m.read(0, 0x401482 + 0x42 + 0x18) != 1 {
    throw "f0: want keeper live";
}
for k in 2..7 {
    if m.read(0, 0x401482 + k * 0x42 + 0x18) != (if k == 5 || k == 6 { 1 } else { 0 }) {
        throw "f0: want spawn liveness";
    }
}
if h::rd16(m, 0x401482 + 6 * 0x42 + 0x0C) != 0x0180 {
    throw "f0: want rec6 x";
}
if h::rd16(m, 0x401482 + 6 * 0x42 + 0x10) != 0x0140 {
    throw "f0: want rec6 y";
}
if h::rd32(m, 0x401482 + 6 * 0x42) != 0xFFF80000 {
    throw "f0: want rec6 vel";
}
if h::rd32(m, 0x401482 + 6 * 0x42 + 0x28) != 0x0048FF34 {
    throw "f0: want rec6 pack";
}
if h::rd32(m, 0x401482 + 6 * 0x42 + 0x2C) != SYM.sis_acidpath0 + 4 {
    throw "f0: want rec6 target";
}
if h::rd16(m, 0x401482 + 5 * 0x42 + 0x0C) != 0x0190 {
    throw "f0: want rec5 x";
}
if h::rd32(m, 0x401482 + 5 * 0x42 + 0x28) != 0x0050FF20 {
    throw "f0: want rec5 pack";
}
if h::rd32(m, 0x401482 + 5 * 0x42 + 0x2C) != SYM.sis_acidpath1 + 4 {
    throw "f0: want rec5 target";
}
if h::rd32(m, 0x401482 + 6 * 0x42 + 0x14) != 0 {
    throw "f0: want rec6 ground";
}
if h::rd16(m, 0x400690) != 0x0190 {
    throw "f0: want g690";
}
if h::rd16(m, 0x400692) != 0x0158 {
    throw "f0: want g692";
}
if h::rd16(m, 0x4006A4) != 0 {
    throw "f0: want g6a4 folded";
}
if h::rd16(m, 0x4006A6) != 0 {
    throw "f0: want g6a6 folded";
}
if m.read(0, 0x4001DC) != 0x0E {
    throw "f0: want spawn bank";
}
print("f0 ok");

// F1: one random spawn (level 2, c1 0x25, c2 0x24)
// plus one sweep clear. The draw steps the seed.
h::poke16(m, 0x400394, 2);
stage_recs(m, 0x25, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
call_17346(m, 0x25, 0x24);
if h::rd16(m, 0x4003A6) != 0x48D1 {
    throw "f1: want stepped seed";
}
if m.read(0, 0x401482 + 0x18) != 0 {
    throw "f1: want victim cleared";
}
if m.read(0, 0x401482 + 0x42 + 0x18) != 1 {
    throw "f1: want keeper live";
}
for k in 2..6 {
    if m.read(0, 0x401482 + k * 0x42 + 0x18) != 0 {
        throw "f1: want mid recs dead";
    }
}
if m.read(0, 0x401482 + 6 * 0x42 + 0x18) != 1 {
    throw "f1: want spawn live";
}
if m.read(0, 0x401482 + 6 * 0x42 + 0x1B) != 5 {
    throw "f1: want spawn kind";
}
if h::rd16(m, 0x401482 + 6 * 0x42 + 0x0C) != 0x01E8 {
    throw "f1: want rec6 x";
}
if h::rd16(m, 0x401482 + 6 * 0x42 + 0x10) != 0x01D8 {
    throw "f1: want rec6 y";
}
if h::rd32(m, 0x401482 + 6 * 0x42) != 0xFFF80000 {
    throw "f1: want rec6 vel";
}
if h::rd32(m, 0x401482 + 6 * 0x42 + 0x28) != 0x0078FEB4 {
    throw "f1: want rec6 pack";
}
if h::rd32(m, 0x401482 + 6 * 0x42 + 0x2C) != SYM.sis_acidchain1 + 4 {
    throw "f1: want rec6 target";
}
if h::rd32(m, 0x401482 + 6 * 0x42 + 0x14) != 0 {
    throw "f1: want rec6 ground";
}
if h::rd16(m, 0x400690) != 0x01E8 {
    throw "f1: want g690";
}
if h::rd16(m, 0x400692) != 0x01D8 {
    throw "f1: want g692";
}
if m.read(0, 0x4001DC) != 0x0E {
    throw "f1: want spawn bank";
}
if m.read(0, 0x4001DC + 1) != 7 {
    throw "f1: want spawn id";
}
print("f1 ok");

// F2: THE SIX-CHAIN ARM, AND A FULL ARRAY ABANDONING THE
// WALK. Level 2's list is one region-5 entry (lo $0E, hi
// $24) and six region-6 ones (lo $11, hi $2A), all random.
// Crossing out through $2A skips the first and matches all
// six of the others, so entry 2 plants from the +$20
// sub-table until the array fills and entry 3 finds nothing.
//
// THE SEED IS WHAT PROVES THE ABANDON. $173B0 draws once per
// ENTRY, before the plant loop, so a walk that carried on
// after a full array would draw five more times. One step
// says it stopped; six says it did not.
h::poke16(m, 0x400394, 2);
stage_recs(m, 0x25, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
call_17346(m, 0x2B, 0x2A);
if h::rd16(m, 0x4003A6) != 0x48D1 {
    throw "f2: want ONE draw, the walk abandoned";
}
for k in 2..7 {
    if m.read(0, 0x401482 + k * 0x42 + 0x18) != 1 {
        throw "f2: want all five free slots taken";
    }
}
// sis_acidfree answers the LAST free slot, so the chains land
// in descending record order: $2400E into 6, then 5, 4, 3, 2.
if h::rd32(m, 0x401482 + 6 * 0x42 + 0x30) != SYM.sis_acidchain8 {
    throw "f2: want rec6 on the first chain of the +$20 table";
}
if h::rd32(m, 0x401482 + 2 * 0x42 + 0x30) != SYM.sis_acidchain12 {
    throw "f2: want rec2 on the fifth";
}
if m.read(0, 0x401482 + 6 * 0x42 + 0x1B) != 6 {
    throw "f2: want region 6";
}
print("f2 ok (five taken, one draw)");

// F3: A CROSSING THAT STARTS INSIDE THE SPAN SPAWNS NOTHING.
// Level 5's first two entries are lo $00, hi $19. Arriving at
// $00 from $10 lands on the bound from WITHIN the span, which
// $17388's `blt` and $17392's `ble` both reject. Without that
// pair every band crossing inside a span would spawn again.
h::poke16(m, 0x400394, 5);
stage_recs(m, 0x25, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
call_17346(m, 0x10, 0x00);
for k in 2..7 {
    if m.read(0, 0x401482 + k * 0x42 + 0x18) != 0 {
        throw "f3: want nothing spawned from inside the span";
    }
}
print("f3 ok (inside the span, no spawn)");

// F4: THE SWEEP RETIRES THROUGH THE UPPER BOUND TOO. Record 2
// is staged for the span $06..$20 and the crossing leaves at
// the top. Entries 3 and 4 carry that same span, but $21
// equals neither of their bounds, so nothing spawns and the
// sweep is alone in the window.
h::poke16(m, 0x400394, 5);
stage_recs(m, 0x25, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
h::poke8(m, 0x401482 + 2 * 0x42 + 0x18, 1);
h::poke16(m, 0x401482 + 2 * 0x42 + 0x34, 0x06);
h::poke16(m, 0x401482 + 2 * 0x42 + 0x36, 0x20);
h::poke8(m, 0x401482 + 2 * 0x42 + 0x19, 0x55);
call_17346(m, 0x20, 0x21);
if m.read(0, 0x401482 + 2 * 0x42 + 0x18) != 0 {
    throw "f4: want the upper bound to retire it";
}
print("f4 ok (retired through band_hi)");

// F5: AND IT HOLDS ON THE BOUND. The same record, with the
// crossing arriving AT $06 and going no further: $17584's
// `blt` is strict, so sitting on the bound is still inside.
// An inclusive compare here would retire every pool the
// moment the scroll touched its edge.
stage_recs(m, 0x25, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
h::poke8(m, 0x401482 + 2 * 0x42 + 0x18, 1);
h::poke16(m, 0x401482 + 2 * 0x42 + 0x34, 0x06);
h::poke16(m, 0x401482 + 2 * 0x42 + 0x36, 0x20);
h::poke8(m, 0x401482 + 2 * 0x42 + 0x19, 0x55);
call_17346(m, 0x06, 0x06);
if m.read(0, 0x401482 + 2 * 0x42 + 0x18) != 1 {
    throw "f5: want the lower bound itself to be inside";
}
// And the same at the top, where $1759A's `ble` is the strict
// one. The two bounds are separate compares in the ROM and a
// port can get one right and the other wrong.
stage_env(m, 0x1234);
h::poke8(m, 0x401482 + 2 * 0x42 + 0x18, 1);
h::poke16(m, 0x401482 + 2 * 0x42 + 0x34, 0x06);
h::poke16(m, 0x401482 + 2 * 0x42 + 0x36, 0x20);
call_17346(m, 0x20, 0x20);
if m.read(0, 0x401482 + 2 * 0x42 + 0x18) != 1 {
    throw "f5: want the upper bound itself to be inside";
}
print("f5 ok (strict on both bounds)");

// F6: THE VELOCITY CLEAR, which only a DIRTY SLOT can show.
// $1D242 branches on the velocity it is handed: a zero one
// picks the x axis first, a non-zero one picks y. A pool
// spawns on top of whatever record died there last, so
// without $17468's clear the first step of a new pool
// depends on the direction the old one was traveling.
h::poke16(m, 0x400394, 5);
stage_recs(m, 0x25, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
h::poke32(m, 0x401482 + 6 * 0x42, 0x00010000);
call_17346(m, 0x1A, 0x00);
if h::rd32(m, 0x401482 + 6 * 0x42) != 0xFFF80000 {
    throw "f6: want the x step a cleared slot gives";
}
if h::rd32(m, 0x401482 + 6 * 0x42 + 0x04) != 0 {
    throw "f6: want no y step";
}
print("f6 ok (dirty slot cleared)");

// F7: AN ENTRY WHOSE CHAIN IS ALREADY LIVE IS SKIPPED.
// $1736E asks sis_acidheld before anything else, and it
// matches on path_start. Staging record 2 onto entry 1's own
// chain leaves only entry 2 to spawn, so one pool arrives
// instead of two and it carries the SECOND chain.
h::poke16(m, 0x400394, 5);
stage_recs(m, 0x25, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
h::poke8(m, 0x401482 + 2 * 0x42 + 0x18, 1);
h::poke32(m, 0x401482 + 2 * 0x42 + 0x30, SYM.sis_acidpath0);
call_17346(m, 0x1A, 0x00);
if m.read(0, 0x401482 + 5 * 0x42 + 0x18) != 0 {
    throw "f7: want only ONE spawn, entry 1 being held";
}
if h::rd32(m, 0x401482 + 6 * 0x42 + 0x30) != SYM.sis_acidpath1 {
    throw "f7: want the unheld entry's chain";
}
print("f7 ok (held entry skipped)");
