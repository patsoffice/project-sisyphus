// diff_12174.rhai - ROM-vs-C differential for the $12174
// playfield clear, ported as sis_tiles_clear. Fills all $800
// longs with a pattern and stains the first long of mob RAM
// above, calls the entry, then asserts every playfield long
// reads zero and the stain survives. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12174.rhai \
//     --machine marblemadness <roms>
//
// $12174 takes no arguments and answers nothing, so the
// post-state is the whole proof and the staging is the only
// question. Every long carries a value naming its own index,
// which is what makes a clear from the wrong base fail on the
// value rather than only on the count.
//
// AND THIS ONE CAN GUARD THE FAR EDGE, which diff_121a6.rhai
// cannot. Color RAM has nothing mapped either side of it, so a
// clear that RUNS LONG leaves no trace there and that script
// records the gap. The playfield is different: sis_mobram begins
// at $A02000, immediately above, so a long that runs past the
// end lands in motion-object RAM and the stain at $A02000 is
// gone. The twin's uncaught mutation is caught here.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $12174 is substituted, so the
// entry patch has to be in the image under test; without this
// line the script plants Atari's routine and compares it with
// itself.
let m = open_lenient("marblemadness", "build/romset-mod");

fn call_12174(m) {
    h::plant(m, 0x401280, 0x12174, "12174", 30, []);
}

h::arm_trap(m);

// P0: every long of the playfield, filled with a value that
// names its own index, and the first long of mob RAM stained.
for i in 0..2048 {
    h::poke32(m, 0xA00000 + i * 4, 0x5A5A0000 + i);
}
h::poke32(m, 0xA02000, 0xFEEDFACE);

call_12174(m);

for i in 0..2048 {
    let v = h::rd32(m, 0xA00000 + i * 4);
    if v != 0 {
        throw "p0: long " + i + " reads " + v + ", not zero";
    }
}
if h::rd32(m, 0xA02000) != 0xFEEDFACE {
    throw "p0: the clear ran into mob RAM, which now reads " +
        h::rd32(m, 0xA02000);
}

// P1: THE LAST LONG AND THE FIRST, named rather than swept, so a
// failure says which end moved. $A01FFC is the last long of the
// playfield and $A02000 the stain four bytes above it, which is
// the one boundary in this routine worth a line of its own.
h::poke32(m, 0xA00000, 0x11111111);
h::poke32(m, 0xA01FFC, 0x22222222);
h::poke32(m, 0xA02000, 0xFEEDFACE);
call_12174(m);
if h::rd32(m, 0xA00000) != 0 {
    throw "p1: the first long survived";
}
if h::rd32(m, 0xA01FFC) != 0 {
    throw "p1: the last long survived";
}
if h::rd32(m, 0xA02000) != 0xFEEDFACE {
    throw "p1: the long above the playfield was cleared too";
}

print("12174 ok: 2048 longs cleared, mob RAM above untouched");
