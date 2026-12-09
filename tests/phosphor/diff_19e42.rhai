// diff_19e42.rhai - ROM-vs-C differential for the $19E42
// row rebuild gate plus kind-3 walk. Pokes a scratch
// slot and a work-RAM row table, lays a trap return plus
// the slot argument, sets pc to the entry, and asserts
// the pack word and the display triplets. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_19e42.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The
// stack sits at $401280, below $40200 where CPU pushes
// round-trip and clear of the live slots: the nested
// $1CABA register save in the $13068 suite reaches about
// $80 below the call SP (see diff_17934.rhai), and both
// scripts keep the high stack. The trap cell holds $4AFC
// with run_until stopping before executing it. $19E42
// takes the slot long at (SP+4). A fault mid-call throws
// out of run_until, and the exceptions assert below
// follows sight_1800f.rhai. The walk reads the fixed ROM
// tables and the live level binding, so the script
// redirects the binding at $400474 to a scratch row
// table and points that table at a scratch bit record:
// every case re-pokes each byte the routine reads.
//
// Regime: the fresh machine leaves the level binding at
// 0, so the script points it at the scratch table; the
// zeroed tile RAM keeps the heights at 0 and the walk
// takes the next path on all three rows, leaving the
// zero fill. Expected plants come from the /tmp
// fresh-machine harness running the C port over the
// staged ROM bytes, which the live ROM run here
// confirms. The host suite pins the same decisions on
// synthetic fixtures.

const TRAP = 0x400160;
const STK = 0x401280;
const SLOT = 0x400F00;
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

// Call the $19E42 entry with the slot long.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_19e42(m, slot) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401280 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x19E42);
    m.run_until(0, 0x400160, 50);
    check_clean(m, "19e42");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Scratch row table: bound plus bit-record pointers.
fn poke_walk(m) {
    poke16(m, 0x40097E, 0x100);
    poke32(m, 0x400474, 0x400500);
    poke32(m, 0x40045C, 0);
    poke16(m, 0x400500 + 6, 0x1000);
    let i = 0;
    while i < 64 {
        poke32(m, 0x400500 + 0x2A + i * 4, 0x400600);
        i += 1;
    }
    m.poke(0, 0x400600, 0x01);
    m.poke(0, 0x400600 + 1, 0x02);
    m.poke(0, 0x400600 + 2, 0x04);
}

// Class gate passes, kind-3 walk over the scratch
// tables: mirrors the C Q2 vector on live ROM tables.
poke_walk(m);
poke32(m, SLOT + 0x0C, 0x01C80000);
poke32(m, SLOT + 0x10, 0x01A00000);
poke32(m, SLOT + 0x14, 0x00500000);
call_19e42(m, SLOT);
if rd32(m, SLOT + 0x20) != 0x0060FFF0 {
    throw "Q2: want pack 0060FFF0";
}
let t = 0;
while t < 6 {
    if rd16(m, SLOT + 0x26 + t * 6) != 0 {
        throw "Q2: want triplet zero";
    }
    if rd16(m, SLOT + 0x26 + t * 6 + 2) != 0 {
        throw "Q2: want triplet zero";
    }
    if rd16(m, SLOT + 0x26 + t * 6 + 4) != 0 {
        throw "Q2: want triplet zero";
    }
    t += 1;
}
print("walk ok");

// Class gate fails: triplet heads zeroed, tails kept.
poke_walk(m);
poke32(m, SLOT + 0x0C, 0x00800000);
poke32(m, SLOT + 0x10, 0x00800000);
poke32(m, SLOT + 0x14, 0x00400000);
poke16(m, SLOT + 0x26, 0xBEEF);
poke16(m, SLOT + 0x28, 0xBEEF);
poke16(m, SLOT + 0x2A, 0xBEEF);
poke16(m, SLOT + 0x2C, 0xBEEF);
poke16(m, SLOT + 0x32, 0xBEEF);
call_19e42(m, SLOT);
if rd32(m, SLOT + 0x20) != 0x00880114 {
    throw "Q1: want pack 00880114";
}
if rd16(m, SLOT + 0x26) != 0 {
    throw "Q1: want z0";
}
if rd16(m, SLOT + 0x28) != 0xBEEF {
    throw "Q1: want keep1";
}
if rd16(m, SLOT + 0x2A) != 0xBEEF {
    throw "Q1: want keep2";
}
if rd16(m, SLOT + 0x2C) != 0 {
    throw "Q1: want z1";
}
if rd16(m, SLOT + 0x32) != 0 {
    throw "Q1: want z2";
}
print("gate ok");

print("19e42 ok: walk, gate");
