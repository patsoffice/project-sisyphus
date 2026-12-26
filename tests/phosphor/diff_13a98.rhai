// diff_13a98.rhai - ROM-vs-C differential for the $13A98
// bounded RNG. Stages a seed at $4003A6, calls the entry
// with the bound long, then asserts the stepped state
// word. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13a98.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the seed and the
// bound it reads. Only the state stepping is pinned here;
// the result returns in D0, which scripts cannot read,
// and the dest words of every other differential cover no
// such register. The stepping agrees with the port on all
// four cases; the two documented rand.h corners (zero
// bound return, signed reduction) stay out of reach.

import "mach" as h;

// Call the $13A98 entry with the bound long.
fn call_13a98(m, bound) {
    h::plant(m, 0x401280, 0x13A98, "13a98", 300, [bound]);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $13A98 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// R0: bound 2 steps the seed to 0x48D1.
h::poke16(m, 0x4003A6, 0x1234);
call_13a98(m, 2);
if h::rd16(m, 0x4003A6) != 0x48D1 {
    throw "r0: want stepped state";
}
print("r0 ok");

// R1: bound 4 steps the seed to 0x91A2.
h::poke16(m, 0x4003A6, 0x1234);
call_13a98(m, 4);
if h::rd16(m, 0x4003A6) != 0x91A2 {
    throw "r1: want stepped state";
}
print("r1 ok");

// R2: bound 0x20 steps the seed to 0x8D13.
h::poke16(m, 0x4003A6, 0x1234);
call_13a98(m, 0x20);
if h::rd16(m, 0x4003A6) != 0x8D13 {
    throw "r2: want stepped state";
}
print("r2 ok");

// R3: bound 0 steps the seed once to 0x2468.
h::poke16(m, 0x4003A6, 0x1234);
call_13a98(m, 0);
if h::rd16(m, 0x4003A6) != 0x2468 {
    throw "r3: want stepped state";
}
print("r3 ok");
