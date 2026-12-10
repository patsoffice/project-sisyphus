// diff_10456.rhai - ROM-vs-C differential for the $10456
// player-slot reset. Pokes fixtures into work RAM, lays a
// trap return, sets pc to the entry, runs until the trap,
// then asserts the cleared slots, the index bytes, the
// per-index table bytes, and the tail cells. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_10456.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// case re-pokes every cell the leaf reads (the count word
// and the option byte), plus garbage in every cell it
// writes to prove the write. The stack sits at $401280
// where CPU pushes round-trip; the trap cell holds $4AFC
// and run_until stops before executing it. $10456 takes
// no arguments. A fault mid-call throws out of
// run_until, and the exceptions assert below follows
// sight_1800f.rhai.
//
// NOTE (coverage): the count word compares signed (R3
// pins -1 clearing both slots), the dead arm preserves
// +0x1A (R0/R2/R3 pin the staged garbage there), and the
// option byte masks through & $30 (R2 pins $FF to $30,
// R3 pins $C0 to 0). The C suite pins the same vectors
// in host tests; this script pins them against the ROM.

const TRAP = 0x400160;
const STK = 0x401280;
const S0 = 0x400018;
const S1 = 0x4000FA;
const COUNT = 0x400396;
const TAB0 = 0x400996;
const TAB1 = 0x4009A2;
const A4 = 0x4003A4;
const BA = 0x4003BA;
const E0 = 0x4003E0;
const W10 = 0x400010;
const E8 = 0x4003E8;
const OPT = 0x4003DC;
const MODE = 0x400398;
const C54 = 0x400654;
const C56 = 0x400656;
const C58 = 0x400658;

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

// Stage garbage in every cell $10456 writes. Literals
// repeat the top consts: fn bodies cannot see them.
fn dirty(m) {
    poke32(m, 0x400018 + 0xBC, 0xA5A5A5A5);
    poke16(m, 0x400018 + 0xD2, 0x5A5A);
    m.write_bytes(0, 0x400018 + 0x18, [0x5A, 0x5A, 0x5A]);
    poke32(m, 0x4000FA + 0xBC, 0xA5A5A5A5);
    poke16(m, 0x4000FA + 0xD2, 0x5A5A);
    m.write_bytes(0, 0x4000FA + 0x18, [0x5A, 0x5A, 0x5A]);
    m.write_bytes(0, 0x400996, [0x5A]);
    m.write_bytes(0, 0x4009A2, [0x5A]);
    m.write_bytes(0, 0x4003A4, [0x5A]);
    m.write_bytes(0, 0x4003BA, [0x5A]);
    m.write_bytes(0, 0x4003E0, [0x5A]);
    poke32(m, 0x400010, 0xA5A5A5A5);
    m.write_bytes(0, 0x4003E8, [0x5A]);
    m.write_bytes(0, 0x400398, [0x5A]);
    m.write_bytes(0, 0x400654, [0x5A]);
    m.write_bytes(0, 0x400656, [0x5A]);
    m.write_bytes(0, 0x400658, [0x5A]);
}

// Call the $10456 entry. Literals repeat the top consts:
// fn bodies cannot see script-level consts.
fn call_10456(m) {
    poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x10456);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "10456");
}

fn check_slots(m, tag, st0, mode0, st1, mode1) {
    if rd32(m, 0x400018 + 0xBC) != 0 {
        throw tag + ": s0 bc";
    }
    if rd16(m, 0x400018 + 0xD2) != 0 {
        throw tag + ": s0 d2";
    }
    if m.read(0, 0x400018 + 0x19) != 0 {
        throw tag + ": s0 idx";
    }
    if m.read(0, 0x400018 + 0x18) != st0 {
        throw tag + ": s0 st";
    }
    if m.read(0, 0x400018 + 0x1A) != mode0 {
        throw tag + ": s0 mode";
    }
    if rd32(m, 0x4000FA + 0xBC) != 0 {
        throw tag + ": s1 bc";
    }
    if rd16(m, 0x4000FA + 0xD2) != 0 {
        throw tag + ": s1 d2";
    }
    if m.read(0, 0x4000FA + 0x19) != 1 {
        throw tag + ": s1 idx";
    }
    if m.read(0, 0x4000FA + 0x18) != st1 {
        throw tag + ": s1 st";
    }
    if m.read(0, 0x4000FA + 0x1A) != mode1 {
        throw tag + ": s1 mode";
    }
}

fn check_tail(m, tag, mode) {
    if m.read(0, 0x4003A4) != 0xFF {
        throw tag + ": a4";
    }
    if m.read(0, 0x4003BA) != 0 {
        throw tag + ": ba";
    }
    if m.read(0, 0x4003E0) != 0 {
        throw tag + ": e0";
    }
    if rd32(m, 0x400010) != 0 {
        throw tag + ": w10";
    }
    if m.read(0, 0x4003E8) != 1 {
        throw tag + ": e8";
    }
    if m.read(0, 0x400398) != mode {
        throw tag + ": mode";
    }
    if m.read(0, 0x400654) != 0 {
        throw tag + ": c54";
    }
    if m.read(0, 0x400656) != 0 {
        throw tag + ": c56";
    }
    if m.read(0, 0x400658) != 0 {
        throw tag + ": c58";
    }
    if m.read(0, 0x400996) != 0xFF {
        throw tag + ": tab0";
    }
    if m.read(0, 0x4009A2) != 0xFF {
        throw tag + ": tab1";
    }
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// R0: count 0, opt 0 clears both slots.
dirty(m);
poke16(m, COUNT, 0);
m.write_bytes(0, OPT, [0]);
call_10456(m);
check_slots(m, "r0", 0, 0x5A, 0, 0x5A);
check_tail(m, "r0", 0);
print("r0 ok");

// R1: count 2, opt 0x30 takes both slots live.
dirty(m);
poke16(m, COUNT, 2);
m.write_bytes(0, OPT, [0x30]);
call_10456(m);
check_slots(m, "r1", 3, 6, 3, 6);
check_tail(m, "r1", 0x30);
print("r1 ok");

// R2: count 1 splits the pair, opt 0xFF masks to 0x30.
dirty(m);
poke16(m, COUNT, 1);
m.write_bytes(0, OPT, [0xFF]);
call_10456(m);
check_slots(m, "r2", 3, 6, 0, 0x5A);
check_tail(m, "r2", 0x30);
print("r2 ok");

// R3: count -1 clears both slots, opt 0xC0 masks to 0.
dirty(m);
poke16(m, COUNT, 0xFFFF);
m.write_bytes(0, OPT, [0xC0]);
call_10456(m);
check_slots(m, "r3", 0, 0x5A, 0, 0x5A);
check_tail(m, "r3", 0);
print("r3 ok");
