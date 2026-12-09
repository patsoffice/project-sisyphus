// diff_121b8.rhai - ROM-vs-C differential for the $121B8
// per-frame marble worker shell. Pokes fixtures into work
// RAM, lays a link frame with a trap return, sets pc to
// the entry, runs until the trap, then asserts registers
// and RAM. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_121b8.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// routine touches only its fixture, the stack, and live
// globals. The stack sits below $40200 where CPU pushes
// round-trip, and the trap cell holds $4AFC with run_until
// stopping before executing it. $121B8 takes the slot long
// at (SP+$20) past its seven-register movem frame, so with
// a7 at the entry SP the slot long lives at +4. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai. Sound latch
// effects stay host-tested in the C tests; these scripts
// assert registers and RAM only.
//
// NOTE (coverage): the far-primary $25BAE arm, the HUD
// award arm, and the 2/3/4 fold mapping stay host-tested:
// the setup chain, the scored-tile records, and the
// marked-mode folds have no live-RAM shortcut here. The
// $264AA walk stays shut behind the out-of-range gate in
// every vector below.
//
// Live cells the shell reads: the G684/688/68C snapshots,
// the G690/692/694 publish words, the G696/698 tile words,
// the G69A/C snapshot words, the 394/390 state words, the
// $40066A display block (support flags and heights), the
// $401C28 extent cache (supflags reads, $1CC62 ground
// words), $40097E, the $4003BC queue with its $1F0E2 ROM
// table, and the $400A9C record table the $29CCE walks.

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const BASE0 = 0x400018;
const COUNT = 0x400396;
const QUEUE = 0x4003BC;
const REC = 0x400A9C;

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

// Call the $121B8 entry with the slot long.
fn call_121b8(m, slot) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x121B8);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "121b8");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Shared zeroing: the snapshots, the publish words, the
// tile and snapshot words, the state words, the support
// block, the extent cache, the queue head, the count,
// the record head, and both slots. The scroll reference
// rides per-case (D3, D5) since the skip and destroy
// paths never reach the scroll.
fn zero_all(m) {
    poke32(m, 0x400684, 0);
    poke32(m, 0x400688, 0);
    poke32(m, 0x40068C, 0);
    poke16(m, 0x400690, 0);
    poke16(m, 0x400692, 0);
    poke16(m, 0x400694, 0);
    poke16(m, 0x400696, 0);
    poke16(m, 0x400698, 0);
    poke16(m, 0x40069A, 0);
    poke16(m, 0x40069C, 0);
    poke16(m, 0x400394, 0);
    poke16(m, 0x400390, 0);
    poke16(m, 0x40069E, 0);
    poke16(m, 0x4006A0, 0);
    poke16(m, 0x4006A2, 0);
    poke16(m, 0x4006A4, 0);
    poke16(m, 0x4006A6, 0);
    m.write_bytes(0, 0x40066A, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, 0x401C28, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.poke(0, 0x4003BC, 0xFF);
    poke16(m, 0x400396, 0);
    m.poke(0, 0x400A9C + 0x18, 0);
    m.poke(0, 0x400A9C + 0x1F, 0);
    poke16(m, 0x400A9C + 0x0C, 0);
    poke16(m, 0x400A9C + 0x10, 0);
    poke32(m, 0x400018, 0);
    poke32(m, 0x400018 + 4, 0);
    poke32(m, 0x400018 + 8, 0);
    poke32(m, 0x400018 + 0x0C, 0);
    poke32(m, 0x400018 + 0x10, 0);
    poke32(m, 0x400018 + 0x14, 0);
    poke32(m, 0x400018 + 0x2A, 0);
    m.poke(0, 0x400018 + 0x18, 0);
    m.poke(0, 0x400018 + 0x19, 0);
    m.poke(0, 0x400018 + 0x1A, 0);
    m.poke(0, 0x400018 + 0x1B, 0);
    m.poke(0, 0x400018 + 0x36, 0);
    m.poke(0, 0x400018 + 0x56, 0);
    m.poke(0, 0x400018 + 0x57, 0);
    m.poke(0, 0x400018 + 0x58, 0);
    m.poke(0, 0x400018 + 0x59, 0);
    poke32(m, 0x400800, 0);
    poke32(m, 0x400800 + 4, 0);
    poke32(m, 0x400800 + 8, 0);
    poke32(m, 0x400800 + 0x0C, 0);
    poke32(m, 0x400800 + 0x10, 0);
    poke32(m, 0x400800 + 0x14, 0);
    poke32(m, 0x400800 + 0x2A, 0);
    m.poke(0, 0x400800 + 0x18, 0);
    m.poke(0, 0x400800 + 0x19, 0);
    m.poke(0, 0x400800 + 0x1A, 0);
    m.poke(0, 0x400800 + 0x1B, 0);
    m.poke(0, 0x400800 + 0x36, 0);
    m.poke(0, 0x400800 + 0x56, 0);
    m.poke(0, 0x400800 + 0x57, 0);
    m.poke(0, 0x400800 + 0x58, 0);
    m.poke(0, 0x400800 + 0x59, 0);
    poke32(m, 0x400018 + 0x1E, 0);
    poke32(m, 0x400018 + 0x22, 0);
    poke32(m, 0x400018 + 0x26, 0);
    poke16(m, 0x400018 + 0x2E, 0);
    poke16(m, 0x400018 + 0x30, 0);
    poke32(m, 0x400800 + 0x1E, 0);
    poke32(m, 0x400800 + 0x22, 0);
    poke32(m, 0x400800 + 0x26, 0);
    poke16(m, 0x400800 + 0x2E, 0);
    poke16(m, 0x400800 + 0x30, 0);
    poke32(m, 0x400800 + 0x2A, 0);
}

// D1: near-mode skip on a stranger slot. Integrates the
// parked negative position, snapshots, clears the
// pre-poked support flags, folds the height subtract,
// and parks with the $29CCE zeroing.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 4);
poke32(m, SLOT, 0x00010000);
poke32(m, SLOT + 0x0C, 0xFFF80000);
poke32(m, SLOT + 0x10, 0xFFF80000);
poke32(m, SLOT + 0x14, 0xFFF80000);
// Pre-poke the support flags and heights: the shell must
// clear the flags and leave the $400694 subtract.
m.write_bytes(0, 0x40066A, [0xFF, 0, 0xFF, 0, 0xFF, 0, 0xFF, 0, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
call_121b8(m, SLOT);
if rd32(m, SLOT + 0x0C) != 0xFFF90000 {
    throw "D1: want +0x0C FFF90000";
}
if rd32(m, 0x400684) != 0xFFF80000 {
    throw "D1: want G684 snapshot";
}
if rd16(m, 0x40069A) != 0xFFFF {
    throw "D1: want G69A FFFF";
}
if rd16(m, 0x400698) != 0xFFFF {
    throw "D1: want G696 FFFF";
}
if m.read(0, SLOT + 0x58) != 0 || m.read(0, SLOT + 0x59) != 0 {
    throw "D1: want marks clear";
}
if m.read(0, 0x40066A) != 0 || m.read(0, 0x40066C) != 0 ||
   m.read(0, 0x40066E) != 0 || m.read(0, 0x400670) != 0 ||
   m.read(0, 0x400672) != 0 {
    throw "D1: want support flags clear";
}
if rd16(m, 0x400674) != 8 || rd16(m, 0x400682) != 8 {
    throw "D1: want height subtract";
}
print("skip ok");

// D2: far-above kill on a stranger slot. Clears +0x18
// with an immediate queue miss and no grant.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x19, 3);
poke32(m, SLOT + 0x14, 0xFFE00000);
call_121b8(m, SLOT);
if m.read(0, SLOT + 0x18) != 0 {
    throw "D2: want +0x18 clear";
}
if m.read(0, QUEUE) != 0xFF {
    throw "D2: want queue untouched";
}
print("kill ok");

// D3: primary dispatch with a $10 mark. Marks, folds
// the $43 sound arm, skips the fold, then runs the tail
// with a shut gate.
zero_all(m);
m.poke(0, BASE0 + 0x18, 1);
m.poke(0, BASE0 + 0x1A, 1);
poke32(m, BASE0 + 0x0C, 0xFFF80000);
poke32(m, BASE0 + 0x10, 0xFFF80000);
poke32(m, BASE0 + 0x14, 0);
poke32(m, BASE0, 0x00010000);
poke16(m, 0x40097E, 0x0300);
m.poke(0, REC + 0x18, 1);
m.poke(0, REC + 0x1F, 0x10);
poke16(m, REC + 0x0C, 8);
poke16(m, REC + 0x10, 8);
call_121b8(m, BASE0);
if m.read(0, BASE0 + 0x58) != 0x10 {
    throw "D3: want +0x58 10";
}
if m.read(0, BASE0 + 0x59) != 0xFF {
    throw "D3: want +0x59 FF";
}
if m.read(0, BASE0 + 0x1C) != 0 {
    throw "D3: want gate shut";
}
if rd32(m, BASE0 + 0x0C) != 0xFFF90000 {
    throw "D3: want +0x0C integrated";
}
if rd32(m, BASE0 + 0x1E) != 0x0087035C {
    throw "D3: want scroll history";
}
if rd32(m, BASE0) != 0x00010000 {
    throw "D3: want velocities kept";
}
print("mark ok");

// D4: latch into destroy on a stranger slot. The
// support and shell latches plant +0x36 with the tile
// words and the fall velocity, then the gap check kills.
// NOTE (tile mapping): the live publish overwrites the
// $400696/$400698 shell init with tile indices, while
// the host fixtures keep the split cells; the parked
// negative-high x/y keeps both at $FFFF so the latch
// words agree.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x19, 3);
m.poke(0, SLOT + 0x1A, 1);
poke32(m, SLOT + 0x0C, 0xFFF80000);
poke32(m, SLOT + 0x10, 0xFFF80000);
poke32(m, SLOT + 0x14, 0x00200000);
poke32(m, SLOT + 8, 0xFFF70000);
poke32(m, SLOT + 0x2A, 0x7FFFFFFF);
call_121b8(m, SLOT);
if m.read(0, SLOT + 0x36) != 2 {
    throw "D4: want +0x36 latched";
}
if rd32(m, SLOT + 8) != 0xFFFFA000 {
    throw "D4: want fall velocity";
}
if rd16(m, SLOT + 0x2E) != 0xFFFF {
    throw "D4: want tile words";
}
if m.read(0, SLOT + 0x18) != 0 {
    throw "D4: want +0x18 clear";
}
print("destroy ok");

// D5: latch into landing on a stranger slot. Snaps to
// the ground with the jingle pair and a shut gate; the
// zero velocities keep the fold a no-op.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 1);
poke32(m, SLOT + 8, 0xFFF70000);
poke16(m, 0x40097E, 0x0300);
call_121b8(m, SLOT);
if rd32(m, SLOT + 0x14) != 0 {
    throw "D5: want +0x14 snapped";
}
if m.read(0, SLOT + 0x36) != 0 || m.read(0, SLOT + 0x56) != 0 {
    throw "D5: want calm landing";
}
if m.read(0, SLOT + 0x1C) != 0 {
    throw "D5: want gate shut";
}
if rd32(m, SLOT) != 0 || rd32(m, SLOT + 4) != 0 {
    throw "D5: want velocities kept";
}
print("land ok");
