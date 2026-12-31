// diff_15a12.rhai - ROM-vs-C differential for the $15A12
// marble placer. Stages the level cell, the marble slots,
// and the insert tables, calls the entry, then asserts the
// planted slot cells and the sweep effects. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15a12.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every work-RAM byte
// and long the routine reads. The level and entry tables
// stay live ROM: level 0 opens with a -1 entry and plants
// nothing, while level 1 opens with a (0, 0x1F) entry
// pointing at $2276E that plants with the $10 bound trim.
// The R1 plant runs the publish, ground, scroll, and spawn
// leaves on live tables; only the slot cells the routine
// writes as constants or from ROM bytes are asserted,
// never the ground/scroll/table-derived words. $15A12
// takes the class pair as two stack longs.

import "mach" as h;

// Clear both marble slots, staging the holder long and
// the sweep words the later cases read.
fn clear_slots(m) {
    for k in 0..2 {
        let s = 0x4009A4 + k * 0x7C;
        h::poke8(m, s + 0x18, 0);
        h::poke32(m, s + 0x72, 0);
    }
}

// Call the $15A12 entry with the class pair.
fn call_15a12(m, c1, c2, budget) {
    h::plant(m, 0x401280, 0x15A12, "15a12", budget, [c1, c2]);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $15A12 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
// FOR sis_marbpath0, whose address the planted record now holds.
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// R0: level 0 opens with -1, nothing plants.
clear_slots(m);
h::poke16(m, 0x400394, 0);
call_15a12(m, 0x16, 0x10, 60);
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "r0: want slot 0 kept dead";
}
if m.read(0, 0x400A20 + 0x18) != 0 {
    throw "r0: want slot 1 kept dead";
}
print("r0 ok");

// THE GRAPH IS OURS NOW, so the record's +$6E and +$72 hold the address
// of sis_marbpath0 in ROM3 and not Atari's $2276E. Asking the ELF for
// the symbol is the row's own claim; a literal here would be asserting
// where Atari put the nodes, which is tools/romdata.py's.
let SYM_PATH0 = m.address(0, "sis_marbpath0");
if SYM_PATH0 == () {
    throw "sis_marbpath0 is not in build/rom3.elf, so --gc-sections " +
          "dropped it and this row would compare against nothing";
}

// R1: level 1 plants entry 0 with the bound trim.
clear_slots(m);
h::poke8(m, 0x400A20 + 0x19, 0);
h::poke16(m, 0x400394, 1);
h::poke32(m, 0x400474, 0x400500);
h::poke16(m, 0x400500 + 0x18, 0);
m.write_bytes(0, 0x4003BC, [0xFF]);
h::poke8(m, 0x4001DC, 0);
call_15a12(m, 0x20, 0x00, 600);
let s = 0x400A20;
if h::rd32(m, s + 0x6E) != SYM_PATH0 {
    throw "r1: want entry pointer planted, got " +
          h::rd32(m, s + 0x6E).to_hex() + " want " + SYM_PATH0.to_hex();
}
if h::rd32(m, s + 0x72) != SYM_PATH0 {
    throw "r1: want holder pointer planted, got " +
          h::rd32(m, s + 0x72).to_hex() + " want " + SYM_PATH0.to_hex();
}
if m.read(0, s + 0x1B) != 1 {
    throw "r1: want entry flavor planted";
}
if h::rd16(m, s + 0x76) != 0 {
    throw "r1: want low bound planted";
}
if h::rd16(m, s + 0x78) != 0x0F {
    throw "r1: want trimmed high bound";
}
if h::rd32(m, s + 0x0C) != 0x1440000 {
    throw "r1: want x position";
}
if h::rd32(m, s + 0x10) != 0x11C0000 {
    throw "r1: want y position";
}
if m.read(0, s + 0x18) != 1 {
    throw "r1: want slot live";
}
if m.read(0, s + 0x1A) != 0x20 {
    throw "r1: want slot mode";
}
if h::rd16(m, s + 0x6C) != 0xFFFF {
    throw "r1: want timer set";
}
if h::rd32(m, s + 0x04) != 0 {
    throw "r1: want velocity cleared";
}
if h::rd32(m, s + 0x00) != 0 {
    throw "r1: want velocity cleared lo";
}
if h::rd32(m, s + 0x22) != 0 {
    throw "r1: want scroll kept";
}
if h::rd32(m, s + 0x26) != 0 {
    throw "r1: want scroll shifted";
}
if m.read(0, s + 0x36) != 0 {
    throw "r1: want state clear";
}
if m.read(0, s + 0x58) != 0 {
    throw "r1: want shape clear";
}
for k in 0..5 {
    if h::rd16(m, s + 0x38 + k * 6) != 0 {
        throw "r1: want triplet words clear";
    }
}
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "r1: want other slot kept dead";
}
if m.read(0, 0x4001DC) != 2 {
    throw "r1: want spawn flavor inserted";
}
if m.read(0, 0x4001DD) != 0 {
    throw "r1: want spawn index inserted";
}
if m.read(0, 0x4003BC) != 0 {
    throw "r1: want queue advanced";
}
print("r1 ok");

// R2: full table breaks to a sweep kill.
clear_slots(m);
h::poke16(m, 0x400394, 0);
h::poke8(m, 0x4009A4 + 0x18, 1);
h::poke16(m, 0x4009A4 + 0x76, 0x20);
h::poke16(m, 0x4009A4 + 0x78, 0x00);
h::poke8(m, 0x4009A4 + 0x19, 0x42);
h::poke8(m, 0x400A20 + 0x18, 1);
h::poke16(m, 0x400A20 + 0x76, 0x77);
h::poke16(m, 0x400A20 + 0x78, 0x78);
h::poke8(m, 0x400A20 + 0x19, 8);
let ke = h::rd32(m, 0x1F0E2);
h::poke8(m, ke, 2);
h::poke8(m, ke + 1, 0x42);
m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
call_15a12(m, 0x20, 0x00, 60);
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "r2: want stale slot cleared";
}
if m.read(0, ke) != 0 {
    throw "r2: want entry zeroed";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "r2: want queue shifted";
}
if m.read(0, 0x400A20 + 0x18) != 1 {
    throw "r2: want other slot kept";
}
print("r2 ok");
