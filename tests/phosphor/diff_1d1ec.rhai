// diff_1d1ec.rhai - ROM-vs-C differential for the $1D1EC
// ghost mover. Stages a scratch slot, its target record,
// and the advance tables, lays a trap return, sets pc to
// the entry, runs until the trap, then asserts the
// advanced record link, the velocity longs, and the
// stamped frame. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1d1ec.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte, long, and table link the routine reads. The slot
// lives at $400500, its target record at $400540, and the
// advance tables at $400560/$400580 under the staged
// $400396 count of zero (the $1D242 tail then scans
// nothing, so no boot state can leak in). $1D1EC takes
// the slot address as one stack long. A fault mid-call
// throws out of run_until, and the exceptions assert
// below follows sight_1800f.rhai.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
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

// Stage the slot words, link the target record and the
// advance table, and quiet the player scan.
fn stage(m, px, py, xvel, rec0, rec1, rec2, tbl, tgt0, tgt1) {
    poke32(m, 0x400500 + 0x0C, px);
    poke32(m, 0x400500 + 0x10, py);
    poke32(m, 0x400500, xvel);
    poke32(m, 0x400500 + 0x2C, 0x400540);
    poke32(m, 0x400500 + 0x30, tbl);
    poke8(m, 0x400540, rec0);
    poke8(m, 0x400540 + 1, rec1);
    poke8(m, 0x400540 + 2, rec2);
    poke8(m, tbl + 24, tgt0);
    poke8(m, tbl + 24 + 1, tgt1);
    poke16(m, 0x400396, 0);
}

// Call the $1D1EC entry with the scratch slot address.
fn call_1d1ec(m) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, 0x400500);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1D1EC);
    m.run_until(0, 0x400160, 60);
    check_clean(m, "1d1ec");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// R0: arrival matches, advance fires, x-first step.
stage(m, 0xC00000, 0xFD600000, 0, 24, 0xAC, 6, 0x400560, 3, 4);
call_1d1ec(m);
if rd32(m, 0x400500 + 0x2C) != 0x400578 {
    throw "r0: want advanced record link";
}
if rd32(m, 0x400500) != 0xFFF80000 {
    throw "r0: want -x velocity";
}
if rd32(m, 0x400500 + 0x04) != 0 {
    throw "r0: want y velocity clear";
}
if rd32(m, 0x400500 + 0x3E) != 0x20F24 {
    throw "r0: want zero frame";
}
if rd32(m, 0x400500 + 0x3A) != 0x20F24 {
    throw "r0: want link";
}
print("r0 ok");

// R1: x mismatch, no advance, x-first step at same record.
stage(m, 0xC00000, 0xFD600000, 0, 25, 0xAC, 6, 0x400560, 3, 4);
call_1d1ec(m);
if rd32(m, 0x400500 + 0x2C) != 0x400540 {
    throw "r1: want record link kept";
}
if rd32(m, 0x400500) != 0x80000 {
    throw "r1: want +x velocity";
}
if rd32(m, 0x400500 + 0x04) != 0 {
    throw "r1: want y velocity clear";
}
if rd32(m, 0x400500 + 0x3E) != 0x20EA4 {
    throw "r1: want +x frame";
}
print("r1 ok");

// R2: negative stride, y-first step. The table sits 8
// above the target so stride -2 lands on it.
poke8(m, 0x400578, 10);
poke8(m, 0x400578 + 1, 30);
stage(m, 0x500000, 0xA00000, 1, 10, 20, 0xFE, 0x400580, 0, 0);
call_1d1ec(m);
if rd32(m, 0x400500 + 0x2C) != 0x400578 {
    throw "r2: want backed-up record link";
}
if rd32(m, 0x400500) != 0 {
    throw "r2: want x velocity clear";
}
if rd32(m, 0x400500 + 0x04) != 0x80000 {
    throw "r2: want +y velocity";
}
if rd32(m, 0x400500 + 0x3E) != 0x20EC4 {
    throw "r2: want +y frame";
}
print("r2 ok");
