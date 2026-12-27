// diff_28580.rhai - ROM-vs-C differential for the $28580 text
// descriptor setup, ported as sis_text_init. Stains the four
// descriptors, the blitter workspace and the alpha layer, calls
// the entry, then asserts the four pointers and the two clears.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28580.rhai \
//     --machine marblemadness <roms>
//
// $28580 takes no arguments and answers nothing. It is one BIOS
// call and four stores, and the four stores are the easy half:
// the stain makes each pointer's arrival visible and a wrong
// pairing fails on the value rather than on a zero.
//
// THE BIOS CALL IS THE HALF WORTH PINNING, and the witness is
// THAT IT HAPPENED rather than what it did. $14E lands at $31D0,
// which is Atari's code on both sides of this comparison and
// cannot differ; a port that wrote the four pointers and skipped
// the call, though, would satisfy every assertion about the
// descriptors. So the clears are read as a signature: the alpha
// layer at $A03000 and two of the workspace words $31D0 zeroes.
//
// IT IS NOT A BLANKET CLEAR AND THIS SCRIPT ONCE ASSUMED IT WAS.
// $31D0 zeroes five named words, four longs from $401F04 and
// four bytes from $401F1C, which leaves $401F14 to $401F1B and
// $401F20 to $401F39 ALONE - the first version swept $401F00 to
// $401F42 and failed on $401F14 reading its own stain. Those
// untouched ranges are now the other half of the check: they
// must STILL be stained, which is what says the port added no
// clear of its own.
//
// AND THE ORDER MATTERS, which is why both halves are checked
// together: the clear runs FIRST and the pointers go into a
// workspace that has just been zeroed. A port that called $14E
// last would leave the four pointers intact here - they are
// outside both cleared regions - so the order is not what this
// script pins. Said rather than implied.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $28580 is substituted, so the
// entry patch has to be in the image under test.
let m = open_lenient("marblemadness", "build/romset-mod");

// The four descriptor addresses and the buffer each must end up
// pointing at, read off $28586 to $285A4.
const PAIRS = [[0x400410, 0x4006AC], [0x40041C, 0x4006D0],
               [0x400428, 0x4006E2], [0x400434, 0x4006F4]];

fn stage(m) {
    m.reset();
    // A stain in every descriptor's text pointer, distinct per
    // descriptor so a crossed pairing names itself.
    h::poke32(m, 0x400412, 0xDEAD0000);
    h::poke32(m, 0x40041E, 0xDEAD0001);
    h::poke32(m, 0x40042A, 0xDEAD0002);
    h::poke32(m, 0x400436, 0xDEAD0003);
    // The whole workspace, so that both what $31D0 clears and what
    // it leaves can be read back off one stain.
    for i in 0..0x24 {
        h::poke16(m, 0x401F00 + i * 2, 0xEEEE);
    }
    // The alpha layer, sampled rather than filled - 3840 words a
    // vector is slower than this script needs to be - plus the
    // word above its end.
    for i in 0..32 {
        h::poke16(m, 0xA03000 + i * 0x7A, 0xEEEE);
    }
    h::poke16(m, 0xA03000 + 0xF00 - 2, 0xEEEE);
    h::poke16(m, 0xA03F00, 0x5A5A);
    h::arm_trap(m);
}

h::arm_trap(m);

stage(m);
h::plant(m, 0x401280, 0x28580, "28580", 60, []);

for p in PAIRS {
    let got = h::rd32(m, p[0] + 2);
    if got != p[1] {
        throw "descriptor " + p[0] + " points at " + got + ", not " +
            p[1];
    }
}

// The workspace words $31D0 zeroes: two of the five, enough to
// say the call ran.
for a in [0x401F00, 0x401F3A] {
    if h::rd16(m, a) != 0 {
        throw "workspace word " + a + " survived the call, reading " +
            h::rd16(m, a) + ", so $14E was not entered";
    }
}
// And the words it does NOT touch, which must still be stained.
for a in [0x401F14, 0x401F18, 0x401F20, 0x401F30, 0x401F38] {
    if h::rd16(m, a) != 0xEEEE {
        throw "workspace word " + a + " was cleared, and $31D0 does " +
            "not touch it";
    }
}

// The alpha layer at the sampled points.
for i in 0..32 {
    if h::rd16(m, 0xA03000 + i * 0x7A) != 0 {
        throw "alpha word at " + (0xA03000 + i * 0x7A) +
            " survived the call";
    }
}
if h::rd16(m, 0xA03000 + 0xF00 - 2) != 0 {
    throw "the last alpha word survived the call";
}
if h::rd16(m, 0xA03F00) != 0x5A5A {
    throw "the alpha clear ran past $A03EFE";
}

h::check_clean(m, "28580");
print("28580 ok: four pointers paired, the alpha layer cleared, " +
      "and five workspace words left alone");
