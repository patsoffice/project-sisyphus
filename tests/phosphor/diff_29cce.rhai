// diff_29cce.rhai - ROM-vs-C differential for the $29CCE
// dispatcher entry. Pokes fixtures into work RAM, lays a
// link frame with a trap return, sets pc to the entry,
// runs until the trap, then asserts registers and
// memory. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_29cce.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// routine touches only its fixture, the stack, and live
// globals. The stack sits below $40200 where CPU pushes
// round-trip; the trap cell holds $4AFC and run_until
// stops before executing it. $29CCE takes the slot long
// at (A6+8). A fault mid-call throws out of run_until,
// and the exceptions assert below follows
// sight_1800f.rhai. Sound latch effects stay host-tested
// in the C tests; these scripts assert registers and RAM
// only, except the flag cells the dispatcher itself owns.
//
// NOTE (coverage): the 0x10 mark, the 0x17/0x18 marks,
// the 0x05 flag pair, the 0x0B/0x0D steering folds (exact
// divs.w quotients), the 0x0C negated projection with its
// $20FAA plant, the 0x12 player arm, the 0x00 continue
// proof, and the break-to-epilogue fold. The $12896,
// $25BAE, and gated $1CD00 arms stay host-tested: the
// script pointer, the setup chain, and the entry-table
// walk have no live-RAM shortcut here.

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const REC = 0x400A9C;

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

// Call the $29CCE entry with the slot long.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_29cce(m, slot) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x29CCE);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "29cce");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Shared zeroing: the dispatcher reads the G69x
// snapshots, the G684/688 publish longs, the flag
// cells, and the slot words on every record.
fn zero_all(m) {
    poke16(m, 0x400690, 0);
    poke16(m, 0x400692, 0);
    poke16(m, 0x400694, 0);
    poke16(m, 0x400696, 0);
    poke16(m, 0x400698, 0);
    poke32(m, 0x400684, 0);
    poke32(m, 0x400688, 0);
    poke32(m, 0x40068C, 0);
    m.poke(0, 0x400666, 0);
    m.poke(0, 0x400668, 0);
    poke32(m, 0x400800, 0);
    poke32(m, 0x400800 + 4, 0);
    poke32(m, 0x400800 + 8, 0);
    poke32(m, 0x400800 + 0x0C, 0);
    poke32(m, 0x400800 + 0x10, 0);
    poke32(m, 0x400800 + 0x14, 0);
    m.poke(0, 0x400800 + 0x1A, 0);
    m.poke(0, 0x400800 + 0x36, 0);
    m.poke(0, 0x400800 + 0x56, 0);
    m.poke(0, 0x400800 + 0x57, 0);
    m.poke(0, 0x400800 + 0x58, 0);
    m.poke(0, 0x400800 + 0x59, 0);
    poke32(m, 0x400800 + 0x5A, 0);
    m.poke(0, 0x400800 + 0x60, 0);
    m.poke(0, 0x400800 + 0x19, 0);
    m.poke(0, 0x400A9C + 0x56 + 0x18, 0);
}

// Record 0 writer: the type, live, mode, position
// words, table long, and id byte the arms read.
fn poke_rec0(m, ty, live, mode, rc, r10, tab, id) {
    m.poke(0, 0x400A9C + 0x18, live);
    m.poke(0, 0x400A9C + 0x1F, ty);
    m.poke(0, 0x400A9C + 0x1A, mode);
    poke16(m, 0x400A9C + 0x0C, rc);
    poke16(m, 0x400A9C + 0x10, r10);
    poke32(m, 0x400A9C + 0x46, tab);
    m.poke(0, 0x400A9C + 0x19, id);
}

// 0x1A miss then 0x10 mark: the miss leaves +0x58 at 0,
// and 0 in the continue set lets record 1 run. If 0
// broke the loop, record 1 would never mark.
zero_all(m);
poke_rec0(m, 0x1A, 1, 0, 0, 0, 0, 0);
m.poke(0, 0x400A9C + 0x56 + 0x18, 1);
m.poke(0, 0x400A9C + 0x56 + 0x1F, 0x10);
poke16(m, 0x400A9C + 0x56 + 0x0C, 8);
poke16(m, 0x400A9C + 0x56 + 0x10, 8);
call_29cce(m, SLOT);
if m.read(0, SLOT + 0x58) != 0x10 {
    throw "10: want +0x58 10";
}
if m.read(0, SLOT + 0x59) != 0xFF {
    throw "10: want +0x59 FF";
}
print("mark ok");

// 0x17 mark on an exact tile column.
zero_all(m);
poke_rec0(m, 0x17, 1, 0, 0, 0, 0, 0);
call_29cce(m, SLOT);
if m.read(0, SLOT + 0x58) != 0x17 {
    throw "17: want +0x58 17";
}
if m.read(0, SLOT + 0x59) != 0xFF {
    throw "17: want +0x59 FF";
}
print("mark17 ok");

// 0x18 mark on an exact tile row.
zero_all(m);
poke_rec0(m, 0x18, 1, 0, 0, 0, 0, 0);
call_29cce(m, SLOT);
if m.read(0, SLOT + 0x58) != 0x18 {
    throw "18: want +0x58 18";
}
if m.read(0, SLOT + 0x59) != 0xFF {
    throw "18: want +0x59 FF";
}
print("mark18 ok");

// 0x05 metric hit sets both flag cells.
zero_all(m);
poke_rec0(m, 5, 1, 0, 0, 0, 0, 0);
call_29cce(m, SLOT);
if m.read(0, 0x400666) != 1 {
    throw "05: want f666 1";
}
if m.read(0, 0x400668) != 1 {
    throw "05: want f668 1";
}
print("metric ok");

// 0x0B steering: d6 = 20, a0y = -12 is far-clear and
// mid-ring, so the fold adds 4096 * 4 to +0.
zero_all(m);
poke_rec0(m, 0x0B, 1, 1, 20, 0xFFF4, 0x22016, 0);
call_29cce(m, SLOT);
if rd32(m, SLOT) != 0x4000 {
    throw "0B: want +0 4000";
}
if rd32(m, SLOT + 4) != 0 {
    throw "0B: want +4 0";
}
if m.read(0, SLOT + 0x58) != 0 {
    throw "0B: want +0x58 0";
}
print("steer0B ok");

// 0x0D steering: d6 = -12, a0y = 20 folds the same
// quotient into +4.
zero_all(m);
poke_rec0(m, 0x0D, 1, 1, 0xFFF4, 20, 0x220A6, 0);
call_29cce(m, SLOT);
if rd32(m, SLOT) != 0 {
    throw "0D: want +0 0";
}
if rd32(m, SLOT + 4) != 0x4000 {
    throw "0D: want +4 4000";
}
print("steer0D ok");

// 0x0C projection: the window table gives s6 = s18 = 0
// and s16 = s17 = 3, the (1, 1) words pass both
// windows, and the negated fold plants the $20FAA
// script long.
zero_all(m);
m.poke(0, SLOT + 0x1A, 0);
poke_rec0(m, 0x0C, 1, 2, 1, 1, 0, 0);
poke32(m, 0x400A9C + 0x3E, 0x400A20);
poke32(m, 0x400A20, 0x400A30);
m.poke(0, 0x400A30 + 4, 0);
m.poke(0, 0x400A30 + 5, 0);
m.poke(0, 0x400A30 + 6, 0xFD);
m.poke(0, 0x400A30 + 7, 0xFD);
call_29cce(m, SLOT);
if rd32(m, SLOT) != 0xFFFD1780 {
    throw "0C: want +0 FFFD1780";
}
if rd32(m, SLOT + 4) != 0xFFFD1780 {
    throw "0C: want +4 FFFD1780";
}
if rd32(m, SLOT + 0x5A) != 0x20FAA {
    throw "0C: want +0x5A 20FAA";
}
print("project ok");

// 0x12 player arm on the live player-0 record. The
// $3F50 snapshot skips the $1CD00 gate, the zeroed
// tables miss the proximity scan, and the ground fold
// reads zeroed extent cells.
zero_all(m);
poke16(m, 0x400690, 0);
poke16(m, 0x400692, 0);
poke16(m, 0x400694, 0x3F50);
m.poke(0, 0x400A9C + 0x18, 1);
m.poke(0, 0x400A9C + 0x1F, 0x12);
m.poke(0, 0x400A9C + 0x1A, 0);
poke16(m, 0x400A9C + 0x0C, 0);
poke16(m, 0x400A9C + 0x10, 0);
poke32(m, 0x400018, 0);
poke32(m, 0x400018 + 4, 0);
poke32(m, 0x400018 + 8, 0);
poke32(m, 0x400018 + 0x0C, 0);
poke32(m, 0x400018 + 0x10, 0);
poke32(m, 0x400018 + 0x14, 0);
m.poke(0, 0x400018 + 0x1A, 0);
m.poke(0, 0x400018 + 0x36, 0);
m.poke(0, 0x400018 + 0x56, 0);
m.poke(0, 0x400018 + 0x57, 0);
m.poke(0, 0x400018 + 0x58, 0);
m.poke(0, 0x400018 + 0x59, 0);
call_29cce(m, 0x400018);
if rd32(m, 0x400018 + 0x0C) != 0x20C0000 {
    throw "12: want +0x0C 20C0000";
}
if rd32(m, 0x400018 + 0x10) != 0x2640000 {
    throw "12: want +0x10 2640000";
}
if rd32(m, 0x400018 + 0x14) != 0 {
    throw "12: want +0x14 0";
}
if rd32(m, 0x400018) != 0x40000 {
    throw "12: want +0 40000";
}
if rd32(m, 0x400018 + 4) != 0 {
    throw "12: want +4 0";
}
if m.read(0, 0x400018 + 0x1A) != 3 {
    throw "12: want +0x1A 3";
}
if m.read(0, 0x400018 + 0x36) != 0 {
    throw "12: want +0x36 0";
}
print("player ok");

// Break and epilogue fold: the 0x0D center plants id 5,
// which is outside the continue set, so record 1 never
// runs; the set flag folds the publish long into +0x0C
// and negates +0.
zero_all(m);
m.poke(0, SLOT + 0x58, 0x10);
m.poke(0, 0x400666, 1);
poke32(m, 0x400684, 0x11111111);
poke32(m, SLOT, 5);
poke32(m, SLOT + 4, 6);
poke32(m, SLOT + 0x10, 0x22222222);
poke_rec0(m, 0x0D, 1, 1, 0xFFF4, 5, 0x220A6, 0x05);
m.poke(0, 0x400A9C + 0x56 + 0x18, 1);
m.poke(0, 0x400A9C + 0x56 + 0x1F, 0x10);
poke16(m, 0x400A9C + 0x56 + 0x0C, 8);
poke16(m, 0x400A9C + 0x56 + 0x10, 8);
call_29cce(m, SLOT);
if m.read(0, SLOT + 0x58) != 0x05 {
    throw "brk: want +0x58 05";
}
if m.read(0, SLOT + 0x1A) != 10 {
    throw "brk: want +0x1A 10";
}
if m.read(0, SLOT + 0x57) != 0x20 {
    throw "brk: want +0x57 20";
}
if rd32(m, SLOT + 0x0C) != 0x11111111 {
    throw "brk: want +0x0C 11111111";
}
if rd32(m, SLOT) != 0xFFFFFFFB {
    throw "brk: want +0 FFFFFFFB";
}
if rd32(m, SLOT + 0x10) != 0x22222222 {
    throw "brk: want +0x10 kept";
}
if rd32(m, SLOT + 4) != 6 {
    throw "brk: want +4 kept";
}
print("break ok");
