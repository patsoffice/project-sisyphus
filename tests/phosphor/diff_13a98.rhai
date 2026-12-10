// diff_13a98.rhai - ROM-vs-C differential for the $13A98
// bounded RNG. Stages a seed at $4003A6, lays a trap
// return plus the bound long, sets pc to the entry, runs
// until the trap, then asserts the stepped state word.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13a98.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the seed and the
// bound it reads. Only the state stepping is pinned here;
// the result returns in D0, which scripts cannot read,
// and the dest words of every other differential cover no
// such register. The stepping agrees with the port on all
// four cases; the two documented rand.h corners (zero
// bound return, signed reduction) stay out of reach. The
// stack sits at $401280; the trap cell holds $4AFC and
// run_until stops before executing it. A fault mid-call
// throws out of run_until, and the exceptions assert
// below follows sight_1800f.rhai.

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

// Call the $13A98 entry with the bound long.
fn call_13a98(m, bound) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, bound);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x13A98);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "13a98");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// R0: bound 2 steps the seed to 0x48D1.
poke16(m, 0x4003A6, 0x1234);
call_13a98(m, 2);
if rd16(m, 0x4003A6) != 0x48D1 {
    throw "r0: want stepped state";
}
print("r0 ok");

// R1: bound 4 steps the seed to 0x91A2.
poke16(m, 0x4003A6, 0x1234);
call_13a98(m, 4);
if rd16(m, 0x4003A6) != 0x91A2 {
    throw "r1: want stepped state";
}
print("r1 ok");

// R2: bound 0x20 steps the seed to 0x8D13.
poke16(m, 0x4003A6, 0x1234);
call_13a98(m, 0x20);
if rd16(m, 0x4003A6) != 0x8D13 {
    throw "r2: want stepped state";
}
print("r2 ok");

// R3: bound 0 steps the seed once to 0x2468.
poke16(m, 0x4003A6, 0x1234);
call_13a98(m, 0);
if rd16(m, 0x4003A6) != 0x2468 {
    throw "r3: want stepped state";
}
print("r3 ok");
