// diff_1a668.rhai - ROM-vs-C differential for the $1A668
// tile decoder. Stages the shared bit/pen streams in work
// RAM, lays a trap return plus the dest, bits, and pen
// longs, sets D6 to zero and pc to the entry, runs until
// the trap, then asserts the 36 dest words against the
// model-pinned expectations. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a668.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: the single case re-pokes every byte
// the routine reads. The decoder reads tables A and B
// from the fixed ROM tables, so the script first asserts
// their opening words match the model fixtures, pinning
// the ROM revision. The stack sits at $401280; the trap
// cell holds $4AFC and run_until stops before executing
// it. D6 is the threaded accumulator the C caller owns;
// dest words exercise it observably, and registers cannot
// be read back. A fault mid-call throws out of run_until,
// and the exceptions assert below follows sight_1800f.rhai.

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

// Call the $1A668 entry with dest, bits, and pen longs.
fn call_1a668(m, dest, bits, pen) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, dest);
    poke32(m, 0x401288, bits);
    poke32(m, 0x40128C, pen);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "d6", 0);
    m.set_reg(0, "pc", 0x1A668);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "1a668");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// Tables A and B open with the model fixture words.
if rd16(m, 0x2499A) != 0x015F {
    throw "want table A revision";
}
if rd16(m, 0x249DA) != 0xABCD {
    throw "want table B revision";
}

// Shared streams from tests/test_tile.c; counts stay
// decimal as in the C fixture.
m.write_bytes(0, 0x400800, [0x80, 0x04, 0x3B, 0x8C, 0x7A, 0xF8, 0x00, 0x43, 0x39, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00]);
m.write_bytes(0, 0x400820, [0x05, 0x02, 0x0A, 0x03, 0x19, 0x04, 0x28, 0x05]);
// Model-pinned expectations from tests/models/tile_model.py.
m.write_bytes(0, 0x400890, [0x02, 0x00, 0x02, 0x01, 0x02, 0x02, 0x02, 0x03, 0x02, 0x04, 0x03, 0x05, 0x03, 0x06, 0x03, 0x07, 0x03, 0x08, 0x04, 0x71, 0x03, 0x00, 0x03, 0x00, 0x03, 0x00, 0x03, 0x00, 0x03, 0x00, 0x04, 0x00, 0x04, 0x00, 0x04, 0x00, 0x04, 0x4D, 0x04, 0x4E, 0x04, 0x4D, 0x04, 0x4E, 0x04, 0x4D, 0x04, 0x4E, 0x04, 0x4D, 0x04, 0x4E, 0x04, 0x00, 0x04, 0x01, 0x04, 0x02, 0x04, 0x03, 0x04, 0x04, 0x04, 0x05, 0x04, 0x06, 0x04, 0x07, 0x05, 0x52, 0x04, 0x00]);

// L0: the shared stream decodes through the live tables.
call_1a668(m, 0x400840, 0x400800, 0x400820);
for k in 0..36 {
    if rd16(m, 0x400840 + k * 2) != rd16(m, 0x400890 + k * 2) {
        throw "l0: want dest word through";
    }
}
print("l0 ok");
