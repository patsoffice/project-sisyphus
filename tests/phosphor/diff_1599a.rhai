// diff_1599a.rhai - ROM-vs-C differential for the $1599A
// marble free-slot scan. Pokes the +0x18 status bytes of
// the two marble slots addressed through the $1EFFE
// pointer table, lays a trap return, sets pc to the
// entry, runs until the trap, then asserts D0 holds the
// last clear slot or -1. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1599a.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes both status
// bytes, so every case is deterministic whatever the
// reset state holds. The stack sits at $401280 (the entry
// saves D2 on it); the trap cell holds $4AFC and
// run_until stops before executing it. $1599A takes no
// arguments and returns the slot address in D0, or -1
// when none is clear. The -1 assert masks to the low
// long so it holds however the engine signs D0. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai.

import "mach" as h;

// Poke the +0x18 bytes of both slots, clearing only
// the keep-th. Literals repeat the top consts: fn bodies
// cannot see script-level consts.
fn stage(m, keep) {
    for k in 0..2 {
        let rec = h::rd32(m, 0x1EFFE + k * 4);
        if k == keep {
            h::poke8(m, rec + 0x18, 0);
        } else {
            h::poke8(m, rec + 0x18, 1);
        }
    }
}

// Call the $1599A entry, returning D0.
fn call_1599a(m) {
    h::plant(m, 0x401280, 0x1599A, "1599a", 30, [])
}

h::arm_trap(m);

// V0: both clear, the later entry wins.
h::poke8(m, h::rd32(m, 0x1EFFE) + 0x18, 0);
h::poke8(m, h::rd32(m, 0x1EFFE + 4) + 0x18, 0);
if call_1599a(m) != h::rd32(m, 0x1EFFE + 4) {
    throw "v0: want entry 1";
}
print("v0 ok");

// V1: first clear only.
stage(m, 0);
if call_1599a(m) != h::rd32(m, 0x1EFFE) {
    throw "v1: want entry 0";
}
print("v1 ok");

// V2: second clear only.
stage(m, 1);
if call_1599a(m) != h::rd32(m, 0x1EFFE + 4) {
    throw "v2: want entry 1";
}
print("v2 ok");

// V3: none clear returns -1.
stage(m, -1);
if (call_1599a(m) & 0xFFFFFFFF) != 0xFFFFFFFF {
    throw "v3: want -1";
}
print("v3 ok");
