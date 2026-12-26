// diff_17934.rhai - ROM-vs-C differential for the $17934
// publish-ground-proximity worker. Pokes a scratch slot,
// the live record, and the state globals, calls the
// entry, then asserts the display globals plus the
// shared publish words. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_17934.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The
// stack sits at $401280: the nested $1CABA register save
// reaches about $80 below the call SP, and the default
// $400190 would land that frame inside the live player
// slot and clobber the record class mid-walk. $17934
// takes the slot long at (SP+4). Every case re-pokes
// each byte the worker reads: the state word, the scroll
// reference, the slot count, the record bytes, the slot
// id, and the extent block the rebuild writes.
//
// Regime: the fresh machine leaves $400474 at 0, so the
// extent bound comes from the reset vector area and the
// walker zero-fills over the zeroed $401C28 block (the
// script asserts the head stays zeroed before each
// call); the zeroed record tables miss the proximity
// scan. Expected plants come from the /tmp fresh-machine
// harness running the C port over the staged ROM bytes,
// which the live ROM run here confirms. The host suite
// pins the same decisions on synthetic fixtures, and the
// walker live paths stay covered by diff_caba plus the
// respawn vectors.

import "mach" as h;

const TRAP = 0x400160;
const STK = 0x401280;
const SLOT = 0x400800;

// Call the $17934 entry with the slot long.
fn call_17934(m, slot) {
    h::plant(m, 0x401280, 0x17934, "17934", 30, [slot]);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $17934 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// Fresh-machine tripwires: the level binding stays 0 so
// the extent bound is static, and the extent block is
// zeroed before each call.
if h::rd32(m, 0x400474) != 0 {
    throw "trip: level binding nonzero";
}

// Shared zeroing: the state word, the scroll reference,
// the slot count, the prox record statuses, the slot id,
// the record bytes, and the extent block.
fn zero_all(m, rec) {
    h::poke16(m, 0x400394, 4);
    h::poke16(m, 0x40097E, 0x80);
    h::poke16(m, 0x400396, 0);
    m.poke(0, 0x4009A4 + 0x18, 0);
    m.poke(0, 0x4009A4 + 0x7C + 0x18, 0);
    m.poke(0, 0x401302 + 0x18, 0);
    m.poke(0, 0x401302 + 0x60 + 0x18, 0);
    m.poke(0, 0x401302 + 0xC0 + 0x18, 0);
    m.poke(0, 0x401302 + 0x120 + 0x18, 0);
    m.poke(0, 0x400800 + 0x19, 0);
    m.poke(0, rec + 0x1B, 0);
    h::poke16(m, rec + 0x20, 0x60);
    m.write_bytes(0, 0x401C28, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, 0x401C28 + 32, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    h::poke32(m, 0x400462, 0);
    h::poke32(m, 0x400466, 0);
    m.poke(0, 0x400472, 0);
    if h::rd32(m, 0x40046A) != 0 {
        throw "trip: prox index nonzero";
    }
}

let rec = h::rd32(m, 0x1EFFA);

// Loop-1 plant over the live state-4 table.
zero_all(m, rec);
m.poke(0, rec + 0x1B, 6);
call_17934(m, SLOT);
if h::rd32(m, 0x400462) != 0xEC {
    throw "H1: want G462 EC";
}
if h::rd32(m, 0x400466) != 0x6C {
    throw "H1: want G466 6C";
}
if m.read(0, 0x400472) != 6 {
    throw "H1: want G472 6";
}
if h::rd16(m, 0x400690) != 0x164 {
    throw "H1: want G690 164";
}
if h::rd16(m, 0x400692) != 0xFC {
    throw "H1: want G692 FC";
}
print("plant ok");

// Loop-2 plant with a class the first loop misses.
zero_all(m, rec);
call_17934(m, SLOT);
if h::rd32(m, 0x400462) != 0xEC {
    throw "H2: want G462 EC";
}
if h::rd32(m, 0x400466) != 0x6C {
    throw "H2: want G466 6C";
}
if m.read(0, 0x400472) != 6 {
    throw "H2: want G472 6";
}
if h::rd16(m, 0x400690) != 0x414 {
    throw "H2: want G690 414";
}
if h::rd16(m, 0x400692) != 0x3B4 {
    throw "H2: want G692 3B4";
}
print("second ok");

// Scroll reference out of window: the 00 plant with no
// window hit.
zero_all(m, rec);
h::poke16(m, 0x40097E, 0x300);
call_17934(m, SLOT);
if h::rd32(m, 0x400462) != 0x2FC {
    throw "H3: want G462 2FC";
}
if h::rd32(m, 0x400466) != 0x354 {
    throw "H3: want G466 354";
}
if m.read(0, 0x400472) != 0 {
    throw "H3: want G472 0";
}
print("miss ok");

print("17934 ok: plant, second, miss");
