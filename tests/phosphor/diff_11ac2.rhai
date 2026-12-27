// diff_11ac2.rhai - ROM-vs-C differential for the $11AC2
// word-table copy. Pokes garbage over the destination,
// calls the entry, then asserts all 66 words match the
// live ROM source and the guard words survived. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_11ac2.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS build/romset-mod ITSELF rather than taking the
// machine --machine binds, which is the stock set. While
// this row was dormant it ran on that stock machine, so
// every word below compared Atari's $11AC2 with itself and
// would have passed whatever a port did. No boot is needed
// or wanted: reset RAM is the clean slate and the case
// re-pokes every fixture byte. $11AC2 takes no arguments.
// The ROM source at $1D370 is read live, never staged, so
// the script pins the copy against whatever the ROM holds -
// which is also what makes a port that copies from the
// WRONG address fail here rather than agree.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// Call the $11AC2 entry.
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
