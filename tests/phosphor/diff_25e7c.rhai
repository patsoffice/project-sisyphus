// diff_25e7c.rhai - ROM-vs-C differential for the $25E7C
// velocity fold. Pokes fixtures into work RAM, lays a
// trap return with the slot and mode arguments, sets pc
// to the entry, runs until the trap, then asserts the
// folded slot velocities. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_25e7c.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and the
// leaf touches only its fixture, the stack, and the
// ROM-resident $1EEF8 curve table. The stack sits below
// $40200 where CPU pushes round-trip; the trap cell
// holds $4AFC and run_until stops before executing it.
// $25E7C takes the slot long at (SP+4) and the mode low
// byte at (SP+11) once the entry movem has shifted SP;
// the harness lays trap/slot/mode longs so both land.
// A fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai.
//
// NOTE (coverage): mode 0 folds the pair through the
// curve, mode 2 blends the quadrupled curve value, mode
// 4 adds the quarter curve, and the large-velocity case
// overflows the divu quotient, which the 68010 leaves in
// the destination: the low word of the dividend. The
// script first pins the live $1EEF8 words against the
// table the C suite pokes; the expectations below only
// hold for that table. Word 17 is a live 1 (never read:
// u1 tops out at 15), and the fixtures carry it too.

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;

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

// Call the $25E7C entry with the slot long and mode.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_25e7c(m, slot, mode) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    poke32(m, 0x400190 + 8, mode);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x25E7C);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "25e7c");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Pin the live $1EEF8 curve words first.
let want = [512, 1024, 1792, 3072, 4096, 8192, 12288, 16384, 20480, 20480, 20480, 20480, 20480, 20480, 20480, 20480, 20480, 1];
for i in 0..18 {
    if rd16(m, 0x1EEF8 + i * 2) != want[i] {
        throw "eef8: word " + i + " mismatch";
    }
}
print("eef8 ok");

// Mode 0 folds the pair through the curve.
poke32(m, SLOT, 0x00010000);
poke32(m, SLOT + 4, 0x00004000);
call_25e7c(m, SLOT, 0);
if rd32(m, SLOT) != 0x0000F904 {
    throw "g0: want +0 F904";
}
if rd32(m, SLOT + 4) != 0x00003E41 {
    throw "g0: want +4 3E41";
}
print("g0 ok");

// Mode 2 with a small curve value.
poke32(m, SLOT, 0x00010000);
poke32(m, SLOT + 4, 0);
call_25e7c(m, SLOT, 2);
if rd32(m, SLOT) != 0x0000E400 {
    throw "g1: want +0 E400";
}
if rd32(m, SLOT + 4) != 0 {
    throw "g1: want +4 0";
}
print("g1 ok");

// Mode 4 adds the quarter curve.
poke32(m, SLOT, 0x00000100);
poke32(m, SLOT + 4, 0x00000100);
call_25e7c(m, SLOT, 4);
if rd32(m, SLOT) != 0x000001E0 {
    throw "g2: want +0 1E0";
}
if rd32(m, SLOT + 4) != 0x000001E0 {
    throw "g2: want +4 1E0";
}
print("g2 ok");

// Large velocity overflows the quotient: the hardware
// keeps the dividend low word, folding back to the
// entry value here.
poke32(m, SLOT, 0x01010000);
poke32(m, SLOT + 4, 0);
call_25e7c(m, SLOT, 0);
if rd32(m, SLOT) != 0x00010000 {
    throw "g3: want +0 10000";
}
if rd32(m, SLOT + 4) != 0 {
    throw "g3: want +4 0";
}
print("g3 ok");
