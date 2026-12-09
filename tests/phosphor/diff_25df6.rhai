// diff_25df6.rhai - ROM-vs-C differential for the $25DF6
// slope push. Pokes fixtures into work RAM, lays a trap
// return with the slot argument, sets pc to the entry,
// runs until the trap, then asserts the pushed slot
// velocities and the folded cells. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_25df6.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// case re-pokes every cell the leaf reads, including
// cells that are zero in a fresh boot. The stack sits
// below $40200 where CPU pushes round-trip; the trap
// cell holds $4AFC and run_until stops before executing
// it. $25DF6 takes the slot long at (SP+4); the entry
// push shifts it to (SP+8), which the harness lays.
// A fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai.
//
// NOTE (coverage): the non-4 level subtracts the
// unshifted words, level 4 adds the quadrupled words,
// 11 is the shift boundary that stays put, and a
// shifted negative word subtracts back up. The C suite
// pins the same vectors in host tests; this script pins
// them against the ROM.

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const GA4 = 0x4006A4;
const GA6 = 0x4006A6;
const CNT = 0x400394;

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

// Call the $25DF6 entry with the slot long.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_25df6(m, slot) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x25DF6);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "25df6");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Non-4 level subtracts the unshifted words.
poke16(m, CNT, 0);
poke16(m, GA4, 3);
poke16(m, GA6, 0xFFFB);
poke32(m, SLOT, 0x00010000);
poke32(m, SLOT + 4, 0x00020000);
call_25df6(m, SLOT);
if rd32(m, SLOT) != 0x0000E800 {
    throw "j0: want +0 E800";
}
if rd32(m, SLOT + 4) != 0x00022800 {
    throw "j0: want +4 22800";
}
if rd16(m, GA4) != 3 {
    throw "j0: want ga4 3";
}
if rd16(m, GA6) != 0xFFFB {
    throw "j0: want ga6 FFFB";
}
print("j0 ok");

// Level 4 adds the quadrupled words.
poke16(m, CNT, 4);
poke16(m, GA4, 12);
poke16(m, GA6, 0xFFF3);
poke32(m, SLOT, 0);
poke32(m, SLOT + 4, 0);
call_25df6(m, SLOT);
if rd32(m, SLOT) != 0x00018000 {
    throw "j1: want +0 18000";
}
if rd32(m, SLOT + 4) != 0xFFFE6000 {
    throw "j1: want +4 FFFE6000";
}
if rd16(m, GA4) != 0x0030 {
    throw "j1: want ga4 30";
}
if rd16(m, GA6) != 0xFFCC {
    throw "j1: want ga6 FFCC";
}
print("j1 ok");

// 11 is the shift boundary, level 4 adds.
poke16(m, CNT, 4);
poke16(m, GA4, 11);
poke16(m, GA6, 0xFFF5);
poke32(m, SLOT, 0x00010000);
poke32(m, SLOT + 4, 0x00010000);
call_25df6(m, SLOT);
if rd32(m, SLOT) != 0x00015800 {
    throw "j2: want +0 15800";
}
if rd32(m, SLOT + 4) != 0x0000A800 {
    throw "j2: want +4 A800";
}
if rd16(m, GA4) != 11 {
    throw "j2: want ga4 B";
}
if rd16(m, GA6) != 0xFFF5 {
    throw "j2: want ga6 FFF5";
}
print("j2 ok");

// A shifted negative word subtracts back up.
poke16(m, CNT, 0);
poke16(m, GA4, 0xFFF4);
poke16(m, GA6, 5);
poke32(m, SLOT, 0);
poke32(m, SLOT + 4, 0);
call_25df6(m, SLOT);
if rd32(m, SLOT) != 0x00018000 {
    throw "j3: want +0 18000";
}
if rd32(m, SLOT + 4) != 0xFFFFD800 {
    throw "j3: want +4 FFFFD800";
}
if rd16(m, GA4) != 0xFFD0 {
    throw "j3: want ga4 FFD0";
}
if rd16(m, GA6) != 5 {
    throw "j3: want ga6 5";
}
print("j3 ok");
