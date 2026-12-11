// diff_199d6.rhai - ROM-vs-C differential for the $199D6
// publish pack. Stages a scratch record and the h97e
// word, lays a trap return plus the record pointer, sets
// pc to the entry, runs until the trap, then asserts the
// published words and the packed scroll long. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_199d6.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every byte and
// word the routine reads. $199D6 takes the record
// pointer; the publish cells and h97e are fixed work-RAM
// addresses the routine addresses directly. The stack
// sits at $401280; the trap cell holds $4AFC and
// run_until stops before executing it. A fault mid-call
// throws out of run_until, and the exceptions assert
// below follows sight_1800f.rhai.

import "mach" as h;

// Call the $199D6 entry with the record pointer.
fn call_199d6(m, rec) {
    h::plant(m, 0x401280, 0x199D6, "199d6", 300, [rec]);
}

h::arm_trap(m);

// P0: small positive point packs through.
h::poke16(m, 0x400800 + 0x0C, 0x0100);
h::poke16(m, 0x400800 + 0x10, 0x0200);
h::poke16(m, 0x400800 + 0x14, 0x0010);
h::poke16(m, 0x40097E, 0x0000);
call_199d6(m, 0x400800);
if h::rd16(m, 0x400690) != 0x0100 {
    throw "p0: want gx published";
}
if h::rd16(m, 0x400692) != 0x0200 {
    throw "p0: want gy published";
}
if h::rd32(m, 0x400800 + 0x20) != 0x0188FEE4 {
    throw "p0: want scroll packed";
}
print("p0 ok");

// P1: negative point exercises the sign extension.
h::poke16(m, 0x400800 + 0x0C, 0xFFF0);
h::poke16(m, 0x400800 + 0x10, 0x0008);
h::poke16(m, 0x400800 + 0x14, 0xFF00);
h::poke16(m, 0x40097E, 0x0010);
call_199d6(m, 0x400800);
if h::rd16(m, 0x400690) != 0xFFF0 {
    throw "p1: want gx published";
}
if h::rd16(m, 0x400692) != 0x0008 {
    throw "p1: want gy published";
}
if h::rd32(m, 0x400800 + 0x20) != 0x00A0FF68 {
    throw "p1: want scroll packed";
}
print("p1 ok");

// P2: large point wraps the low word.
h::poke16(m, 0x400800 + 0x0C, 0x1000);
h::poke16(m, 0x400800 + 0x10, 0x0000);
h::poke16(m, 0x400800 + 0x14, 0x0000);
h::poke16(m, 0x40097E, 0x0000);
call_199d6(m, 0x400800);
if h::rd16(m, 0x400690) != 0x1000 {
    throw "p2: want gx published";
}
if h::rd16(m, 0x400692) != 0x0000 {
    throw "p2: want gy published";
}
if h::rd32(m, 0x400800 + 0x20) != 0xF088F854 {
    throw "p2: want scroll packed";
}
print("p2 ok");
