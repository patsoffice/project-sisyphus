// diff_159d8.rhai - ROM-vs-C differential for the $159D8
// marble holder check. Pokes the 2 live marble records
// plus a scratch caller record, lays a trap return, sets
// pc to the entry, runs until the trap, then asserts D0
// holds the 1/0 hit result. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_159d8.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the status and
// holder longs of both records at $4009A4 plus the
// caller long, so every case is deterministic whatever
// the reset state holds. $159D8 takes the caller record
// address as one stack long and walks the hardcoded
// $4009A4 pair. A fault mid-call throws out of
// run_until, and the exceptions assert below follows
// sight_1800f.rhai.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Poke both records dead, then arm record k live with
// the given holder long. Literals repeat the table
// base: fn bodies cannot see script-level consts.
fn stage(m, k, held) {
    for i in 0..2 {
        let rec = 0x4009A4 + i * 0x7C;
        if i == k {
            poke8(m, rec + 0x18, 1);
            poke32(m, rec + 0x72, held);
        } else {
            poke8(m, rec + 0x18, 0);
        }
    }
}

// Call the $159D8 entry with the scratch caller record,
// returning D0.
fn call_159d8(m, want) {
    poke32(m, 0x400500 + 2, want);
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, 0x400500);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x159D8);
    m.run_until(0, 0x400160, 60);
    check_clean(m, "159d8");
    m.regs(0)["D0"]
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// R0: live record holds the caller long.
stage(m, 0, 0x12345678);
if call_159d8(m, 0x12345678) != 1 {
    throw "r0: want hit";
}
print("r0 ok");

// R1: both records dead.
stage(m, -1, 0);
if call_159d8(m, 0x12345678) != 0 {
    throw "r1: want miss";
}
print("r1 ok");

// R2: live record holds a different long.
stage(m, 1, 0xDEADBEEF);
if call_159d8(m, 0x12345678) != 0 {
    throw "r2: want stale miss";
}
print("r2 ok");
