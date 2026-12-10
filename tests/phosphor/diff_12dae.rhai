// diff_12dae.rhai - ROM-vs-C differential for the $12DAE
// pointer matcher. Pokes the 25 live drive records plus
// a scratch caller record, lays a trap return, sets pc
// to the entry, runs until the trap, then asserts D0
// holds the 1/0 hit result. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12dae.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the status, held
// pointer, and class bytes of all 25 records at $400A9C
// plus the caller long, so every case is deterministic
// whatever the reset state holds. $12DAE takes the caller
// record address as one stack long and walks the
// hardcoded $400A9C table. A fault mid-call throws out
// of run_until, and the exceptions assert below follows
// sight_1800f.rhai.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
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

// Poke all 25 records dead, then arm record k with the
// given held pointer and class byte. Literals repeat the
// table base: fn bodies cannot see script-level consts.
fn stage(m, k, held, cls) {
    for i in 0..25 {
        let rec = 0x400A9C + i * 0x56;
        if i == k {
            poke8(m, rec + 0x18, 1);
            poke32(m, rec + 0x3A, held);
            poke8(m, rec + 0x1F, cls);
        } else {
            poke8(m, rec + 0x18, 0);
        }
    }
}

// Call the $12DAE entry with the scratch caller record,
// returning D0.
fn call_12dae(m, want) {
    poke32(m, 0x400500 + 2, want);
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, 0x400500);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x12DAE);
    m.run_until(0, 0x400160, 60);
    check_clean(m, "12dae");
    m.regs(0)["D0"]
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// R0: live record holds the caller pointer.
stage(m, 3, 0x12345678, 0);
if call_12dae(m, 0x12345678) != 1 {
    throw "r0: want hit";
}
print("r0 ok");

// R1: no live record holds the caller pointer.
stage(m, -1, 0, 0);
if call_12dae(m, 0x12345678) != 0 {
    throw "r1: want miss";
}
print("r1 ok");

// R2: null caller pointer with class $0C hits.
stage(m, 7, 0xDEADBEEF, 0x0C);
if call_12dae(m, 0) != 1 {
    throw "r2: want null-class hit";
}
print("r2 ok");
