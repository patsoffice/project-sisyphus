// diff_172c2.rhai - ROM-vs-C differential for the $172C2
// ghost free-slot scan. Pokes the +0x18 status bytes of
// the seven ghost slots at $401482, lays a trap return,
// sets pc to the entry, runs until the trap, then asserts
// D0 holds the last clear slot or -1. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_172c2.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes all seven status
// bytes, so every case is deterministic whatever the
// reset state holds. $172C2 takes no arguments and walks
// the records directly (stride $42, no pointer table).
// The stack sits at $401280 (the entry saves D2/D3 on
// it); the trap cell holds $4AFC and run_until stops
// before executing it. The -1 assert masks to the low
// long so it holds however the engine signs D0. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai.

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

// Poke the +0x18 bytes of all seven slots, clearing only
// the keep-th. Literals repeat the top consts: fn bodies
// cannot see script-level consts.
fn stage(m, keep) {
    for k in 0..7 {
        let rec = 0x401482 + k * 0x42;
        if k == keep {
            poke8(m, rec + 0x18, 0);
        } else {
            poke8(m, rec + 0x18, 1);
        }
    }
}

// Call the $172C2 entry, returning D0.
fn call_172c2(m) {
    poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x172C2);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "172c2");
    m.regs(0)["D0"]
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// X0: all clear, the later entry wins.
for k in 0..7 {
    poke8(m, 0x401482 + k * 0x42 + 0x18, 0);
}
if call_172c2(m) != 0x401482 + 6 * 0x42 {
    throw "x0: want slot 6";
}
print("x0 ok");

// X1: first clear only.
stage(m, 0);
if call_172c2(m) != 0x401482 {
    throw "x1: want slot 0";
}
print("x1 ok");

// X2: none clear returns -1.
stage(m, -1);
if (call_172c2(m) & 0xFFFFFFFF) != 0xFFFFFFFF {
    throw "x2: want -1";
}
print("x2 ok");

// X3: scattered clears, the last one wins.
stage(m, 1);
poke8(m, 0x401482 + 3 * 0x42 + 0x18, 0);
poke8(m, 0x401482 + 5 * 0x42 + 0x18, 0);
if call_172c2(m) != 0x401482 + 5 * 0x42 {
    throw "x3: want slot 5";
}
print("x3 ok");
