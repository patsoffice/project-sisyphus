// diff_175c8.rhai - ROM-vs-C differential for the $175C8
// ghost-home leaf. Pokes fixtures into work RAM, lays a
// link frame with a trap return, sets pc to the entry,
// runs until the trap, then asserts registers and
// memory. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_175c8.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// routine touches only its fixture, the stack, and live
// globals. The stack sits below $40200 where CPU pushes
// round-trip; the trap cell holds $4AFC and run_until
// stops before executing it. $175C8 takes the slot long
// at (A6+8). A fault mid-call throws out of run_until,
// and the exceptions assert below follows
// sight_1800f.rhai. Sound latch effects stay host-tested
// in the C suite; these scripts assert the return and
// RAM writes only, except the planted bytes the leaf
// itself owns.
//
// NOTE (coverage): the level gate, the all-dead walk,
// the -1 record hit with its sub-9 plant, and the live
// miss. The last two also preset D2 to a marker to pin
// the no-hit return register: the disassembly falls out
// with the D2 scratch byte still set, so a nonzero D0
// there would show the hardware leaking scratch.

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const REC = 0x401482;
const AP = 0x400A30;

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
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

// Call the $175C8 entry with the slot long.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_175c8(m, slot) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x175C8);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "175c8");
    m.regs(0)["D0"]
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Shared zeroing: the leaf reads the level word, the
// marble publish words, and the slot bytes.
fn zero_all(m) {
    poke16(m, 0x400394, 0);
    poke16(m, 0x400690, 0);
    poke16(m, 0x400692, 0);
    poke32(m, 0x400800, 0);
    poke32(m, 0x400800 + 4, 0);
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

// All-dead walk with a D2 marker: no record is live,
// so the fall-through returns the entry scratch low
// byte, 0x78 here.
zero_all(m);
poke16(m, 0x400394, 2);
m.set_reg(0, "D2", 0x12345678);
if call_175c8(m, SLOT) != 0x78 {
    throw "dead: want D0 78";
}
print("dead leak ok");

// -1 record hit: the window overlaps, the sub-9 plants,
// the record stamps 0x1C, and D0 is 1.
zero_all(m);
poke16(m, 0x400394, 2);
m.poke(0, 0x401482 + 0x18, 1);
poke32(m, 0x401482 + 0x3A, 0x400A30);
poke32(m, 0x400A30, 0xFFFFFFFF);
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
poke16(m, 0x400394, 2);
m.set_reg(0, "D2", 0);
m.poke(0, 0x401482 + 0x18, 1);
poke32(m, 0x401482 + 0x3A, 0x400A30);
poke32(m, 0x400A30, 0xFFFFFFFF);
poke16(m, 0x401482 + 0x0C, 100);
if call_175c8(m, SLOT) != 0x6E {
    throw "miss: want D0 6E";
}
print("miss ok");

// Live miss with a D2 marker: the live record stamps
// its window low byte over the scratch, so the
// fall-through returns 0x6E.
zero_all(m);
poke16(m, 0x400394, 2);
m.set_reg(0, "D2", 0x12345678);
m.poke(0, 0x401482 + 0x18, 1);
poke32(m, 0x401482 + 0x3A, 0x400A30);
poke32(m, 0x400A30, 0xFFFFFFFF);
poke16(m, 0x401482 + 0x0C, 100);
m.poke(0, 0x401482 + 0x19, 7);
if call_175c8(m, SLOT) != 0x6E {
    throw "missmark: want D0 6E";
}
print("miss leak ok");
