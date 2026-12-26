// diff_1bb50.rhai - ROM-vs-C differential for the $1BB50
// publish split. Reads the shared point words $400690 and
// $400692, writes the tile words $40069E/$4006A0, the
// averaged words $400696/$400698, and the compare byte
// $4006A2. Takes no arguments. Stages the two input
// words, calls the entry, then asserts the five outputs.
// Throws on mismatch.
//
// The full routine is 18 instructions with no other
// reads: the shift is arithmetic, matching the C port.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1bb50.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the two input
// words the routine reads.

import "mach" as h;

// Call the $1BB50 entry. No arguments: the stack holds
// only the trap return.
fn call_1bb50(m) {
    h::plant(m, 0x401280, 0x1BB50, "1bb50", 300, []);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1BB50 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// P0: positive words take the low three bits, the
// averages shift down three, and the compare keeps 1.
h::poke16(m, 0x400690, 0x24);
h::poke16(m, 0x400692, 0x2C);
call_1bb50(m);
if h::rd16(m, 0x40069E) != 4 {
    throw "p0: want tile x";
}
if h::rd16(m, 0x4006A0) != 4 {
    throw "p0: want tile y";
}
if h::rd16(m, 0x400696) != 4 {
    throw "p0: want avg x";
}
if h::rd16(m, 0x400698) != 5 {
    throw "p0: want avg y";
}
if h::rd16(m, 0x4006A2) != 1 {
    throw "p0: want compare set";
}
print("p0 ok");

// P1: a negative word sign-extends through the shift
// and clears the compare when the tile pair inverts.
h::poke16(m, 0x400690, 0xFFF4);
h::poke16(m, 0x400692, 0x0002);
call_1bb50(m);
if h::rd16(m, 0x40069E) != 4 {
    throw "p1: want tile x";
}
if h::rd16(m, 0x4006A0) != 2 {
    throw "p1: want tile y";
}
if h::rd16(m, 0x400696) != 0xFFFE {
    throw "p1: want avg x";
}
if h::rd16(m, 0x400698) != 0 {
    throw "p1: want avg y";
}
if h::rd16(m, 0x4006A2) != 0 {
    throw "p1: want compare clear";
}
print("p1 ok");
