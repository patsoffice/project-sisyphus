// diff_11ac2.rhai - ROM-vs-C differential for the $11AC2
// word-table copy. Pokes garbage over the destination,
// lays a trap return, sets pc to the entry, runs until
// the trap, then asserts all 66 words match the live ROM
// source and the guard words survived. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_11ac2.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and the
// case re-pokes every fixture byte. The stack sits at
// $401280 where CPU pushes round-trip; the trap cell
// holds $4AFC and run_until stops before executing it.
// $11AC2 takes no arguments. The ROM source at $1D370 is
// read live, never staged, so the script pins the copy
// against whatever the ROM holds.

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

// Call the $11AC2 entry. Literals repeat the top consts:
// fn bodies cannot see script-level consts.
fn call_11ac2(m) {
    poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x11AC2);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "11ac2");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// W0: 66-word copy with garbage staged over the target.
for i in 0..66 {
    poke16(m, 0x40076E + i * 2, 0xA5A5);
}
poke16(m, 0x40076C, 0x5A5A);
poke16(m, 0x4007F2, 0x5A5A);
call_11ac2(m);
for i in 0..66 {
    if rd16(m, 0x40076E + i * 2) != rd16(m, 0x1D370 + i * 2) {
        throw "w0: word " + i;
    }
}
if rd16(m, 0x40076C) != 0x5A5A {
    throw "w0: lo-guard";
}
if rd16(m, 0x4007F2) != 0x5A5A {
    throw "w0: hi-guard";
}
print("w0 ok");
