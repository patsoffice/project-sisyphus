// diff_prox.rhai - ROM-vs-C differential for the $17CB8
// proximity scan. Calls the ROM routine directly: poke a
// fixture into work RAM, lay a stack frame plus a trap
// return, set pc to the entry, run_until the trap, then
// assert D0 and the $40046A plant. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_prox.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and the
// routine touches only its tables, the stack, and $40046A.
// Scratch lives in work RAM at six digit $400xxx addresses:
// five digit $040xxx is program ROM, which the debugger
// patches silently while the CPU drops writes to it, so the
// stack and trap must sit where pushes and pops round-trip.
// Calling convention from the disassembly (stack longs:
// slot.l, x.l, y.l, radius.l; low words used): the trap
// cell holds $4AFC and run_until stops before executing
// it. A fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai.

const ENTRY = 0x17CB8;
const T1 = 0x400018;
const CNT = 0x400396;
const T2 = 0x4009A4;
const T3 = 0x401302;
const IDX = 0x40046A;
const TRAP = 0x400160;
const STK = 0x400190;
const SENT = 0xFFFFFFFF;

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

fn check_clean(m) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw "exceptions taken during proximity call";
    }
}

// One live record: mark live and plant the point.
fn live_rec(m, base, x, y) {
    m.poke(0, base + 0x18, 1);
    poke16(m, base + 0x0C, x);
    poke16(m, base + 0x10, y);
}

// Call the ROM entry with (slot, x, y, radius); return D0.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts, so STK/TRAP/ENTRY/IDX are inlined.
fn call_prox(m, slot, x, y, r) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    poke32(m, 0x400190 + 8, x);
    poke32(m, 0x400190 + 12, y);
    poke32(m, 0x400190 + 16, r);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x17CB8);
    m.run_until(0, 0x400160, 5);
    check_clean(m);
    m.regs(0)["D0"]
}

fn check_case(m, want_d0, want_idx, label) {
    let d0 = m.regs(0)["D0"];
    if d0 != want_d0 {
        throw label + ": D0 want " + want_d0 + " got " + d0;
    }
    let idx = rd32(m, 0x40046A);
    if idx != want_idx {
        throw label + ": idx want " + want_idx + " got " + idx;
    }
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Table-1 exact hit: returns 1, plants index 0.
poke16(m, CNT, 1);
live_rec(m, T1, 0x10, 0x20);
poke32(m, IDX, SENT);
call_prox(m, T1 + 0xE2, 0x10, 0x20, 0x180);
check_case(m, 1, 0, "t1 exact");

// Table-1 offset hit: dx=4 dy=8 gives metric 152,
// still under the 0x180 radius. Pins the max plus
// 3 times shifted-min shape the decompile garbled.
poke32(m, IDX, SENT);
call_prox(m, T1 + 0xE2, 0x14, 0x28, 0x180);
check_case(m, 1, 0, "t1 offset");

// Table-2 hit: table 1 silent, returns 2, plants 0.
poke16(m, CNT, 0);
m.poke(0, T1 + 0x18, 0);
live_rec(m, T2, 0x30, 0x40);
poke32(m, IDX, SENT);
call_prox(m, T1 + 0xE2, 0x30, 0x40, 0x180);
check_case(m, 2, 0, "t2");

// Table-3 hit: record 2, returns 4, plants 2.
m.poke(0, T2 + 0x18, 0);
live_rec(m, T3 + 2 * 0x60, 0x50, 0x60);
poke32(m, IDX, SENT);
call_prox(m, T1 + 0xE2, 0x50, 0x60, 0x180);
check_case(m, 4, 2, "t3");

// Miss: far probe trips the early-out, returns 0,
// and the plant keeps its sentinel value.
m.poke(0, T3 + 2 * 0x60 + 0x18, 0);
poke32(m, IDX, SENT);
call_prox(m, T1 + 0xE2, 0x100, 0x200, 0x180);
check_case(m, 0, SENT, "miss");

print("prox ok: t1 exact/offset, t2, t3, miss");
