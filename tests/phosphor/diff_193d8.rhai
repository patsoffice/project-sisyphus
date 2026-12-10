// diff_193d8.rhai - ROM-vs-C differential for the $193D8
// neighbor scan. Pokes the 9 live records plus a scratch
// caller record, lays a trap return, sets pc to the
// entry, runs until the trap, then asserts D0 holds the
// 1/0 hit result. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_193d8.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the status, mode,
// and point words of all 9 records at $401890, so every
// case is deterministic whatever the reset state holds.
// $193D8 takes the caller record address plus the x/y
// point as three stack longs (the point values live in
// the low words) and walks the hardcoded $401890 table.
// A fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Poke all 9 records dead, then arm record k live with
// the given mode and point. Literals repeat the table
// base: fn bodies cannot see script-level consts.
fn stage(m, k, mode, px, py) {
    for i in 0..9 {
        let rec = 0x401890 + i * 0x28;
        if i == k {
            poke8(m, rec + 0x18, 1);
            poke8(m, rec + 0x1A, mode);
            poke16(m, rec + 0x0C, px);
            poke16(m, rec + 0x10, py);
        } else {
            poke8(m, rec + 0x18, 0);
        }
    }
}

// Call the $193D8 entry with the scratch caller record
// and the point, returning D0.
fn call_193d8(m, x, y) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, 0x400500);
    poke32(m, 0x401288, x);
    poke32(m, 0x40128C, y);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x193D8);
    m.run_until(0, 0x400160, 60);
    check_clean(m, "193d8");
    m.regs(0)["D0"]
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// R0: live non-mode-2 record within 12 of the point.
stage(m, 2, 0, 0x105, 0x203);
if call_193d8(m, 0x100, 0x200) != 1 {
    throw "r0: want hit";
}
print("r0 ok");

// R1: no live record near the point.
stage(m, -1, 0, 0, 0);
if call_193d8(m, 0x100, 0x200) != 0 {
    throw "r1: want miss";
}
print("r1 ok");

// R2: matching point but mode 2 stays a miss.
stage(m, 5, 2, 0x105, 0x203);
if call_193d8(m, 0x100, 0x200) != 0 {
    throw "r2: want mode-2 miss";
}
print("r2 ok");
