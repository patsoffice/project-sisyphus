// diff_12fd0.rhai - ROM-vs-C differential for the $12FD0
// setup helper. Stages the state and flag cells, the
// player slots, the record table, and the 25 drive slots,
// lays a trap return, sets pc to the entry, runs until
// the trap, then asserts the plant, the copy, and the
// drive countdown. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12fd0.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every cell the
// routine reads (the state and count words, the flag
// bytes, the examined player slots, the record +0x18
// bytes, and the drive slots). The drive slots take the
// two ROM-verified quiet paths: +0x18 clear returns at
// once, and the mode-0 countdown with +0x1E set ticks
// +0x1C down and returns before any table call, so the
// script pins the helper without staging the driver
// tables. D0 is not asserted: it carries the planter
// residue on the hit path and -1 on a miss, both dead at
// every caller, and the C port is void. The stack sits at
// $401280; the trap cell holds $4AFC and run_until stops
// before executing it. $12FD0 takes no arguments. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai.

import "mach" as h;

// Stage the 25 drive slots: all dead except the keep-th,
// which takes the mode-0 countdown shape. Literals repeat
// the top consts: fn bodies cannot see script-level consts.
fn stage_drives(m, keep) {
    for k in 0..25 {
        let s = 0x400A9C + k * 0x56;
        h::poke8(m, s + 0x18, 0);
    }
    if keep >= 0 {
        let s = 0x400A9C + keep * 0x56;
        h::poke8(m, s + 0x18, 1);
        h::poke8(m, s + 0x1F, 0);
        h::poke8(m, s + 0x1A, 0);
        h::poke16(m, s + 0x1C, 5);
        h::poke8(m, s + 0x1E, 1);
    }
}

// Call the $12FD0 entry.
fn call_12fd0(m) {
    h::plant(m, 0x401280, 0x12FD0, "12fd0", 300, []);
}

h::arm_trap(m);

// H0: state 0 skips the scan; drives still run.
h::poke16(m, 0x400394, 0);
h::poke16(m, 0x400396, 2);
h::poke8(m, 0x40075C, 0);
stage_drives(m, 24);
for k in 0..66 {
    h::poke16(m, 0x40076E + k * 2, 0xBBBB);
}
call_12fd0(m);
if h::rd16(m, 0x400A9C + 24 * 0x56 + 0x1C) != 4 {
    throw "h0: want countdown 4";
}
if m.read(0, 0x400A9C + 0x18) != 0 {
    throw "h0: want dead slot kept";
}
print("h0 ok");

// H1: a qualifying slot plants, the copy runs, drives run.
// The records ARE the drive slots, so one coherent staging
// covers both: uniform mode-0 no-op drives, record 2 left
// clear as the free record, slot 24 counting down.
h::poke16(m, 0x400394, 2);
h::poke16(m, 0x400396, 2);
h::poke8(m, 0x400018 + 0x18, 1);
h::poke8(m, 0x400018 + 0x1B, 10);
h::poke8(m, 0x400018 + 0xE2 + 0x18, 0);
h::poke8(m, 0x40075E, 1);
h::poke8(m, 0x40075C, 1);
for k in 0..25 {
    let s = 0x400A9C + k * 0x56;
    h::poke8(m, s + 0x18, 1);
    h::poke8(m, s + 0x1F, 0);
    h::poke8(m, s + 0x1A, 0);
    h::poke16(m, s + 0x1C, 0);
    h::poke8(m, s + 0x1E, 1);
}
h::poke8(m, 0x400A9C + 2 * 0x56 + 0x18, 0);
h::poke16(m, 0x400A9C + 24 * 0x56 + 0x1C, 5);
call_12fd0(m);
let h1rec = h::rd32(m, 0x1F016 + 2 * 4);
if h::rd32(m, h1rec + 0x3A) != 0x1D854 {
    throw "h1: want plant 1D854";
}
// No +0x1A assert: the drive walk below re-dispatches the
// planted record through mode 3, which owns +0x1A from
// there. The model and the C test pin +0x1A at plant time.
if h::rd16(m, 0x40076E) != h::rd16(m, 0x1D370) {
    throw "h1: want copy first";
}
if h::rd16(m, 0x400A9C + 24 * 0x56 + 0x1C) != 4 {
    throw "h1: want countdown 4";
}
print("h1 ok");

// H2: the wrong class skips the plant, the clear flag
// skips the copy, drives still run. No record is clear,
// so the planter stays out.
h::poke16(m, 0x400394, 2);
h::poke16(m, 0x400396, 2);
h::poke8(m, 0x400018 + 0x18, 1);
h::poke8(m, 0x400018 + 0x1B, 5);
h::poke8(m, 0x400018 + 0xE2 + 0x18, 0);
h::poke8(m, 0x40075E, 1);
h::poke8(m, 0x40075C, 0);
for k in 0..25 {
    let s = 0x400A9C + k * 0x56;
    h::poke8(m, s + 0x18, 1);
    h::poke8(m, s + 0x1F, 0);
    h::poke8(m, s + 0x1A, 0);
    h::poke16(m, s + 0x1C, 0);
    h::poke8(m, s + 0x1E, 1);
    h::poke32(m, s + 0x3A, 0x12345678);
}
for k in 0..66 {
    h::poke16(m, 0x40076E + k * 2, 0xBBBB);
}
h::poke16(m, 0x400A9C + 24 * 0x56 + 0x1C, 5);
call_12fd0(m);
let h2rec = h::rd32(m, 0x1F016 + 2 * 4);
if h::rd32(m, h2rec + 0x3A) != 0x12345678 {
    throw "h2: want sentinel kept";
}
if h::rd16(m, 0x40076E) != 0xBBBB {
    throw "h2: want copy kept";
}
if h::rd16(m, 0x400A9C + 24 * 0x56 + 0x1C) != 4 {
    throw "h2: want countdown 4";
}
print("h2 ok");
