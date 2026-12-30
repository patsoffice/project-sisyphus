// diff_12d46.rhai - ROM-vs-C differential for the $12D46
// record planter, ported as sis_drive_plant in src/drive.c. Pokes the +0x18 status bytes of the 25
// live records, calls the entry with the pointer argument,
// then asserts the planted record fields, or their silence
// when the table is full. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12d46.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes all 25 status
// bytes, so every case is deterministic whatever the reset
// state holds. The stack sits at $401280: the entry saves
// D2 and stages the recctl call on it. $12D46 takes one
// long argument at 4(SP): the pointer the sub-0 plant
// stores. D0 is not asserted: the entry returns the recctl
// residue on the hit path and -1 on a miss, both dead at
// the only caller $12FD0, so the C port is void like
// sis_recctl and the script pins memory only.

import "mach" as h;

// WHAT THIS FILE WAS BEFORE: a ROM characterization test, green against
// the stock set for as long as $12D46 was unported, so both vectors
// below were checked against Atari's own behavior first.
let m = open_lenient("marblemadness", "build/romset-mod");

// Poke the +0x18 bytes of all 25 records, clearing only
// the keep-th.
fn stage(m, keep) {
    for k in 0..25 {
        let rec = h::rd32(m, 0x1F016 + k * 4);
        if k == keep {
            h::poke8(m, rec + 0x18, 0);
        } else {
            h::poke8(m, rec + 0x18, 1);
        }
    }
}

// Call the $12D46 entry with the pointer argument.
fn call_12d46(m, ptr) {
    h::plant(m, 0x401280, 0x12D46, "12d46", 60, [ptr]);
}

// $1D854 IS ATARI'S COPY of the script sis_script_plant points into:
// tools/scriptgen.py decodes the stream into sis_scripts and the port
// plants a pointer there. Staged as the literal, these cases would
// hand the routine an address the program itself never uses.
m.load_elf("build/rom3.elf");
let plant = h::rd32(m, m.address(0, "sis_script_plant"));

h::arm_trap(m);

// G0: a clear record plants through sub 0.
stage(m, 2);
call_12d46(m, plant);
let g0 = h::rd32(m, 0x1F016 + 2 * 4);
if h::rd32(m, g0 + 0x3A) != plant {
    throw "g0: want ptr 1D854";
}
if m.read(0, g0 + 0x1A) != 3 {
    throw "g0: want mode 3";
}
if m.read(0, g0 + 0x18) != 1 {
    throw "g0: want status 1";
}
print("g0 ok");

// G1: a full table leaves the records alone.
for k in 0..25 {
    let rec = h::rd32(m, 0x1F016 + k * 4);
    h::poke8(m, rec + 0x18, 2);
}
h::poke32(m, h::rd32(m, 0x1F016) + 0x3A, 0x12345678);
call_12d46(m, plant);
if h::rd32(m, h::rd32(m, 0x1F016) + 0x3A) != 0x12345678 {
    throw "g1: want ptr kept";
}
if m.read(0, h::rd32(m, 0x1F016) + 0x18) != 2 {
    throw "g1: want status kept";
}
print("g1 ok");
