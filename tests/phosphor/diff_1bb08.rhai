// diff_1bb08.rhai - ROM-vs-C differential for the $1BB08
// X/Y publish leaf. Pokes a scratch slot, calls the entry
// with the slot argument, then asserts the shared words
// plus the quantize cells. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1bb08.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted. $1BB08 takes the slot long at (SP+4)
// past its one-register movea frame, so with a7 at the
// entry SP the slot long lives at +4. The leaf reads only
// the slot X/Y words; the quantize cells are asserted
// because the call always rewrites them.

import "mach" as h;

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;

// Call the $1BB08 entry with the slot long.
fn call_1bb08(m, slot) {
    h::plant(m, 0x400190, 0x1BB08, "1bb08", 5, [slot]);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1BB08 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// Mixed signs, slope set: mirrors the C B1 vector.
h::poke16(m, SLOT + 0x0C, 0x1234);
h::poke16(m, SLOT + 0x10, 0xFFEC);
call_1bb08(m, SLOT);
if h::rd16(m, 0x400690) != 0x1234 {
    throw "B1: want G690 1234";
}
if h::rd16(m, 0x400692) != 0xFFEC {
    throw "B1: want G692 FFEC";
}
if h::rd16(m, 0x40069E) != 0x0004 {
    throw "B1: want fx 4";
}
if h::rd16(m, 0x4006A0) != 0x0004 {
    throw "B1: want fy 4";
}
if h::rd16(m, 0x400696) != 0x0246 {
    throw "B1: want tx 246";
}
if h::rd16(m, 0x400698) != 0xFFFD {
    throw "B1: want ty FFFD";
}
if h::rd16(m, 0x4006A2) != 0x0001 {
    throw "B1: want slope 1";
}
print("B1 ok");

// Negative x, slope clear: mirrors the C B2 vector.
h::poke16(m, SLOT + 0x0C, 0xFFF7);
h::poke16(m, SLOT + 0x10, 0x0008);
call_1bb08(m, SLOT);
if h::rd16(m, 0x40069E) != 0x0007 {
    throw "B2: want fx 7";
}
if h::rd16(m, 0x4006A0) != 0x0000 {
    throw "B2: want fy 0";
}
if h::rd16(m, 0x400696) != 0xFFFE {
    throw "B2: want tx FFFE";
}
if h::rd16(m, 0x400698) != 0x0001 {
    throw "B2: want ty 1";
}
if h::rd16(m, 0x4006A2) != 0x0000 {
    throw "B2: want slope 0";
}
print("B2 ok");

// Small tie, slope set: mirrors the C B3 vector.
h::poke16(m, SLOT + 0x0C, 0x0007);
h::poke16(m, SLOT + 0x10, 0x0007);
call_1bb08(m, SLOT);
if h::rd16(m, 0x4006A2) != 0x0001 {
    throw "B3: want slope 1";
}
if h::rd16(m, 0x400696) != 0x0000 {
    throw "B3: want tx 0";
}
if h::rd16(m, 0x400698) != 0x0000 {
    throw "B3: want ty 0";
}
print("B3 ok");

print("1bb08 ok: B1, B2, B3");
