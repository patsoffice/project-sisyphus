// diff_15a12.rhai - ROM-vs-C differential for the $15A12
// marble placer. Stages the level cell, the marble slots,
// and the insert tables, lays a trap return, sets pc to
// the entry, runs until the trap, then asserts the planted
// slot cells and the sweep effects. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15a12.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte and long the routine reads. The level and entry
// tables stay live ROM: level 0 opens with a -1 entry and
// plants nothing, while level 1 opens with a (0, 0x1F)
// entry pointing at $2276E that plants with the $10 bound
// trim. The R1 plant runs the publish, ground, scroll,
// and spawn leaves on live tables; only the slot cells
// the routine writes as constants or from ROM bytes are
// asserted, never the ground/scroll/table-derived words.
// $15A12 takes the class pair as two stack longs. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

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

// Clear both marble slots, staging the holder long and
// the sweep words the later cases read.
fn clear_slots(m) {
    for k in 0..2 {
        let s = 0x4009A4 + k * 0x7C;
        poke8(m, s + 0x18, 0);
        poke32(m, s + 0x72, 0);
    }
}

// Call the $15A12 entry with the class pair.
fn call_15a12(m, c1, c2, budget) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, c1);
    poke32(m, 0x401288, c2);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x15A12);
    m.run_until(0, 0x400160, budget);
    check_clean(m, "15a12");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// R0: level 0 opens with -1, nothing plants.
clear_slots(m);
poke16(m, 0x400394, 0);
call_15a12(m, 0x16, 0x10, 60);
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "r0: want slot 0 kept dead";
}
if m.read(0, 0x400A20 + 0x18) != 0 {
    throw "r0: want slot 1 kept dead";
}
print("r0 ok");

// R1: level 1 plants entry 0 with the bound trim.
clear_slots(m);
poke8(m, 0x400A20 + 0x19, 0);
poke16(m, 0x400394, 1);
poke32(m, 0x400474, 0x400500);
poke16(m, 0x400500 + 0x18, 0);
m.write_bytes(0, 0x4003BC, [0xFF]);
poke8(m, 0x4001DC, 0);
call_15a12(m, 0x20, 0x00, 600);
let s = 0x400A20;
if rd32(m, s + 0x6E) != 0x2276E {
    throw "r1: want entry pointer planted";
}
if rd32(m, s + 0x72) != 0x2276E {
    throw "r1: want holder pointer planted";
}
if m.read(0, s + 0x1B) != 1 {
    throw "r1: want entry flavor planted";
}
if rd16(m, s + 0x76) != 0 {
    throw "r1: want low bound planted";
}
if rd16(m, s + 0x78) != 0x0F {
    throw "r1: want trimmed high bound";
}
if rd32(m, s + 0x0C) != 0x1440000 {
    throw "r1: want x position";
}
if rd32(m, s + 0x10) != 0x11C0000 {
    throw "r1: want y position";
}
if m.read(0, s + 0x18) != 1 {
    throw "r1: want slot live";
}
if m.read(0, s + 0x1A) != 0x20 {
    throw "r1: want slot mode";
}
if rd16(m, s + 0x6C) != 0xFFFF {
    throw "r1: want timer set";
}
if rd32(m, s + 0x04) != 0 {
    throw "r1: want velocity cleared";
}
if rd32(m, s + 0x00) != 0 {
    throw "r1: want velocity cleared lo";
}
if rd32(m, s + 0x22) != 0 {
    throw "r1: want scroll kept";
}
if rd32(m, s + 0x26) != 0 {
    throw "r1: want scroll shifted";
}
if m.read(0, s + 0x36) != 0 {
    throw "r1: want state clear";
}
if m.read(0, s + 0x58) != 0 {
    throw "r1: want shape clear";
}
for k in 0..5 {
    if rd16(m, s + 0x38 + k * 6) != 0 {
        throw "r1: want triplet words clear";
    }
}
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "r1: want other slot kept dead";
}
if m.read(0, 0x4001DC) != 2 {
    throw "r1: want spawn flavor inserted";
}
if m.read(0, 0x4001DD) != 0 {
    throw "r1: want spawn index inserted";
}
if m.read(0, 0x4003BC) != 0 {
    throw "r1: want queue advanced";
}
print("r1 ok");

// R2: full table breaks to a sweep kill.
clear_slots(m);
poke16(m, 0x400394, 0);
poke8(m, 0x4009A4 + 0x18, 1);
poke16(m, 0x4009A4 + 0x76, 0x20);
poke16(m, 0x4009A4 + 0x78, 0x00);
poke8(m, 0x4009A4 + 0x19, 0x42);
poke8(m, 0x400A20 + 0x18, 1);
poke16(m, 0x400A20 + 0x76, 0x77);
poke16(m, 0x400A20 + 0x78, 0x78);
poke8(m, 0x400A20 + 0x19, 8);
let ke = rd32(m, 0x1F0E2);
poke8(m, ke, 2);
poke8(m, ke + 1, 0x42);
m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
call_15a12(m, 0x20, 0x00, 60);
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "r2: want stale slot cleared";
}
if m.read(0, ke) != 0 {
    throw "r2: want entry zeroed";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "r2: want queue shifted";
}
if m.read(0, 0x400A20 + 0x18) != 1 {
    throw "r2: want other slot kept";
}
print("r2 ok");
