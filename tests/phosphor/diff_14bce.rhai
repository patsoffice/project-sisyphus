// diff_14bce.rhai - ROM-vs-C differential for the $14BCE
// foe free-slot scan. Pokes the +0x18 status bytes of
// the four foe slots addressed through the $1F006
// pointer table, lays a trap return, sets pc to the
// entry, runs until the trap, then asserts D0 holds the
// last clear slot or -1. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14bce.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes all four status
// bytes, so every case is deterministic whatever the
// reset state holds. The stack sits at $401280 (the entry
// saves D2 on it); the trap cell holds $4AFC and
// run_until stops before executing it. $14BCE takes no
// arguments and returns the slot address in D0, or -1
// when none is clear. The -1 assert masks to the low
// long so it holds however the engine signs D0. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai.

import "mach" as h;

// Poke the +0x18 bytes of all four slots, clearing only
// the keep-th. Literals repeat the top consts: fn bodies
// cannot see script-level consts.
fn stage(m, keep) {
    for k in 0..4 {
        let rec = h::rd32(m, 0x1F006 + k * 4);
        if k == keep {
            h::poke8(m, rec + 0x18, 0);
        } else {
            h::poke8(m, rec + 0x18, 1);
        }
    }
}

// Call the $14BCE entry, returning D0.
fn call_14bce(m) {
    h::plant(m, 0x401280, 0x14BCE, "14bce", 30, [])
}

h::arm_trap(m);

// J0: all clear, the later entry wins.
h::poke8(m, h::rd32(m, 0x1F006) + 0x18, 0);
h::poke8(m, h::rd32(m, 0x1F006 + 4) + 0x18, 0);
h::poke8(m, h::rd32(m, 0x1F006 + 8) + 0x18, 0);
h::poke8(m, h::rd32(m, 0x1F006 + 12) + 0x18, 0);
if call_14bce(m) != h::rd32(m, 0x1F006 + 12) {
    throw "j0: want entry 3";
}
print("j0 ok");

// J1: first clear only.
stage(m, 0);
if call_14bce(m) != h::rd32(m, 0x1F006) {
    throw "j1: want entry 0";
}
print("j1 ok");

// J2: none clear returns -1.
stage(m, -1);
if (call_14bce(m) & 0xFFFFFFFF) != 0xFFFFFFFF {
    throw "j2: want -1";
}
print("j2 ok");

// J3: scattered clears, the last one wins.
stage(m, 1);
h::poke8(m, h::rd32(m, 0x1F006 + 12) + 0x18, 0);
if call_14bce(m) != h::rd32(m, 0x1F006 + 12) {
    throw "j3: want entry 3";
}
print("j3 ok");
