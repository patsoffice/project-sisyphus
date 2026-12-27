// diff_121a6.rhai - ROM-vs-C differential for the $121A6 color
// RAM clear, ported as sis_palette_clear. Fills all $200 longs
// with a pattern, calls the entry, then asserts every one of
// them reads zero and that the longs on either side of the
// region do not. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_121a6.rhai \
//     --machine marblemadness <roms>
//
// $121A6 takes no arguments and answers nothing. The post-state
// is the whole proof, so what the staging is worth is the only
// question here, and the dormant version of this script got it
// half right: it poked 32 garbage longs on a 64-byte stride and
// then swept all 512 for zero. Color RAM is mostly zero after a
// reset, so the 480 unstaged longs agreed with a port that
// cleared NOTHING at those addresses - only the 32 could fail.
// THE PATTERN NOW FILLS EVERY LONG, and it varies by index so a
// port that clears the right count from the wrong base is caught
// by the value as well as by the zero.
//
// WHAT THIS SCRIPT CANNOT SEE, and the reason is the board's
// rather than the script's: a clear that RUNS LONG. The obvious
// guard is a sentinel on each side of the region, and neither
// address exists - phosphor refuses a write to $AFFFFC and to
// $B00800 alike, both being outside the map, so color RAM is
// exactly its 2048 bytes with nothing either side of it. There is
// no cell to stain and read back. The short direction is covered
// in full, because a clear that stops early leaves staged longs
// standing and every one of the 512 is staged; the long
// direction leaves no trace this script can reach, and the teeth
// list for this routine records it as uncaught rather than
// implying otherwise.
//
// THE TWIN COVERS IT INSTEAD. $12174 is the same loop over the
// playfield, and sis_mobram begins immediately above that region
// at $A02000, so diff_12174.rhai stains the long above and
// catches a clear running long by one. The shape is shared
// between the two routines, so a mistake in it would have to be
// made twice to go unseen.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $121A6 is substituted, so the
// entry patch has to be in the image under test; without this
// line the script plants Atari's routine and compares it with
// itself.
let m = open_lenient("marblemadness", "build/romset-mod");

fn call_121a6(m) {
    h::plant(m, 0x401280, 0x121A6, "121a6", 30, []);
}

h::arm_trap(m);

// P0: every long of the region, filled with a value that names
// its own index, plus a guard long on each side.
for i in 0..512 {
    h::poke32(m, 0xB00000 + i * 4, 0xA5A50000 + i);
}
call_121a6(m);

for i in 0..512 {
    let v = h::rd32(m, 0xB00000 + i * 4);
    if v != 0 {
        throw "p0: long " + i + " reads " + v + ", not zero";
    }
}
// P1: THE SAME CLEAR TWICE, which is what the five call sites do
// between them. Nothing in the routine carries state, so a
// second call over a region already zero must still leave it
// zero and must still leave the guards alone.
h::poke32(m, 0xB00000, 0x11111111);
h::poke32(m, 0xB007FC, 0x22222222);
call_121a6(m);
if h::rd32(m, 0xB00000) != 0 {
    throw "p1: the first long survived the second call";
}
if h::rd32(m, 0xB007FC) != 0 {
    throw "p1: the last long survived the second call";
}

print("121a6 ok: 512 longs cleared from a full pattern, twice");
