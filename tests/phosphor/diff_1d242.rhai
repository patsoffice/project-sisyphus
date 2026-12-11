// diff_1d242.rhai - ROM-vs-C differential for the $1D242
// ghost stepper. Stages a scratch slot, its target
// record, and the player scan pair, lays a trap return,
// sets pc to the entry, runs until the trap, then asserts
// the velocity longs, the stamped frame, the link, and
// the flag byte. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1d242.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte, long, and table link the routine reads. The slot
// lives at $400500, its target record at $400540, and the
// player scan walks the live $400018 table under the
// staged $400396 count (no boot means the caller's demo
// state cannot leak in). $1D242 takes the slot address as
// one stack long. A fault mid-call throws out of
// run_until, and the exceptions assert below follows
// sight_1800f.rhai.

import "mach" as h;

// Stage the slot words, link the target record, and stage
// the player scan pair.
fn stage(m, px, py, xvel, rec0, rec1, idx, n, p0live, p0idx) {
    h::poke32(m, 0x400500 + 0x0C, px);
    h::poke32(m, 0x400500 + 0x10, py);
    h::poke32(m, 0x400500, xvel);
    h::poke32(m, 0x400500 + 0x2C, 0x400540);
    h::poke8(m, 0x400540, rec0);
    h::poke8(m, 0x400540 + 1, rec1);
    h::poke8(m, 0x400500 + 0x1B, idx);
    h::poke16(m, 0x400396, n);
    if p0live == 1 {
        h::poke8(m, 0x400018 + 0x18, 1);
        h::poke8(m, 0x400018 + 0x1B, p0idx);
    } else {
        h::poke8(m, 0x400018 + 0x18, 0);
    }
    if n > 1 {
        h::poke8(m, 0x400018 + 0xE2 + 0x18, 0);
    }
}

// Call the $1D242 entry with the scratch slot address.
fn call_1d242(m) {
    h::plant(m, 0x401280, 0x1D242, "1d242", 60, [0x400500]);
}

h::arm_trap(m);

// R0: x-first step toward +x, no match.
stage(m, 0, 0, 0, 5, 7, 0, 2, 0, 0);
call_1d242(m);
if h::rd32(m, 0x400500) != 0x80000 {
    throw "r0: want x velocity";
}
if h::rd32(m, 0x400500 + 0x04) != 0 {
    throw "r0: want y velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != 0x20EA4 {
    throw "r0: want +x frame";
}
if h::rd32(m, 0x400500 + 0x3A) != 0x20EA4 {
    throw "r0: want link";
}
if m.read(0, 0x400500 + 0x25) != 2 {
    throw "r0: want flag clear";
}
print("r0 ok");

// R1: y-first step toward +y with a player match.
stage(m, 0, 0, 1, 3, 9, 6, 2, 1, 6);
call_1d242(m);
if h::rd32(m, 0x400500 + 0x04) != 0x80000 {
    throw "r1: want y velocity";
}
if h::rd32(m, 0x400500) != 0 {
    throw "r1: want x velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != 0x20EC4 {
    throw "r1: want +y frame";
}
if m.read(0, 0x400500 + 0x25) != 1 {
    throw "r1: want flag set";
}
print("r1 ok");

// R2: y-first step toward -y.
stage(m, 0, 0x480000, 1, 0, 3, 0, 0, 0, 0);
call_1d242(m);
if h::rd32(m, 0x400500 + 0x04) != 0xFFF80000 {
    throw "r2: want -y velocity";
}
if h::rd32(m, 0x400500) != 0 {
    throw "r2: want x velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != 0x20EE4 {
    throw "r2: want -y frame";
}
if m.read(0, 0x400500 + 0x25) != 2 {
    throw "r2: want flag clear";
}
print("r2 ok");

// R3: arrival steps nothing.
stage(m, 0, 0, 0, 0, 0, 7, 2, 1, 6);
call_1d242(m);
if h::rd32(m, 0x400500) != 0 {
    throw "r3: want x velocity clear";
}
if h::rd32(m, 0x400500 + 0x04) != 0 {
    throw "r3: want y velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != 0x20F24 {
    throw "r3: want zero frame";
}
if m.read(0, 0x400500 + 0x25) != 2 {
    throw "r3: want flag clear";
}
print("r3 ok");
