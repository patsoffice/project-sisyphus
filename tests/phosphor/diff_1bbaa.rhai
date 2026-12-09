// diff_1bbaa.rhai - ROM-vs-C differential for the $1BBAA
// slot-loop guard leaf. Pokes the live threshold and
// class tables with scratch slots, lays a trap return,
// sets pc to the entry, and asserts the flag plus the
// +0xCB marks. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1bbaa.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted. The stack sits below $40200 where CPU
// pushes round-trip, and the trap cell holds $4AFC with
// run_until stopping before executing it. $1BBAA takes
// no arguments. A fault mid-call throws out of run_until,
// and the exceptions assert below follows
// sight_1800f.rhai. Every case re-pokes each byte the
// guard reads: the flag, the threshold compare, the
// count, and both slots.
//
// State 4 reads the live $24A94 threshold 0x7D against
// the zeroed compare and the live $24AA8 list (14,
// first byte non--1), so the fire path runs over live
// tables.

const TRAP = 0x400160;
const STK = 0x400190;
const S0 = 0x400018;
const S1 = 0x4000FA;

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Call the $1BBAA entry with no arguments.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_1bbaa(m) {
    poke32(m, 0x400190, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x1BBAA);
    m.run_until(0, 0x400160, 5);
    check_clean(m, "1bbaa");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Shared zeroing: the flag, the compare byte, the count,
// and both slots the guard scans.
fn zero_all(m) {
    m.poke(0, 0x40076C, 0);
    m.poke(0, 0x400444, 0);
    poke16(m, 0x400396, 0);
    poke16(m, 0x400394, 0);
    m.poke(0, 0x400018 + 0x18, 0);
    m.poke(0, 0x400018 + 0x1A, 0);
    m.poke(0, 0x400018 + 0x1B, 0);
    poke16(m, 0x400018 + 0x6A, 0);
    m.poke(0, 0x400018 + 0xCB, 0);
    m.poke(0, 0x4000FA + 0x18, 0);
    m.poke(0, 0x4000FA + 0x1A, 0);
    m.poke(0, 0x4000FA + 0x1B, 0);
    poke16(m, 0x4000FA + 0x6A, 0);
    m.poke(0, 0x4000FA + 0xCB, 0);
}

// Fire over live tables: state 4 carries threshold 0x7D
// past the zeroed compare, the $24AA8 list holds 14, and
// slot 0 names it inside the word window. Mirrors the
// C A1 vector shape with the live class byte.
zero_all(m);
m.poke(0, 0x40076C, 1);
poke16(m, 0x400394, 4);
poke16(m, 0x400396, 2);
m.poke(0, 0x400018 + 0x18, 1);
m.poke(0, 0x400018 + 0x1A, 0);
m.poke(0, 0x400018 + 0x1B, 0x14);
poke16(m, 0x400018 + 0x6A, 5);
m.poke(0, 0x4000FA + 0x18, 1);
m.poke(0, 0x4000FA + 0x1A, 0);
m.poke(0, 0x4000FA + 0x1B, 8);
poke16(m, 0x4000FA + 0x6A, 3);
call_1bbaa(m);
if m.read(0, 0x40076C) != 0 {
    throw "fire: want flag clear";
}
if m.read(0, 0x400018 + 0xCB) != 1 {
    throw "fire: want mark0";
}
if m.read(0, 0x4000FA + 0xCB) != 1 {
    throw "fire: want sweep1";
}
print("fire ok");

// Class miss: slot 0 names 09, which the state-4 list
// lacks, so the flag survives.
zero_all(m);
m.poke(0, 0x40076C, 1);
poke16(m, 0x400394, 4);
poke16(m, 0x400396, 2);
m.poke(0, 0x400018 + 0x18, 1);
m.poke(0, 0x400018 + 0x1A, 0);
m.poke(0, 0x400018 + 0x1B, 9);
poke16(m, 0x400018 + 0x6A, 5);
call_1bbaa(m);
if m.read(0, 0x40076C) != 1 {
    throw "miss: want flag armed";
}
if m.read(0, 0x400018 + 0xCB) != 0 {
    throw "miss: want no mark";
}
print("miss ok");

// Word bound: slot 0 names 07 but sits on the window
// edge at 7, so the guard skips it.
zero_all(m);
m.poke(0, 0x40076C, 1);
poke16(m, 0x400394, 4);
poke16(m, 0x400396, 1);
m.poke(0, 0x400018 + 0x18, 1);
m.poke(0, 0x400018 + 0x1A, 0);
m.poke(0, 0x400018 + 0x1B, 0x14);
poke16(m, 0x400018 + 0x6A, 7);
call_1bbaa(m);
if m.read(0, 0x40076C) != 1 {
    throw "bound: want flag armed";
}
if m.read(0, 0x400018 + 0xCB) != 0 {
    throw "bound: want no mark";
}
print("bound ok");

print("1bbaa ok: fire, miss, bound");
