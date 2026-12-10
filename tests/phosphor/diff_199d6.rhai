// diff_199d6.rhai - ROM-vs-C differential for the $199D6
// publish pack. Stages a scratch record and the h97e
// word, lays a trap return plus the record pointer, sets
// pc to the entry, runs until the trap, then asserts the
// published words and the packed scroll long. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_199d6.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every byte and
// word the routine reads. $199D6 takes the record
// pointer; the publish cells and h97e are fixed work-RAM
// addresses the routine addresses directly. The stack
// sits at $401280; the trap cell holds $4AFC and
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

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Call the $199D6 entry with the record pointer.
fn call_199d6(m, rec) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, rec);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x199D6);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "199d6");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// P0: small positive point packs through.
poke16(m, 0x400800 + 0x0C, 0x0100);
poke16(m, 0x400800 + 0x10, 0x0200);
poke16(m, 0x400800 + 0x14, 0x0010);
poke16(m, 0x40097E, 0x0000);
call_199d6(m, 0x400800);
if rd16(m, 0x400690) != 0x0100 {
    throw "p0: want gx published";
}
if rd16(m, 0x400692) != 0x0200 {
    throw "p0: want gy published";
}
if rd32(m, 0x400800 + 0x20) != 0x0188FEE4 {
    throw "p0: want scroll packed";
}
print("p0 ok");

// P1: negative point exercises the sign extension.
poke16(m, 0x400800 + 0x0C, 0xFFF0);
poke16(m, 0x400800 + 0x10, 0x0008);
poke16(m, 0x400800 + 0x14, 0xFF00);
poke16(m, 0x40097E, 0x0010);
call_199d6(m, 0x400800);
if rd16(m, 0x400690) != 0xFFF0 {
    throw "p1: want gx published";
}
if rd16(m, 0x400692) != 0x0008 {
    throw "p1: want gy published";
}
if rd32(m, 0x400800 + 0x20) != 0x00A0FF68 {
    throw "p1: want scroll packed";
}
print("p1 ok");

// P2: large point wraps the low word.
poke16(m, 0x400800 + 0x0C, 0x1000);
poke16(m, 0x400800 + 0x10, 0x0000);
poke16(m, 0x400800 + 0x14, 0x0000);
poke16(m, 0x40097E, 0x0000);
call_199d6(m, 0x400800);
if rd16(m, 0x400690) != 0x1000 {
    throw "p2: want gx published";
}
if rd16(m, 0x400692) != 0x0000 {
    throw "p2: want gy published";
}
if rd32(m, 0x400800 + 0x20) != 0xF088F854 {
    throw "p2: want scroll packed";
}
print("p2 ok");
