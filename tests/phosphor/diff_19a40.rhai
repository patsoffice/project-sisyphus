// diff_19a40.rhai - ROM-vs-C differential for the $19A40
// spawner-sight planter. Pokes ten spawn records plus
// the row-table redirect, lays a trap return, sets pc to
// the entry, and asserts the planted record. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_19a40.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The
// stack sits at $401280, below $40200 where CPU pushes
// round-trip and clear of the live slots (see
// diff_17934.rhai), and the script keeps the high stack.
// The trap cell holds $4AFC with run_until stopping
// before executing it. $19A40 takes no arguments. A
// fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai. The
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

const TRAP = 0x400160;
const STK = 0x401280;
const REC = 0x4019F8;
const MROWDIR = 0x400500;
const BITSREC = 0x400600;

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Call the $19A40 entry. Literals repeat the top consts:
// fn bodies cannot see script-level consts.
fn call_19a40(m) {
    poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x19A40);
    m.run_until(0, 0x400160, 200);
    check_clean(m, "19a40");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Nine busy records with a foreign class, one free.
let k = 0;
while k < 10 {
    if k == 0 {
        m.poke(0, REC + k * 0x38 + 0x18, 0);
    } else {
        m.poke(0, REC + k * 0x38 + 0x18, 1);
        poke32(m, REC + k * 0x38 + 0x0C, 0x00080000);
    }
    k += 1;
}
// Scratch row table for the planted sight walk.
poke16(m, 0x40097E, 0x40);
poke32(m, 0x400474, MROWDIR);
poke32(m, 0x40045C, 0);
poke16(m, MROWDIR + 6, 0x1000);
k = 0;
while k < 64 {
    poke32(m, MROWDIR + 0x2A + k * 4, BITSREC);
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
if rd32(m, REC + 0x0C) != 0x01CC0000 {
    throw "plant: want x";
}
if rd32(m, REC + 0x10) != 0x01FC0000 {
    throw "plant: want y";
}
if rd32(m, REC + 0x14) != 0x3FD80000 {
    throw "plant: want z";
}
if rd32(m, REC + 0x1C) != 0x000224CA {
    throw "plant: want link";
}
if rd32(m, REC + 0x04) != 0xFFFC0000 {
    throw "plant: want vel";
}
// Sight pack and zeroed heads on the plant.
if rd32(m, REC + 0x20) != 0x00B83E88 {
    throw "plant: want pack";
}
if rd16(m, REC + 0x26) != 0 {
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
