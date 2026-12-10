// diff_1a41e.rhai - ROM-vs-C differential for the $1A41E
// fixed-table copy. Lays a trap return, sets pc to the
// entry, runs until the trap, then asserts the $C0-word
// copy from $24514 through the $24694 pointer table and
// the $26B10 tail copy. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a41e.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: the case reads the live ROM block,
// the live pointer table, and the live tail source with
// no staging. $1A41E takes no arguments. The stack sits
// at $401280; the trap cell holds $4AFC and run_until
// stops before executing it. A fault mid-call throws out
// of run_until, and the exceptions assert below follows
// sight_1800f.rhai.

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

// Call the $1A41E entry.
fn call_1a41e(m) {
    poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1A41E);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "1a41e");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// M0: the fixed block copies through the table.
call_1a41e(m);
for k in 0..192 {
    let d = rd32(m, 0x24694 + k * 4);
    if rd16(m, d) != rd16(m, 0x24514 + k * 2) {
        throw "m0: want block word through";
    }
}
for k in 0..32 {
    if rd16(m, 0xB00000 + k * 2) != rd16(m, 0x1FBD0 + k * 2) {
        throw "m0: want tail word through";
    }
}
print("m0 ok");
