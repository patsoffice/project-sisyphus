// diff_1bb08.rhai - ROM-vs-C differential for the $1BB08
// X/Y publish leaf. Pokes a scratch slot, lays a trap
// return plus the slot argument, sets pc to the entry,
// and asserts the shared words plus the quantize cells.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1bb08.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted. The stack sits below $40200 where CPU
// pushes round-trip, and the trap cell holds $4AFC with
// run_until stopping before executing it. $1BB08 takes
// the slot long at (SP+4) past its one-register movea
// frame, so with a7 at the entry SP the slot long lives
// at +4. A fault mid-call throws out of run_until, and
// the exceptions assert below follows sight_1800f.rhai.
// The leaf reads only the slot X/Y words; the quantize
// cells are asserted because the call always rewrites
// them.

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

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Call the $1BB08 entry with the slot long.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_1bb08(m, slot) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x1BB08);
    m.run_until(0, 0x400160, 5);
    check_clean(m, "1bb08");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Mixed signs, slope set: mirrors the C B1 vector.
poke16(m, SLOT + 0x0C, 0x1234);
poke16(m, SLOT + 0x10, 0xFFEC);
call_1bb08(m, SLOT);
if rd16(m, 0x400690) != 0x1234 {
    throw "B1: want G690 1234";
}
if rd16(m, 0x400692) != 0xFFEC {
    throw "B1: want G692 FFEC";
}
if rd16(m, 0x40069E) != 0x0004 {
    throw "B1: want fx 4";
}
if rd16(m, 0x4006A0) != 0x0004 {
    throw "B1: want fy 4";
}
if rd16(m, 0x400696) != 0x0246 {
    throw "B1: want tx 246";
}
if rd16(m, 0x400698) != 0xFFFD {
    throw "B1: want ty FFFD";
}
if rd16(m, 0x4006A2) != 0x0001 {
    throw "B1: want slope 1";
}
print("B1 ok");

// Negative x, slope clear: mirrors the C B2 vector.
poke16(m, SLOT + 0x0C, 0xFFF7);
poke16(m, SLOT + 0x10, 0x0008);
call_1bb08(m, SLOT);
if rd16(m, 0x40069E) != 0x0007 {
    throw "B2: want fx 7";
}
if rd16(m, 0x4006A0) != 0x0000 {
    throw "B2: want fy 0";
}
if rd16(m, 0x400696) != 0xFFFE {
    throw "B2: want tx FFFE";
}
if rd16(m, 0x400698) != 0x0001 {
    throw "B2: want ty 1";
}
if rd16(m, 0x4006A2) != 0x0000 {
    throw "B2: want slope 0";
}
print("B2 ok");

// Small tie, slope set: mirrors the C B3 vector.
poke16(m, SLOT + 0x0C, 0x0007);
poke16(m, SLOT + 0x10, 0x0007);
call_1bb08(m, SLOT);
if rd16(m, 0x4006A2) != 0x0001 {
    throw "B3: want slope 1";
}
if rd16(m, 0x400696) != 0x0000 {
    throw "B3: want tx 0";
}
if rd16(m, 0x400698) != 0x0000 {
    throw "B3: want ty 0";
}
print("B3 ok");

print("1bb08 ok: B1, B2, B3");
