// diff_17346.rhai - ROM-vs-C differential for the $17346
// ghost transition spawner. Stages the seven stride-$42
// ghost records at $401482 (dead, plus sweep victims),
// the level word $400394, the RNG seed $4003A6, the
// ground cells, a zero-cap height table, an empty queue
// at $4003BC, and a zeroed spawn table at $4001DC, lays
// a trap return plus the two class bytes, sets pc to the
// entry, runs until the trap, then asserts the plant,
// the sweep, the shared cells, and the spawn slots.
// Throws on mismatch.
//
// The expectations below are tests/models/setup_model.py
// GH0/GH1 vectors: the fixed arms plant the live L5
// chains ($240E6/$2410A) and the random arm the live
// $23D66 table ($23FFE chain), all ROM reads. The
// $1CC62 fold is 0: the zero height-table cap makes the
// rebuild zero the extent block, clobbering the staged
// ground cells the fold reads. The queue shift reads the
// live $1F0E2 box table, so only the spawn slots (first
// free takes, queue-independent) are asserted exactly;
// the host test pins the exact queue order with a
// controlled box table. The sweep unqueue finds no
// (0x0E, victim-id) entry, so it never fires. $17346
// takes the two class bytes on the stack. The stack sits
// at $401280; the trap cell holds $4AFC and run_until
// stops before executing it. A fault mid-call throws out
// of run_until, and the exceptions assert below follows
// sight_1800f.rhai.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_17346.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every fixture byte
// the routine reads. The entry table stays live ROM.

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

// Stage the seven ghost records: all dead with id 7,
// record 0 live with the given sweep words and id,
// record 1 live with idle words and id.
fn stage_recs(m, w0, w136, id0, id1) {
    for k in 0..7 {
        let s = 0x401482 + k * 0x42;
        poke8(m, s + 0x18, 0);
        poke8(m, s + 0x19, 7);
        poke32(m, s + 0x30, 0x00FF0000);
        poke16(m, s + 0x34, 0);
        poke16(m, s + 0x36, 0);
    }
    poke8(m, 0x401482 + 0x18, 1);
    poke16(m, 0x401482 + 0x34, w0);
    poke8(m, 0x401482 + 0x19, id0);
    poke32(m, 0x401482 + 0x30, 0x00FF0000);
    poke8(m, 0x401482 + 0x42 + 0x18, 1);
    poke16(m, 0x401482 + 0x42 + 0x34, 0x05);
    poke16(m, 0x401482 + 0x42 + 0x36, w136);
    poke8(m, 0x401482 + 0x42 + 0x19, id1);
    poke32(m, 0x401482 + 0x42 + 0x30, 0x00FF0000);
}

// Stage the shared environment: the fold inputs, the
// scroll, the publish height, the zero-cap table, the
// seed, an empty queue, and a zeroed spawn table. The
// $4001C28 extent block and the $4001Cxx ground cells
// are outside the debugger-backed window, so they stay
// unstaged: the zero cap forces the rebuild down the
// zero arm, which zeroes whatever they hold before the
// fold reads them, and the host test pins the exact
// zeroed extent words.
fn stage_env(m, seed) {
    poke16(m, 0x4006A2, 0);
    poke16(m, 0x40069E, 0x0002);
    poke16(m, 0x4006A0, 0x0003);
    poke16(m, 0x400696, 0);
    poke16(m, 0x400698, 0);
    poke16(m, 0x40097E, 0x0040);
    poke32(m, 0x400474, 0x400380);
    poke16(m, 0x400398, 0);
    poke16(m, 0x400396, 0);
    for o in 0..0x20 {
        poke8(m, 0x4003BC + o, 0xFF);
    }
    for o in 0..0x1B2 {
        poke8(m, 0x4001DC + o, 0);
    }
    poke16(m, 0x4003A6, seed);
}

// Call the $17346 entry with the two class bytes. The
// prologue reads the low bytes at (0x27,SP)/(0x2B,SP)
// after its eight-register push, so with a7 set straight
// at the frame the trap goes first, then the two longs.
fn call_17346(m, c1, c2) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, c1);
    poke32(m, 0x401288, c2);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x17346);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "17346");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// F0: two fixed spawns (level 5, c1 0x1A, c2 0) plus
// one sweep clear. No random arm: the seed stays put.
poke16(m, 0x400394, 5);
stage_recs(m, 0x1A, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
call_17346(m, 0x1A, 0);
if rd16(m, 0x4003A6) != 0x1234 {
    throw "f0: want seed untouched";
}
if m.read(0, 0x401482 + 0x18) != 0 {
    throw "f0: want victim cleared";
}
if m.read(0, 0x401482 + 0x42 + 0x18) != 1 {
    throw "f0: want keeper live";
}
for k in 2..7 {
    if m.read(0, 0x401482 + k * 0x42 + 0x18) != (if k == 5 || k == 6 { 1 } else { 0 }) {
        throw "f0: want spawn liveness";
    }
}
if rd16(m, 0x401482 + 6 * 0x42 + 0x0C) != 0x0180 {
    throw "f0: want rec6 x";
}
if rd16(m, 0x401482 + 6 * 0x42 + 0x10) != 0x0140 {
    throw "f0: want rec6 y";
}
if rd32(m, 0x401482 + 6 * 0x42) != 0xFFF80000 {
    throw "f0: want rec6 vel";
}
if rd32(m, 0x401482 + 6 * 0x42 + 0x28) != 0x0048FF34 {
    throw "f0: want rec6 pack";
}
if rd32(m, 0x401482 + 6 * 0x42 + 0x2C) != 0x000240EA {
    throw "f0: want rec6 target";
}
if rd16(m, 0x401482 + 5 * 0x42 + 0x0C) != 0x0190 {
    throw "f0: want rec5 x";
}
if rd32(m, 0x401482 + 5 * 0x42 + 0x28) != 0x0050FF20 {
    throw "f0: want rec5 pack";
}
if rd32(m, 0x401482 + 5 * 0x42 + 0x2C) != 0x0002410E {
    throw "f0: want rec5 target";
}
if rd32(m, 0x401482 + 6 * 0x42 + 0x14) != 0 {
    throw "f0: want rec6 ground";
}
if rd16(m, 0x400690) != 0x0190 {
    throw "f0: want g690";
}
if rd16(m, 0x400692) != 0x0158 {
    throw "f0: want g692";
}
if rd16(m, 0x4006A4) != 0 {
    throw "f0: want g6a4 folded";
}
if rd16(m, 0x4006A6) != 0 {
    throw "f0: want g6a6 folded";
}
if m.read(0, 0x4001DC) != 0x0E {
    throw "f0: want spawn bank";
}
print("f0 ok");

// F1: one random spawn (level 2, c1 0x25, c2 0x24)
// plus one sweep clear. The draw steps the seed.
poke16(m, 0x400394, 2);
stage_recs(m, 0x25, 0x20, 0x41, 0x42);
stage_env(m, 0x1234);
call_17346(m, 0x25, 0x24);
if rd16(m, 0x4003A6) != 0x48D1 {
    throw "f1: want stepped seed";
}
if m.read(0, 0x401482 + 0x18) != 0 {
    throw "f1: want victim cleared";
}
if m.read(0, 0x401482 + 0x42 + 0x18) != 1 {
    throw "f1: want keeper live";
}
for k in 2..6 {
    if m.read(0, 0x401482 + k * 0x42 + 0x18) != 0 {
        throw "f1: want mid recs dead";
    }
}
if m.read(0, 0x401482 + 6 * 0x42 + 0x18) != 1 {
    throw "f1: want spawn live";
}
if m.read(0, 0x401482 + 6 * 0x42 + 0x1B) != 5 {
    throw "f1: want spawn kind";
}
if rd16(m, 0x401482 + 6 * 0x42 + 0x0C) != 0x01E8 {
    throw "f1: want rec6 x";
}
if rd16(m, 0x401482 + 6 * 0x42 + 0x10) != 0x01D8 {
    throw "f1: want rec6 y";
}
if rd32(m, 0x401482 + 6 * 0x42) != 0xFFF80000 {
    throw "f1: want rec6 vel";
}
if rd32(m, 0x401482 + 6 * 0x42 + 0x28) != 0x0078FEB4 {
    throw "f1: want rec6 pack";
}
if rd32(m, 0x401482 + 6 * 0x42 + 0x2C) != 0x00024002 {
    throw "f1: want rec6 target";
}
if rd32(m, 0x401482 + 6 * 0x42 + 0x14) != 0 {
    throw "f1: want rec6 ground";
}
if rd16(m, 0x400690) != 0x01E8 {
    throw "f1: want g690";
}
if rd16(m, 0x400692) != 0x01D8 {
    throw "f1: want g692";
}
if m.read(0, 0x4001DC) != 0x0E {
    throw "f1: want spawn bank";
}
if m.read(0, 0x4001DC + 1) != 7 {
    throw "f1: want spawn id";
}
print("f1 ok");
