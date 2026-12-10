// diff_14c46.rhai - ROM-vs-C differential for the $14C46
// foe placer. Stages the level cell, the foe slots, and
// the insert tables, lays a trap return, sets pc to the
// entry, runs until the trap, then asserts the planted
// slot cells and the sweep effects. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14c46.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte, long, and table link the routine reads. The level
// and entry tables stay live ROM: level 0 opens with a -1
// entry and plants nothing, while level 1 entry 2 (0x06,
// 0x22, $2267A) straddles the (0, 6) class pair. The R1
// plant runs the publish, ground, pack, sight, and spawn
// leaves on live tables; only the slot cells the routine
// writes as constants or from ROM bytes are asserted, plus
// the queue splice. The sight walk reads live ROM tables;
// the pack and ground longs stay unasserted. $14C46 takes
// the class pair as two stack longs. A fault mid-call
// throws out of run_until, and the exceptions assert below
// follows sight_1800f.rhai.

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

// Clear all four foe slots, clearing the holder longs so
// the matcher misses.
fn clear_foes(m) {
    for k in 0..4 {
        let s = 0x401302 + k * 0x60;
        poke8(m, s + 0x18, 0);
        poke32(m, s + 0x4E, 0);
    }
}

// Call the $14C46 entry with the class pair.
fn call_14c46(m, c1, c2, budget) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, c1);
    poke32(m, 0x401288, c2);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x14C46);
    m.run_until(0, 0x400160, budget);
    check_clean(m, "14c46");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// R0: level 0 opens with -1, nothing plants.
clear_foes(m);
poke16(m, 0x400394, 0);
call_14c46(m, 0x16, 0x10, 60);
for k in 0..4 {
    if m.read(0, 0x401302 + k * 0x60 + 0x18) != 0 {
        throw "r0: want slot kept dead";
    }
}
print("r0 ok");

// R1: level 1 plants entry 2 into the last foe slot.
clear_foes(m);
poke8(m, 0x401422 + 0x19, 0);
poke16(m, 0x400394, 1);
poke32(m, 0x400474, 0x400500);
poke16(m, 0x400500 + 0x18, 0);
poke32(m, 0x401302 + 0x58, 0x400500);
poke32(m, 0x400500, 0xFFFFFFFF);
m.write_bytes(0, 0x4003BC, [0xFF]);
poke8(m, 0x4001DC, 0);
call_14c46(m, 0x00, 0x06, 600);
let s = 0x401422;
if rd32(m, s + 0x4A) != 0x2267A {
    throw "r1: want entry pointer planted";
}
if rd32(m, s + 0x4E) != 0x2267A {
    throw "r1: want holder pointer planted";
}
if m.read(0, s + 0x1B) != 4 {
    throw "r1: want entry flavor planted";
}
if rd16(m, s + 0x52) != 6 {
    throw "r1: want low bound planted";
}
if rd16(m, s + 0x54) != 0x22 {
    throw "r1: want high bound planted";
}
if rd32(m, s + 0x0C) != 0x1EC0000 {
    throw "r1: want x position";
}
if rd32(m, s + 0x10) != 0x19C0000 {
    throw "r1: want y position";
}
if m.read(0, s + 0x18) != 1 {
    throw "r1: want slot live";
}
if m.read(0, s + 0x1A) != 0 {
    throw "r1: want slot mode clear";
}
if rd32(m, s + 0x04) != 0 {
    throw "r1: want velocity cleared";
}
if rd32(m, s + 0x00) != 0 {
    throw "r1: want velocity cleared lo";
}
if m.read(0, s + 0x26) != 1 {
    throw "r1: want mark set";
}
if m.read(0, s + 0x24) != 0 {
    throw "r1: want flag clear";
}
if m.read(0, s + 0x25) != 2 {
    throw "r1: want flavor set";
}
if rd32(m, s + 0x5C) != 0x20C18 {
    throw "r1: want sequence pointer hi";
}
if rd32(m, s + 0x58) != 0x20C18 {
    throw "r1: want sequence pointer lo";
}
if m.read(0, 0x401302 + 0x18) != 0 {
    throw "r1: want other slots kept dead";
}
if m.read(0, 0x4001DC) != 4 {
    throw "r1: want spawn flavor inserted";
}
if m.read(0, 0x4001DD) != 0 {
    throw "r1: want spawn index inserted";
}
if m.read(0, 0x4003BC) != 0 {
    throw "r1: want queue advanced";
}
print("r1 ok");

// R2: empty level breaks to a sweep kill.
clear_foes(m);
poke16(m, 0x400394, 0);
poke8(m, 0x401302 + 0x18, 1);
poke16(m, 0x401302 + 0x52, 0x20);
poke16(m, 0x401302 + 0x54, 0x00);
poke8(m, 0x401302 + 0x19, 0x42);
poke8(m, 0x401362 + 0x18, 1);
poke16(m, 0x401362 + 0x52, 0x77);
poke8(m, 0x401362 + 0x19, 8);
let ke = rd32(m, 0x1F0E2);
poke8(m, ke, 4);
poke8(m, ke + 1, 0x42);
m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
call_14c46(m, 0x20, 0x00, 60);
if m.read(0, 0x401302 + 0x18) != 0 {
    throw "r2: want stale slot cleared";
}
if m.read(0, ke) != 0 {
    throw "r2: want entry zeroed";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "r2: want queue shifted";
}
if m.read(0, 0x401362 + 0x18) != 1 {
    throw "r2: want other slot kept";
}
print("r2 ok");
