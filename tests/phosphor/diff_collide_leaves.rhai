// diff_collide_leaves.rhai - ROM-vs-C differentials for three
// leaves: the $2648C saved-point restore, the $1216A absolute
// value, and the $13A98 bounded RNG. Each call pokes a
// fixture into work RAM, calls the entry with its arguments,
// then asserts registers and memory. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_collide_leaves.rhai \
//     --machine marblemadness <roms>
//
// No boot is needed or wanted: reset RAM is the clean slate and
// each routine touches only its fixture, the stack, and (for the
// RNG) the $4003A6 state cell. Sound delivery through the
// low-RAM $23C handler is out of scope here.
//
// WHAT THIS FILE IS FOR. $2648C is reached by ONE `jsr`, at
// $29E94, and only when both marbles are standing on the goal -
// one call per two-player race, never in attract and never in a
// movie. No ab_sub row can pair a call that never happens, so
// routines.rhai marks it unreachable and the coverage is here, in
// a PLANT. That is the pattern for an unreachable routine; the
// thunk's own note in romcall.h used to call it unportable.

import "mach" as h;

// OUR CHIPS AND NOT ATARI'S. Without this the script runs the
// implicit --machine set, which is the genuine ROM with no entry
// patches, so the plant below would land on Atari's own $2648C
// and this file would compare Atari with Atari. It read that way
// for as long as all three leaves were unported.
let m = open_lenient("marblemadness", "build/romset-mod");

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;

h::arm_trap(m);

// $2648C: the restore takes the record long at (SP+4). The
// scratch slot starts zeroed; the routine plants the three
// longs and touches nothing else.
//
// LONGS, WHICH IS THE POINT. The staged values have non-zero
// low halves, so a port that moved `.w.whole` and left the
// fractions alone fails here - and the +$00/+$04 check below
// is what catches one that walked the wrong offsets.
h::poke32(m, 0x400684, 0x11111111);
h::poke32(m, 0x400688, 0x22222222);
h::poke32(m, 0x40068C, 0x33333333);
h::plant(m, STK, 0x2648C, "2648c", 5, [SLOT]);
if h::rd32(m, SLOT + 0x0C) != 0x11111111 {
    throw "2648c: +0x0C want 11111111 got " + h::rd32(m, SLOT + 0x0C);
}
if h::rd32(m, SLOT + 0x10) != 0x22222222 {
    throw "2648c: +0x10 want 22222222 got " + h::rd32(m, SLOT + 0x10);
}
if h::rd32(m, SLOT + 0x14) != 0x33333333 {
    throw "2648c: +0x14 want 33333333 got " + h::rd32(m, SLOT + 0x14);
}
if h::rd32(m, SLOT) != 0 || h::rd32(m, SLOT + 4) != 0 {
    throw "2648c: position touched";
}
print("publish ok");

// $1216A: absolute value takes the long at (SP+4) and
// returns it in D0. The INT32_MIN wrap stays
// host-tested; the ROM agrees by construction (neg.l).
fn call_abs(m, v) {
    h::plant(m, 0x400190, 0x1216A, "1216a", 5, [v & 0xFFFFFFFF])
}

if call_abs(m, 0) != 0 {
    throw "1216a: abs(0) nonzero";
}
if call_abs(m, 5) != 5 {
    throw "1216a: abs(5) wrong";
}
if call_abs(m, -5) != 5 {
    throw "1216a: abs(-5) wrong";
}
print("abs ok");

// $13A98: bounded RNG takes the bound long at (SP+4),
// steps the $4003A6 word, and returns the result in the
// D0 low word, leaving the D0 high word untouched. The
// reduction loop uses a signed greater-than compare,
// and a zero bound returns the stepped state. Mirrors
// the host R0 vectors, plus a high-word passthrough.
fn call_rand(m, bound, seed, d0hi) {
    h::poke16(m, 0x4003A6, seed);
    m.set_reg(0, "D0", d0hi * 65536 + seed);
    let d0 = h::plant(m, 0x400190, 0x13A98, "13a98", 5, [bound]);
    [d0, h::rd16(m, 0x4003A6)]
}

let r1 = call_rand(m, 8192, 0x1234, 0);
if r1[0] != 0x133C || r1[1] != 0x133C {
    throw "13a98: n=8192 want r=133C s=133C";
}
let r2 = call_rand(m, 2, 0, 0);
if r2[0] != 0 || r2[1] != 2 {
    throw "13a98: n=2 want r=0 s=2";
}
let r3 = call_rand(m, 0, 0xFFFF, 0);
if r3[0] != 0xFFFF || r3[1] != 0xFFFF {
    throw "13a98: n=0 want r=FFFF s=FFFF";
}
let r4 = call_rand(m, 40960, 0x8000, 0);
if r4[0] != 0x8081 || r4[1] != 0x4081 {
    throw "13a98: n=40960 want r=8081 s=4081";
}
let r5 = call_rand(m, 8192, 0x1234, 0xABCD);
if r5[0] != 0xABCD133C || r5[1] != 0x133C {
    throw "13a98: high word not preserved";
}
print("rand ok: 8192/2/0/40960 passthrough");
