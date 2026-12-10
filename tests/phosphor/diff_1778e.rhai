// diff_1778e.rhai - ROM-vs-C differential for the $1778E
// scroll packer. Stages a scratch slot plus the height
// cell, lays a trap return, sets pc to the entry, runs
// until the trap, then asserts the packed slot long and
// the shared publish words. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1778e.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte and long the routine reads. The slot lives at
// $400500 scratch; the height cell is the fixed $40097E
// the ROM reads. $1778E takes the
// slot address as one stack long and returns nothing;
// all effects land in memory. A fault mid-call throws out
// of run_until, and the exceptions assert below follows
// sight_1800f.rhai.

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

// Stage the slot words and the fixed height cell.
fn stage(m, x, y, g, h) {
    poke16(m, 0x400500 + 0x0C, x);
    poke16(m, 0x400500 + 0x10, y);
    poke32(m, 0x400500 + 0x14, g);
    poke16(m, 0x40097E, h);
}

// Call the $1778E entry with the scratch slot address.
fn call_1778e(m) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, 0x400500);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1778E);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "1778e");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// W0: zero-ground pack.
stage(m, 0x24, 0x2C, 0, 0);
call_1778e(m);
if rd32(m, 0x400500 + 0x28) != 0x90002C {
    throw "w0: want pack";
}
if rd16(m, 0x400690) != 0x24 {
    throw "w0: want gx published";
}
if rd16(m, 0x400692) != 0x2C {
    throw "w0: want gy published";
}
print("w0 ok");

// W1: wrapped hi pack.
stage(m, 0x3FC, 0x04, 0, 0);
call_1778e(m);
if rd32(m, 0x400500 + 0x28) != 0xFC90FE54 {
    throw "w1: want pack";
}
print("w1 ok");

// W2: ground-fed pack.
stage(m, 0x24, 0x2C, 0x10000, 0x10);
call_1778e(m);
if rd32(m, 0x400500 + 0x28) != 0x90003D {
    throw "w2: want pack";
}
print("w2 ok");
