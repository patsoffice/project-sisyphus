// diff_1cc62.rhai - ROM-vs-C differential for the $1CC62
// ground query. Takes the rebuild flag as a long on the
// stack: with a nonzero low byte it runs the $1CABA
// rebuild first, then folds the extent words at $401C28
// into $4006A4/$4006A6 and returns the scaled height in
// D0. Stages the extent words, the fold select word at
// $4006A2, and the scale words at $40069E/$4006A0, lays
// a trap return plus the rebuild long, sets pc to the
// entry, runs until the trap, then asserts D0 and the
// two fold outputs. Throws on mismatch.
//
// The prologue pushes seven registers, so with a7 set
// straight at the frame the rebuild long sits at stack+4
// and its low byte selects the rebuild. The stack sits
// at $401280, clear of the $401C28 blocks the rebuild
// writes; the trap cell holds $4AFC and run_until stops
// before executing it. A fault mid-call throws out of
// run_until, and the exceptions assert below follows
// sight_1800f.rhai. The $401C28 block is debugger
// backed: a poke-then-read round-trips, and the live
// probes below confirm the C vectors before asserting.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1cc62.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every fixture byte
// the routine reads. Expected values come from the
// /tmp C probe running the C port over the same staged
// bytes (G0 851968/12/16, G1 753664/24/4, G2/G3 zero),
// which the live ROM runs here confirm.
//
// Host vectors: v_wind_ground in tests/test_respawn.c.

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

// Call the $1CC62 entry with the rebuild flag. The
// prologue pushes seven registers, so with a7 set
// straight at the frame the flag long sits at stack+4.
fn call_1cc62(m, rebuild) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, rebuild);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1CC62);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "1cc62");
}

// Rebuild scratch: G696=0 and G698=0x14 give s=0 with
// smax=0, so every $1CABA iteration takes the zero fill.
// Mirrors the diff_caba zero path; the video word stays
// staged but unread on this path.
fn stage_rebuild(m) {
    poke16(m, 0x400696, 0);
    poke16(m, 0x400698, 0x14);
    poke16(m, 0x400478, 0x100);
    poke32(m, 0x400474, 0x400C00);
    poke32(m, 0x400C00, 0x400D00);
    poke16(m, 0x400C00 + 0x18, 0);
    poke32(m, 0x40065A, 0x400B00);
    poke32(m, 0xA00066, 0x12345678);
    poke16(m, 0x400B00 + 0x2CE, 0);
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// G0: no rebuild, fold arm zero. C38-C42 lands in G6A4
// and C36-C38 lands in G6A6; the scaled sum plus C42
// shifted up 16 returns 0xD0000. Mirrors host h0.
poke16(m, 0x4006A2, 0);
poke16(m, 0x401C38, 0x0010);
poke16(m, 0x401C42, 0x0004);
poke16(m, 0x401C36, 0x0020);
poke16(m, 0x401C2C, 0x0000);
poke16(m, 0x40069E, 0x0002);
poke16(m, 0x4006A0, 0x0003);
call_1cc62(m, 0);
if m.regs(0)["D0"] != 851968 {
    throw "g0: want D0 851968 got " + m.regs(0)["D0"];
}
if rd16(m, 0x4006A4) != 12 {
    throw "g0: want g4 12";
}
if rd16(m, 0x4006A6) != 16 {
    throw "g0: want g6 16";
}
print("g0 ok");

// G1: no rebuild, fold arm nonzero. C36-C2C lands in
// G6A4 and C2C-C42 lands in G6A6; the return is
// 0xB8000. Mirrors host h0b.
poke16(m, 0x4006A2, 1);
poke16(m, 0x401C36, 0x0020);
poke16(m, 0x401C2C, 0x0008);
poke16(m, 0x401C42, 0x0004);
poke16(m, 0x401C38, 0x0000);
poke16(m, 0x40069E, 0x0002);
poke16(m, 0x4006A0, 0x0003);
call_1cc62(m, 0);
if m.regs(0)["D0"] != 753664 {
    throw "g1: want D0 753664 got " + m.regs(0)["D0"];
}
if rd16(m, 0x4006A4) != 24 {
    throw "g1: want g4 24";
}
if rd16(m, 0x4006A6) != 4 {
    throw "g1: want g6 4";
}
print("g1 ok");

// G2: rebuild with the fold arm zero. The rebuild
// zero-fills the $401C28 blocks, so both folds read 0
// and the return is 0. Mirrors host h0c.
stage_rebuild(m);
poke16(m, 0x40069E, 0x0002);
poke16(m, 0x4006A0, 0x0003);
poke16(m, 0x4006A2, 0);
call_1cc62(m, 1);
if m.regs(0)["D0"] != 0 {
    throw "g2: want D0 0 got " + m.regs(0)["D0"];
}
if rd16(m, 0x4006A4) != 0 {
    throw "g2: want g4 0";
}
if rd16(m, 0x4006A6) != 0 {
    throw "g2: want g6 0";
}
if rd16(m, 0x401C28) != 0 {
    throw "g2: want out zero";
}
if rd16(m, 0x401C42) != 0 {
    throw "g2: want c42 zero";
}
print("g2 ok");

// G3: rebuild with the fold arm nonzero. Same zero
// fill, so the nonzero arm still folds to 0.
stage_rebuild(m);
poke16(m, 0x40069E, 0x0002);
poke16(m, 0x4006A0, 0x0003);
poke16(m, 0x4006A2, 1);
call_1cc62(m, 1);
if m.regs(0)["D0"] != 0 {
    throw "g3: want D0 0 got " + m.regs(0)["D0"];
}
if rd16(m, 0x4006A4) != 0 {
    throw "g3: want g4 0";
}
if rd16(m, 0x4006A6) != 0 {
    throw "g3: want g6 0";
}
print("g3 ok");
