// diff_28f28.rhai - ROM-vs-C differential for the $28F28
// space-scan terminator. Stages a scratch string in work
// RAM, calls the entry with the string pointer and the
// limit long, then asserts the termination. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28f28.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the whole string
// plus the sentinel it reads. The callers push the limit
// and the pointer as longs, so the fixture pokes both
// longs above the return cell. The scratch string sits at
// $400800 and the stack at $401280. $28F28 takes the
// pointer and the limit.

import "mach" as h;

// Call the $28F28 entry with the pointer and limit longs.
fn call_28f28(m, str, n) {
    h::plant(m, 0x401280, 0x28F28, "28f28", 300, [str, n]);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $28F28 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// S0: the space at 2 terminates with n=8.
m.write_bytes(0, 0x400800, [0x41, 0x42, 0x20, 0x43, 0x44, 0x45, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x5A]);
call_28f28(m, 0x400800, 8);
if m.read(0, 0x400802) != 0 {
    throw "s0: want space terminated";
}
if m.read(0, 0x400800) != 0x41 {
    throw "s0: want head kept";
}
if m.read(0, 0x400803) != 0x43 {
    throw "s0: want tail kept";
}
if m.read(0, 0x40080C) != 0x5A {
    throw "s0: want sentinel kept";
}
print("s0 ok");

// S1: no space in the window leaves the string alone.
m.write_bytes(0, 0x400800, [0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x5A]);
call_28f28(m, 0x400800, 8);
if m.read(0, 0x400800) != 0x41 {
    throw "s1: want head kept";
}
if m.read(0, 0x400807) != 0x48 {
    throw "s1: want window edge kept";
}
if m.read(0, 0x40080C) != 0x5A {
    throw "s1: want sentinel kept";
}
print("s1 ok");

// S2: n=0 keeps even a leading space.
m.write_bytes(0, 0x400800, [0x20, 0x42, 0x43, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x5A]);
call_28f28(m, 0x400800, 0);
if m.read(0, 0x400800) != 0x20 {
    throw "s2: want space kept";
}
if m.read(0, 0x400801) != 0x42 {
    throw "s2: want next kept";
}
if m.read(0, 0x40080C) != 0x5A {
    throw "s2: want sentinel kept";
}
print("s2 ok");

// S3: the space exactly at n stays.
m.write_bytes(0, 0x400800, [0x41, 0x42, 0x43, 0x20, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x5A]);
call_28f28(m, 0x400800, 3);
if m.read(0, 0x400803) != 0x20 {
    throw "s3: want space kept";
}
if m.read(0, 0x400802) != 0x43 {
    throw "s3: want prev kept";
}
if m.read(0, 0x40080C) != 0x5A {
    throw "s3: want sentinel kept";
}
print("s3 ok");
