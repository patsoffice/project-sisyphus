// diff_12d6e.rhai - ROM-vs-C differential for the $12D6E
// first-free record scan. Pokes the +0x18 status bytes of
// the 25 live records, lays a trap return, sets pc to the
// entry, runs until the trap, then asserts D0 holds the
// first clear record or -1. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12d6e.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes all 25 status
// bytes, so every case is deterministic whatever the
// reset state holds. The stack sits at $401280 (the entry
// saves D2 on it); the trap cell holds $4AFC and
// run_until stops before executing it. $12D6E takes no
// arguments and returns the record address in D0, or -1
// when none is clear. The -1 assert masks to the low
// long so it holds however the engine signs D0. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai.

import "mach" as h;

// Poke the +0x18 bytes of all 25 records, clearing only
// the keep-th. Literals repeat the top consts: fn bodies
// cannot see script-level consts.
fn stage(m, keep) {
    for k in 0..25 {
        let rec = h::rd32(m, 0x1F016 + k * 4);
        if k == keep {
            h::poke8(m, rec + 0x18, 0);
        } else {
            h::poke8(m, rec + 0x18, 1);
        }
    }
}

// Call the $12D6E entry, returning D0.
fn call_12d6e(m) {
    h::plant(m, 0x401280, 0x12D6E, "12d6e", 30, [])
}

h::arm_trap(m);

// F0: first record clear wins.
stage(m, 0);
if call_12d6e(m) != h::rd32(m, 0x1F016) {
    throw "f0: want entry 0";
}
print("f0 ok");

// F1: no clear record returns -1.
stage(m, -1);
if (call_12d6e(m) & 0xFFFFFFFF) != 0xFFFFFFFF {
    throw "f1: want -1";
}
print("f1 ok");

// F2: a later clear record wins by position.
stage(m, 2);
if call_12d6e(m) != h::rd32(m, 0x1F016 + 2 * 4) {
    throw "f2: want entry 2";
}
print("f2 ok");
