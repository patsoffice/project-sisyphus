// diff_11ac2.rhai - ROM-vs-C differential for the $11AC2
// word-table copy. Pokes garbage over the destination,
// lays a trap return, sets pc to the entry, runs until
// the trap, then asserts all 66 words match the live ROM
// source and the guard words survived. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_11ac2.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and the
// case re-pokes every fixture byte. The stack sits at
// $401280 where CPU pushes round-trip; the trap cell
// holds $4AFC and run_until stops before executing it.
// $11AC2 takes no arguments. The ROM source at $1D370 is
// read live, never staged, so the script pins the copy
// against whatever the ROM holds.

import "mach" as h;

// Call the $11AC2 entry. Literals repeat the top consts:
// fn bodies cannot see script-level consts.
fn call_11ac2(m) {
    h::plant(m, 0x401280, 0x11AC2, "11ac2", 30, []);
}

h::arm_trap(m);

// W0: 66-word copy with garbage staged over the target.
for i in 0..66 {
    h::poke16(m, 0x40076E + i * 2, 0xA5A5);
}
h::poke16(m, 0x40076C, 0x5A5A);
h::poke16(m, 0x4007F2, 0x5A5A);
call_11ac2(m);
for i in 0..66 {
    if h::rd16(m, 0x40076E + i * 2) != h::rd16(m, 0x1D370 + i * 2) {
        throw "w0: word " + i;
    }
}
if h::rd16(m, 0x40076C) != 0x5A5A {
    throw "w0: lo-guard";
}
if h::rd16(m, 0x4007F2) != 0x5A5A {
    throw "w0: hi-guard";
}
print("w0 ok");
