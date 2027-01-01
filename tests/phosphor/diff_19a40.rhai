// diff_19a40.rhai - ROM-vs-C differential for the $19A40
// spawner-sight planter. Pokes ten spawn records plus
// the row-table redirect, calls the entry, then asserts
// the planted record. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_19a40.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The
// stack sits at $401280, clear of the live slots (see
// diff_17934.rhai). $19A40 takes no arguments. The
// planter reads the fixed ROM pair table at $244F6 and
// the box table at $1F0BA, plants into the fixed record
// table at $4019F8, and runs the $19E42 sight plus the
// $18E6C spawn and the $158AC sound: every case re-pokes
// each RAM byte those calls read.
//
// Regime: nine records busy with a foreign class and one
// free. The first pair plants the free record with class
// (57,63); the second pair finds no free record and the
// planter returns, so the second pass never runs. The
// planted class passes the $19E42 gate, and the scratch
// row table keeps the kind-3 walk on the next path. The
// spawn queue is shut with -1 and the sound seam is
// closed, so the latch never moves. Expected plants come
// from the /tmp fresh-machine harness running the C port
// over the staged ROM bytes, which the live ROM run here
// confirms. The host suite pins the same plant on
// synthetic fixtures.

import "mach" as h;

const TRAP = 0x400160;
const STK = 0x401280;
const REC = 0x4019F8;
const MROWDIR = 0x400500;
const BITSREC = 0x400600;

// Call the $19A40 entry.
fn call_19a40(m) {
    h::plant(m, 0x401280, 0x19A40, "19a40", 200, []);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $19A40 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

// THE LIST THIS ROUTINE PLANTS IS OURS NOW. sis_birdanim is a C array
// of frame pointers that the linker placed in ROM3, so the cursor the
// routine writes names OUR copy and not the address Atari's ROM had.
// The ELF is the only thing that knows where it went.
m.load_elf("build/rom3.elf");
let want_link = m.address(0, "sis_birdanim");

h::arm_trap(m);

// Nine busy records with a foreign class, one free.
let k = 0;
while k < 10 {
    if k == 0 {
        m.poke(0, REC + k * 0x38 + 0x18, 0);
    } else {
        m.poke(0, REC + k * 0x38 + 0x18, 1);
        h::poke32(m, REC + k * 0x38 + 0x0C, 0x00080000);
    }
    k += 1;
}
// Scratch row table for the planted sight walk.
h::poke16(m, 0x40097E, 0x40);
h::poke32(m, 0x400474, MROWDIR);
h::poke32(m, 0x40045C, 0);
h::poke16(m, MROWDIR + 6, 0x1000);
k = 0;
while k < 64 {
    h::poke32(m, MROWDIR + 0x2A + k * 4, BITSREC);
    k += 1;
}
m.poke(0, BITSREC, 0x01);
m.poke(0, BITSREC + 1, 0x02);
m.poke(0, BITSREC + 2, 0x04);
// Spawn queue shut, sound seam closed.
m.poke(0, 0x4003BC, 0xFF);
m.poke(0, 0x4003B8, 1);

call_19a40(m);

// Record 0 planted with class (57,63).
if m.read(0, REC + 0x18) != 1 {
    throw "plant: want status 1";
}
if m.read(0, REC + 0x1A) != 1 {
    throw "plant: want mode 1";
}
if h::rd32(m, REC + 0x0C) != 0x01CC0000 {
    throw "plant: want x";
}
if h::rd32(m, REC + 0x10) != 0x01FC0000 {
    throw "plant: want y";
}
if h::rd32(m, REC + 0x14) != 0x3FD80000 {
    throw "plant: want z";
}
if h::rd32(m, REC + 0x1C) != want_link {
    throw "plant: want link";
}
if h::rd32(m, REC + 0x04) != 0xFFFC0000 {
    throw "plant: want vel";
}
// Sight pack and zeroed heads on the plant.
if h::rd32(m, REC + 0x20) != 0x00B83E88 {
    throw "plant: want pack";
}
if h::rd16(m, REC + 0x26) != 0 {
    throw "plant: want head zero";
}
// Spawn insert ran on the shut queue.
if m.read(0, 0x4001DC) != 0x0F {
    throw "plant: want spawn id";
}
if m.read(0, 0x4001DD) != 0 {
    throw "plant: want spawn arg";
}
if m.read(0, 0x4003BC) != 0 {
    throw "plant: want queue shut";
}
// Other records keep their status.
k = 1;
while k < 10 {
    if m.read(0, REC + k * 0x38 + 0x18) != 1 {
        throw "plant: want busy kept";
    }
    k += 1;
}
print("plant ok");

print("19a40 ok: plant");
