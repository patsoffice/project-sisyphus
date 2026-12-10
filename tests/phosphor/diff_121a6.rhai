// diff_121a6.rhai - ROM-vs-C differential for the $121A6
// palette clearer. Stages sample garbage across palette
// RAM, lays a trap return, sets pc to the entry, runs
// until the trap, then asserts all $200 longs read zero.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_121a6.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: the case re-pokes its fixture bytes.
// The stack sits at $401280 where CPU pushes round-trip;
// the trap cell holds $4AFC and run_until stops before
// executing it. $121A6 takes no arguments. The post-state
// is deterministic (all zero), so a sparse garbage sample
// stages the proof and the full sweep asserts it. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai.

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

// Call the $121A6 entry. Literals repeat the top consts:
// fn bodies cannot see script-level consts.
fn call_121a6(m) {
    poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x121A6);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "121a6");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// P0: $200-long clear over $B00000 with sample garbage.
for i in 0..32 {
    poke32(m, 0xB00000 + i * 64, 0xA5A5A5A5);
}
call_121a6(m);
for i in 0..512 {
    if rd32(m, 0xB00000 + i * 4) != 0 {
        throw "p0: long " + i;
    }
}
print("p0 ok");
