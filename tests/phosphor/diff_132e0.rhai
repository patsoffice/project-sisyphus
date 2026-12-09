// diff_132e0.rhai - ROM-vs-C differential for the $132E0
// request cursor leaf. Pokes a scratch slot, lays a trap
// return plus the slot argument, sets pc to the entry,
// and asserts the cursor, the count word, and the D0
// return. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_132e0.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted. The stack sits at $401280, below
// $40200 where CPU pushes round-trip and clear of the
// live slots: the nested $1CABA register save in the
// $13068 suite reaches about $80 below the call SP (see
// diff_17934.rhai), and both scripts keep the high
// stack. The trap cell holds $4AFC with run_until
// stopping before executing it. $132E0 takes the slot
// long at (SP+4) and returns 0 or 1 in D0. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai. The leaf reads
// only the slot, so every case re-pokes the cursor, the
// flag, mode, and count cells.

const TRAP = 0x400160;
const STK = 0x401280;
const SLOT = 0x400800;
const CUR = 0x400A00;
const C46 = 0x400A10;
const C4A = 0x400A20;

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

// Call the $132E0 entry with the slot long, returning
// D0. Literals repeat the top consts: fn bodies cannot
// see script-level consts.
fn call_132e0(m, slot) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401280 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x132E0);
    m.run_until(0, 0x400160, 5);
    check_clean(m, "132e0");
    m.regs(0)["D0"]
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

fn zero_all(m) {
    m.write_bytes(0, 0x400800, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, 0x400800 + 64, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
}

// Plain advance, no -1: mirrors the C E1 vector.
zero_all(m);
poke32(m, CUR, 5);
poke32(m, SLOT + 0x3E, CUR);
if call_132e0(m, SLOT) != 0 {
    throw "E1: want D0 0";
}
if rd32(m, SLOT + 0x3E) != CUR + 4 {
    throw "E1: want cursor advance";
}
print("advance ok");

// -1 with a nonzero count that stays nonzero: mirrors E2.
zero_all(m);
poke32(m, CUR, 0x11);
poke32(m, CUR + 4, 0xFFFFFFFF);
poke32(m, SLOT + 0x3E, CUR);
poke32(m, C4A, 0x77);
poke32(m, SLOT + 0x4A, C4A);
m.poke(0, SLOT + 0x1A, 1);
poke16(m, SLOT + 0x1C, 2);
if call_132e0(m, SLOT) != 0 {
    throw "E2: want D0 0";
}
if rd32(m, SLOT + 0x3E) != C4A {
    throw "E2: want reload";
}
if rd16(m, SLOT + 0x1C) != 1 {
    throw "E2: want count 1";
}
print("count ok");

// -1 with mode 2 reload and count to zero: mirrors E3.
zero_all(m);
poke32(m, CUR, 0x12);
poke32(m, CUR + 4, 0xFFFFFFFF);
poke32(m, SLOT + 0x3E, CUR);
poke32(m, C46, 0x78);
poke32(m, SLOT + 0x46, C46);
m.poke(0, SLOT + 0x1A, 2);
poke16(m, SLOT + 0x1C, 1);
if call_132e0(m, SLOT) != 1 {
    throw "E3: want D0 1";
}
if rd32(m, SLOT + 0x3E) != C46 {
    throw "E3: want reload";
}
if rd16(m, SLOT + 0x1C) != 0 {
    throw "E3: want count 0";
}
print("mode2 ok");

// -1 with mode 1 reload and count to zero: mirrors E4.
zero_all(m);
poke32(m, CUR, 0x13);
poke32(m, CUR + 4, 0xFFFFFFFF);
poke32(m, SLOT + 0x3E, CUR);
poke32(m, C4A, 0x79);
poke32(m, SLOT + 0x4A, C4A);
m.poke(0, SLOT + 0x1A, 1);
poke16(m, SLOT + 0x1C, 1);
if call_132e0(m, SLOT) != 1 {
    throw "E4: want D0 1";
}
if rd32(m, SLOT + 0x3E) != C4A {
    throw "E4: want reload";
}
if rd16(m, SLOT + 0x1C) != 0 {
    throw "E4: want count 0";
}
print("mode1 ok");

// Flag word doubles the advance: mirrors E5.
zero_all(m);
poke32(m, CUR, 7);
poke32(m, CUR + 4, 8);
poke32(m, SLOT + 0x3E, CUR);
m.poke(0, SLOT + 0x1E, 1);
if call_132e0(m, SLOT) != 0 {
    throw "E5: want D0 0";
}
if rd32(m, SLOT + 0x3E) != CUR + 8 {
    throw "E5: want double advance";
}
print("flag ok");

print("132e0 ok: advance, count, mode2, mode1, flag");
