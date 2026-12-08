// diff_t6g_leaves.rhai - ROM-vs-C differentials for the
// t6g worker leaves: the $2648C slot publish, the $1216A
// absolute value, and the $13A98 bounded RNG. Each call
// pokes a fixture into work RAM, lays a trap return plus
// arguments, sets pc to the entry, runs until the trap,
// then asserts registers and memory. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_t6g_leaves.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// routine touches only its fixture, the stack, and (for
// the RNG) the $4003A6 state cell. The stack sits below
// $40200 where CPU pushes round-trip; the trap cell holds
// $4AFC and run_until stops before executing it. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai. Sound delivery
// through the low-RAM $23C handler is out of scope here:
// these scripts assert registers and RAM only, and the
// C sound latch stays host-tested.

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

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// $2648C: publish takes the slot long at (SP+4). The
// scratch slot starts zeroed; the routine plants the
// three longs and touches nothing else.
poke32(m, 0x400684, 0x11111111);
poke32(m, 0x400688, 0x22222222);
poke32(m, 0x40068C, 0x33333333);
poke32(m, STK, TRAP);
poke32(m, STK + 4, SLOT);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", STK);
m.set_reg(0, "pc", 0x2648C);
m.run_until(0, TRAP, 5);
check_clean(m, "2648c");
if rd32(m, SLOT + 0x0C) != 0x11111111 {
    throw "2648c: +0x0C want 11111111 got " + rd32(m, SLOT + 0x0C);
}
if rd32(m, SLOT + 0x10) != 0x22222222 {
    throw "2648c: +0x10 want 22222222 got " + rd32(m, SLOT + 0x10);
}
if rd32(m, SLOT + 0x14) != 0x33333333 {
    throw "2648c: +0x14 want 33333333 got " + rd32(m, SLOT + 0x14);
}
if rd32(m, SLOT) != 0 || rd32(m, SLOT + 4) != 0 {
    throw "2648c: position touched";
}
print("publish ok");

// $1216A: absolute value takes the long at (SP+4) and
// returns it in D0. The INT32_MIN wrap stays
// host-tested; the ROM agrees by construction (neg.l).
fn call_abs(m, v) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, v & 0xFFFFFFFF);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x1216A);
    m.run_until(0, 0x400160, 5);
    check_clean(m, "1216a");
    m.regs(0)["D0"]
}

if call_abs(m, 0) != 0 {
    throw "1216a: abs(0) nonzero";
}
if call_abs(m, 5) != 5 {
    throw "1216a: abs(5) wrong";
}
if call_abs(m, -5) != 5 {
    throw "1216a: abs(-5) wrong";
}
print("abs ok");

// $13A98: bounded RNG takes the bound long at (SP+4),
// steps the $4003A6 word, and returns the result in the
// D0 low word, leaving the D0 high word untouched. The
// reduction loop uses a signed greater-than compare,
// and a zero bound returns the stepped state. Mirrors
// the host R0 vectors, plus a high-word passthrough.
fn call_rand(m, bound, seed, d0hi) {
    poke16(m, 0x4003A6, seed);
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, bound);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "D0", d0hi * 65536 + seed);
    m.set_reg(0, "pc", 0x13A98);
    m.run_until(0, 0x400160, 5);
    check_clean(m, "13a98");
    [m.regs(0)["D0"], rd16(m, 0x4003A6)]
}

let r1 = call_rand(m, 8192, 0x1234, 0);
if r1[0] != 0x133C || r1[1] != 0x133C {
    throw "13a98: n=8192 want r=133C s=133C";
}
let r2 = call_rand(m, 2, 0, 0);
if r2[0] != 0 || r2[1] != 2 {
    throw "13a98: n=2 want r=0 s=2";
}
let r3 = call_rand(m, 0, 0xFFFF, 0);
if r3[0] != 0xFFFF || r3[1] != 0xFFFF {
    throw "13a98: n=0 want r=FFFF s=FFFF";
}
let r4 = call_rand(m, 40960, 0x8000, 0);
if r4[0] != 0x8081 || r4[1] != 0x4081 {
    throw "13a98: n=40960 want r=8081 s=4081";
}
let r5 = call_rand(m, 8192, 0x1234, 0xABCD);
if r5[0] != 0xABCD133C || r5[1] != 0x133C {
    throw "13a98: high word not preserved";
}
print("rand ok: 8192/2/0/40960 passthrough");
