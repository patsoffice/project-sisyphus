// diff_12f44.rhai - ROM-vs-C differential for the $12F44
// record control. Stages a scratch record plus the
// request and counter cells, calls the entry with the
// record, sub-op, and pointer longs, then asserts the
// plant or the unplant. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12f44.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every byte and
// long the routine reads. The sub-1 unqueue leg runs
// through the hardcoded $4003BC queue and the live
// $1F0E2 entry table, so the hit case peeks the table
// head and stages the record to match it, while the miss
// and exempt cases consult table entry 1 with a
// guaranteed-mismatching id. $12F44 takes the record,
// the sub-op, and the pointer.

import "mach" as h;

// Call the $12F44 entry with record, sub-op, and pointer.
fn call_12f44(m, rec, sub, ptr) {
    h::plant(m, 0x401280, 0x12F44, "12f44", 300, [rec, sub, ptr]);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $12F44 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

// $1D854 IS ATARI'S COPY of the script sis_script_plant points into:
// tools/scriptgen.py decodes the stream into sis_scripts and the port
// plants a pointer there. Staged as the literal, these cases would
// hand the routine an address the program itself never uses.
m.load_elf("build/rom3.elf");
let plant = h::rd32(m, m.address(0, "sis_script_plant"));

h::arm_trap(m);

// R0: sub 0 plants the pointer and wakes the record.
h::poke32(m, 0x400800 + 0x3A, 0);
h::poke8(m, 0x400800 + 0x1A, 0);
h::poke8(m, 0x400800 + 0x18, 0);
call_12f44(m, 0x400800, 0, plant);
if h::rd32(m, 0x400800 + 0x3A) != plant {
    throw "r0: want pointer planted";
}
if m.read(0, 0x400800 + 0x1A) != 3 {
    throw "r0: want mode set";
}
if m.read(0, 0x400800 + 0x18) != 1 {
    throw "r0: want status set";
}
print("r0 ok");

// R2: sub 1 with a queue miss ticks the count.
let e1 = h::rd32(m, 0x1F0E2 + 4);
let e1v = h::rd32(m, e1);
h::poke8(m, 0x400800 + 0x18, 1);
h::poke8(m, 0x400800 + 0x1A, 1);
h::poke8(m, 0x400800 + 0x1E, 0);
h::poke8(m, 0x400800 + 0x1F, 6);
h::poke8(m, 0x400800 + 0x19, (m.read(0, e1 + 1) + 1) & 0xFF);
h::poke32(m, 0x400974, 0x999);
h::poke8(m, 0x40075C, 5);
m.write_bytes(0, 0x4003BC, [0x01, 0xFF]);
call_12f44(m, 0x400800, 1, 0);
if h::rd32(m, 0x400974) != 0x999 {
    throw "r2: want request kept";
}
if m.read(0, 0x40075C) != 4 {
    throw "r2: want count ticked";
}
if m.read(0, 0x400800 + 0x18) != 0 {
    throw "r2: want status cleared";
}
if m.read(0, 0x4003BC) != 0x01 {
    throw "r2: want queue kept";
}
if h::rd32(m, e1) != e1v {
    throw "r2: want entry kept";
}
print("r2 ok");

// R3: the exempt record skips a hittable queue.
h::poke8(m, 0x400800 + 0x18, 1);
h::poke8(m, 0x400800 + 0x1A, 1);
h::poke8(m, 0x400800 + 0x1E, 1);
h::poke8(m, 0x400800 + 0x1F, m.read(0, e1));
h::poke8(m, 0x400800 + 0x19, m.read(0, e1 + 1));
h::poke32(m, 0x400974, 0x999);
h::poke8(m, 0x40075C, 5);
m.write_bytes(0, 0x4003BC, [0x01, 0xFF]);
call_12f44(m, 0x400800, 1, 0);
if m.read(0, 0x400800 + 0x18) != 0 {
    throw "r3: want status cleared";
}
if m.read(0, 0x4003BC) != 0x01 {
    throw "r3: want queue kept";
}
if h::rd32(m, e1) != e1v {
    throw "r3: want entry kept";
}
print("r3 ok");

// R1: sub 1 clears the named request and unqueues.
let e0 = h::rd32(m, 0x1F0E2);
let e0b = m.read(0, e0);
let want1 = 5;
if e0b == 6 {
    want1 = 4;
}
h::poke8(m, 0x400800 + 0x18, 1);
h::poke8(m, 0x400800 + 0x1A, 1);
h::poke8(m, 0x400800 + 0x1E, 0);
h::poke8(m, 0x400800 + 0x1F, e0b);
h::poke8(m, 0x400800 + 0x19, m.read(0, e0 + 1));
h::poke32(m, 0x400974, 0x400800);
h::poke32(m, 0x400978, 0x12345678);
h::poke8(m, 0x40075C, 5);
m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
call_12f44(m, 0x400800, 1, 0);
if h::rd32(m, 0x400974) != 0 {
    throw "r1: want request cleared";
}
if h::rd32(m, 0x400978) != 0 {
    throw "r1: want request tail cleared";
}
if m.read(0, 0x40075C) != want1 {
    throw "r1: want count ticked";
}
if m.read(0, 0x400800 + 0x18) != 0 {
    throw "r1: want status cleared";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "r1: want queue shifted";
}
if m.read(0, e0) != 0 {
    throw "r1: want entry zeroed";
}
print("r1 ok");

// R4: sub 5 leaves the record alone.
h::poke8(m, 0x400800 + 0x18, 1);
h::poke8(m, 0x400800 + 0x1A, 1);
call_12f44(m, 0x400800, 5, 0);
if m.read(0, 0x400800 + 0x18) != 1 {
    throw "r4: want status kept";
}
print("r4 ok");

// R5: negative sub leaves the record alone.
h::poke8(m, 0x400800 + 0x18, 1);
call_12f44(m, 0x400800, 0xFFFFFFFF, 0);
if m.read(0, 0x400800 + 0x18) != 1 {
    throw "r5: want status kept";
}
print("r5 ok");
