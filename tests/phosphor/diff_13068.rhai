// diff_13068.rhai - ROM-vs-C differential for the $13068
// publish-request driver. Pokes a scratch slot plus the
// live countdown pointer tables, lays a trap return with
// the slot argument, sets pc to the entry, and asserts
// the countdown cells, the slot words, and the request
// plants. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13068.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The
// stack sits at $401280, below $40200 where CPU pushes
// round-trip and clear of the live slots (see
// diff_17934.rhai). The trap cell holds $4AFC with
// run_until stopping before executing it. $13068 takes
// the slot long at (SP+4). A fault mid-call throws out
// of run_until, and the exceptions assert below follows
// sight_1800f.rhai. Every case re-pokes each byte the
// driver reads: the countdown bytes and pointers, the
// flag and fold cells, the request plants, the slot
// id/mode/flavor/counter bytes, the cursors, and the
// scratch scripts.
//
// All vectors avoid the live table reads: request ids
// other than 1/2 skip the plants, flavors other than 6
// and 3 skip the emitter and the award push, and the 6
// arm runs with a no-op emitter row. The emitter and
// award arms stay host-tested (see the T1a suite and
// the coverage note in the C tests).

const TRAP = 0x400160;
const STK = 0x401280;
const SLOT = 0x400800;
const CUR1 = 0x400A00;
const CUR2 = 0x400A10;
const C4A = 0x400A20;
const C46 = 0x400A24;
const L1 = 0x400A30;
const L2 = 0x400A34;
const SCR = 0x400A40;
const SCR1 = 0x400A50;
const CUR3 = 0x400A60;
const CUR4 = 0x400A70;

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

// Call the $13068 entry with the slot long.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_13068(m, slot) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401280 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x13068);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "13068");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Shared zeroing: the countdown cells, the flag and
// fold cells, the request plants, and the slot bytes
// the driver reads.
fn zero_all(m) {
    m.poke(0, 0x400456, 0);
    poke32(m, 0x40044A, 0);
    m.poke(0, 0x400458, 0);
    poke32(m, 0x40044E, 0);
    m.poke(0, 0x40045A, 0);
    poke32(m, 0x400452, 0);
    m.poke(0, 0x40075E, 0);
    poke16(m, 0x40045C, 0);
    poke32(m, 0x400970, 0);
    poke32(m, 0x400974, 0);
    poke16(m, 0x40097E, 0x40);
    m.write_bytes(0, 0x400800, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, 0x400800 + 80, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
}

// Dead record returns untouched.
zero_all(m);
poke32(m, SLOT + 0x20, 0x12345678);
call_13068(m, SLOT);
if rd32(m, SLOT + 0x20) != 0x12345678 {
    throw "dead: want slot calm";
}
print("dead ok");

// Countdown trio plus case 3 with an op-3 script.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 3);
m.poke(0, SLOT + 0x1F, 3);
m.poke(0, 0x400456, 1);
poke32(m, 0x40044A, 0x21216);
m.poke(0, 0x400458, 1);
poke32(m, 0x40044E, 0x2127A);
m.poke(0, 0x40045A, 1);
poke32(m, 0x400452, 0x212C6);
poke16(m, SCR, 3);
poke16(m, SCR + 2, 9);
poke32(m, SLOT + 0x3A, SCR);
call_13068(m, SLOT);
if m.read(0, 0x400456) != 0x11 {
    throw "trio: want c456 11";
}
if rd32(m, 0x40044A) != 0x2121E {
    throw "trio: want p44a 2121E";
}
if m.read(0, 0x400458) != 3 {
    throw "trio: want c458 3";
}
if rd32(m, 0x40044E) != 0x2126E {
    throw "trio: want p44e 2126E";
}
if m.read(0, 0x40045A) != 3 {
    throw "trio: want c45a 3";
}
if rd32(m, 0x400452) != 0x212B2 {
    throw "trio: want p452 212B2";
}
if m.read(0, SLOT + 0x1A) != 0 {
    throw "trio: want mode 0";
}
if rd16(m, SLOT + 0x1C) != 9 {
    throw "trio: want count 9";
}
if rd32(m, SLOT + 0x36) != SCR + 4 {
    throw "trio: want script advance";
}
print("trio ok");

// Case 1 with the pack and a cursor miss.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 1);
m.poke(0, SLOT + 0x1F, 0x19);
m.poke(0, SLOT + 0x21, 7);
m.poke(0, SLOT + 0x20, 6);
poke32(m, CUR1, 0x11111111);
poke32(m, CUR1 + 4, 0);
poke32(m, SLOT + 0x3E, CUR1);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x20) != 0 {
    throw "c1: want cnt20 0";
}
if rd32(m, SLOT + 0x4E) != 0x00880094 {
    throw "c1: want pack";
}
if rd32(m, SLOT + 0x42) != CUR1 {
    throw "c1: want cur plant";
}
if rd32(m, SLOT + 0x3E) != CUR1 + 4 {
    throw "c1: want cursor advance";
}
print("case1 ok");

// Req 1 plants and returns before the pack.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 1);
m.poke(0, SLOT + 0x1E, 1);
m.poke(0, SLOT + 0x1F, 0);
poke32(m, SLOT, 1);
poke32(m, SLOT + 4, 2);
poke32(m, SLOT + 0x0C, 10);
poke32(m, SLOT + 0x10, 20);
m.poke(0, SLOT + 0x21, 5);
m.poke(0, SLOT + 0x20, 4);
poke32(m, CUR2, 0x77);
poke32(m, SLOT + 0x3E, CUR2);
poke32(m, SLOT + 0x4E, 0xA5A5A5A5);
poke32(m, SLOT + 0x42, 0x5A5A5A5A);
call_13068(m, SLOT);
if rd32(m, 0x400970) != CUR2 {
    throw "req1: want req970";
}
if rd32(m, 0x400974) != SLOT {
    throw "req1: want req974";
}
if rd32(m, SLOT + 0x0C) != 11 {
    throw "req1: want accum";
}
if rd32(m, SLOT + 0x4E) != 0xA5A5A5A5 {
    throw "req1: want no pack";
}
if rd32(m, SLOT + 0x42) != 0x5A5A5A5A {
    throw "req1: want no cur";
}
if rd32(m, SLOT + 0x3E) != CUR2 + 8 {
    throw "req1: want cursor advance";
}
print("req1 ok");

// Req 2 with mode 2 falls through to the pack.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 2);
m.poke(0, SLOT + 0x1F, 0);
m.poke(0, SLOT + 0x23, 1);
m.poke(0, SLOT + 0x22, 0);
poke32(m, CUR1, 3);
poke32(m, SLOT + 0x3E, CUR1);
call_13068(m, SLOT);
if rd32(m, 0x400970) != CUR1 {
    throw "req2: want req970";
}
if rd32(m, SLOT + 0x4E) != 0x00880094 {
    throw "req2: want pack";
}
if rd32(m, SLOT + 0x42) != CUR1 {
    throw "req2: want cur plant";
}
if rd32(m, SLOT + 0x3E) != CUR1 + 8 {
    throw "req2: want cursor advance";
}
print("req2 ok");

// Case-2 $40045C fold over the pointer difference.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0x19);
m.poke(0, SLOT + 0x23, 1);
m.poke(0, SLOT + 0x22, 0);
poke32(m, L1, 0x100);
poke32(m, L2, 0xE8);
poke32(m, SLOT + 0x3E, L1);
poke32(m, SLOT + 0x46, L2);
call_13068(m, SLOT);
if rd16(m, 0x40045C) != 0xFF70 {
    throw "fold: want w45c FF70";
}
if rd32(m, SLOT + 0x42) != L1 {
    throw "fold: want cur plant";
}
if rd32(m, SLOT + 0x3E) != L1 + 4 {
    throw "fold: want cursor advance";
}
print("fold ok");

// Case-2 flag plant with a no-op emitter row; the
// emitter triplets stay host-tested.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 6);
m.poke(0, SLOT + 0x23, 1);
m.poke(0, SLOT + 0x22, 0);
m.poke(0, SLOT + 0x25, 0x1D);
poke32(m, CUR3, 5);
poke32(m, SLOT + 0x3E, CUR3);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x25) != 0x1E {
    throw "flag: want count 1E";
}
if m.read(0, 0x40075E) != 1 {
    throw "flag: want f75e 1";
}
if rd32(m, SLOT + 0x42) != CUR3 {
    throw "flag: want cur plant";
}
print("flag ok");

// Mode-0 script plants mode 1 for the re-loop.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 0);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0x19);
poke16(m, SLOT + 0x1C, 1);
poke16(m, SCR1, 1);
poke16(m, SCR1 + 2, 0);
poke32(m, SLOT + 0x36, SCR1);
poke32(m, C4A, 5);
poke32(m, SLOT + 0x4A, C4A);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x1A) != 1 {
    throw "reloop: want mode 1";
}
if rd32(m, SLOT + 0x3E) != C4A + 4 {
    throw "reloop: want cursor";
}
if rd32(m, SLOT + 0x42) != C4A + 4 {
    throw "reloop: want cur";
}
if rd32(m, SLOT + 0x36) != SCR1 + 6 {
    throw "reloop: want script advance";
}
if m.read(0, SLOT + 0x20) != 0 {
    throw "reloop: want cnt20 0";
}
if rd16(m, SLOT + 0x1C) != 0 {
    throw "reloop: want cnt1c 0";
}
print("reloop ok");

// Case 4 with the tail request.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 4);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0x19);
poke16(m, SLOT + 0x0C, 0x30);
poke16(m, SLOT + 0x10, 0x40);
poke16(m, SLOT + 0x14, 0x50);
call_13068(m, SLOT);
if rd32(m, SLOT + 0x3E) != 0x20C14 {
    throw "c4: want cursor plant";
}
if rd32(m, SLOT + 0x42) != 0x20C14 {
    throw "c4: want cur plant";
}
if rd32(m, SLOT + 0x4E) != 0x009800AC {
    throw "c4: want pack";
}
print("case4 ok");

print("13068 ok: dead, trio, case1, req1, req2, fold, flag, reloop, case4");
