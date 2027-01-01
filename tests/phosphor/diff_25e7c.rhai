// diff_25e7c.rhai - ROM-vs-C differential for the $25E7C
// velocity fold. Pokes fixtures into work RAM, calls the
// entry with the slot and mode arguments, then asserts
// the folded slot velocities. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_25e7c.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and the
// leaf touches only its fixture, the stack, and the
// ROM-resident $1EEF8 curve table. $25E7C takes the slot
// long at (SP+4) and the mode low byte at (SP+11) once
// the entry movem has shifted SP; the harness lays
// trap/slot/mode longs so both land.
//
// NOTE (coverage): mode 0 folds the pair through the
// curve, mode 2 blends the quadrupled curve value, mode
// 4 adds the quarter curve, and the large-velocity case
// overflows the divu quotient, which the 68010 leaves in
// the destination: the low word of the dividend. Mode 3
// is the only one that treats the two axes DIFFERENTLY,
// taking the curve value off x five times and off y once,
// so g4 asks the board for a pair that disagrees and g5
// for one where x bottoms out at zero while y does not.
// g6 carries negative velocities past the long negate and
// the signed muls, and g7 is fast enough to reach the word
// truncation in the magnitude. The
// script first pins the live $1EEF8 words against the
// table the C suite pokes; the expectations below only
// hold for that table. Word 17 is a live 1 (never read:
// u1 tops out at 15), and the fixtures carry it too.

import "mach" as h;

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;

// Call the $25E7C entry with the slot long and mode.
fn call_25e7c(m, slot, mode) {
    h::plant(m, 0x400190, 0x25E7C, "25e7c", 30, [slot, mode]);
}

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// Pin the live $1EEF8 curve words first.
let want = [512, 1024, 1792, 3072, 4096, 8192, 12288, 16384, 20480, 20480, 20480, 20480, 20480, 20480, 20480, 20480, 20480, 1];
for i in 0..18 {
    if h::rd16(m, m.address(0, "sis_drag") + i * 2) != want[i] {
        throw "eef8: word " + i + " mismatch";
    }
}
print("eef8 ok");

// Mode 0 folds the pair through the curve.
h::poke32(m, SLOT, 0x00010000);
h::poke32(m, SLOT + 4, 0x00004000);
call_25e7c(m, SLOT, 0);
if h::rd32(m, SLOT) != 0x0000F904 {
    throw "g0: want +0 F904";
}
if h::rd32(m, SLOT + 4) != 0x00003E41 {
    throw "g0: want +4 3E41";
}
print("g0 ok");

// Mode 2 with a small curve value.
h::poke32(m, SLOT, 0x00010000);
h::poke32(m, SLOT + 4, 0);
call_25e7c(m, SLOT, 2);
if h::rd32(m, SLOT) != 0x0000E400 {
    throw "g1: want +0 E400";
}
if h::rd32(m, SLOT + 4) != 0 {
    throw "g1: want +4 0";
}
print("g1 ok");

// Mode 4 adds the quarter curve.
h::poke32(m, SLOT, 0x00000100);
h::poke32(m, SLOT + 4, 0x00000100);
call_25e7c(m, SLOT, 4);
if h::rd32(m, SLOT) != 0x000001E0 {
    throw "g2: want +0 1E0";
}
if h::rd32(m, SLOT + 4) != 0x000001E0 {
    throw "g2: want +4 1E0";
}
print("g2 ok");

// Large velocity overflows the quotient: the hardware
// keeps the dividend low word, folding back to the
// entry value here.
h::poke32(m, SLOT, 0x01010000);
h::poke32(m, SLOT + 4, 0);
call_25e7c(m, SLOT, 0);
if h::rd32(m, SLOT) != 0x00010000 {
    throw "g3: want +0 10000";
}
if h::rd32(m, SLOT + 4) != 0 {
    throw "g3: want +4 0";
}
print("g3 ok");

// Mode 3 is the asymmetric one: x loses the curve value
// five times, y once, so the two answers differ. Nothing
// above reaches this arm.
h::poke32(m, SLOT, 0x00010000);
h::poke32(m, SLOT + 4, 0x00010000);
call_25e7c(m, SLOT, 3);
if h::rd32(m, SLOT) != 0x0000D8E8 {
    throw "g4: want +0 D8E8, got " + h::rd32(m, SLOT);
}
if h::rd32(m, SLOT + 4) != 0x0000F82C {
    throw "g4: want +4 F82C, got " + h::rd32(m, SLOT + 4);
}
print("g4 ok");

// Mode 3 at a speed where FIVE curve values exceed the
// magnitude and one does not: x clamps to a zero factor
// and stops dead while y keeps moving. One arm of the
// pair taking its clamp and the other not is what no
// other vector does, and it took a magnitude of $760 to
// reach: the pair above is eight times too fast for it.
h::poke32(m, SLOT, 0x00000100);
h::poke32(m, SLOT + 4, 0x00000700);
call_25e7c(m, SLOT, 3);
if h::rd32(m, SLOT) != 0 {
    throw "g5: want +0 0, got " + h::rd32(m, SLOT);
}
if h::rd32(m, SLOT + 4) != 0x0000055F {
    throw "g5: want +4 55F, got " + h::rd32(m, SLOT + 4);
}
print("g5 ok");

// Negative velocities, which reach the long negate at
// $25E8C on the way in and the signed muls at $25FA8 on
// the way out. Mode 2, and the pair is g1's velocity with
// the sign flipped: the answer is g1's negated, so a
// magnitude taken without the negate would report g1's
// own positive result here.
h::poke32(m, SLOT, 0 - 0x00010000);
h::poke32(m, SLOT + 4, 0);
call_25e7c(m, SLOT, 2);
if h::rd32(m, SLOT) != 0xFFFF1C00 {
    throw "g6: want +0 FFFF1C00, got " + h::rd32(m, SLOT);
}
if h::rd32(m, SLOT + 4) != 0 {
    throw "g6: want +4 0, got " + h::rd32(m, SLOT + 4);
}
print("g6 ok");

// AND THE WIDTH VECTOR. $25EA6 truncates the smaller axis
// to a WORD after shifting it right three, before the
// multiply by three, so at $80000 the shift gives $10000
// and the word of that is ZERO: the smaller axis
// contributes nothing at all and the magnitude is the
// larger axis alone.
//
// THE VELOCITY HAD TO BE EXACTLY THIS. A long multiply
// here makes the magnitude $B0000 instead of $80000,
// which lands in curve band 6 rather than band 0 and
// answers $7DD00 against $7FE00. This vector was $400000
// first, where the same break passed: the magnitude goes
// to $580000, the band stays 0 because the mask takes four
// bits, and the factor is a RATIO of magnitudes that comes
// out the same $3FFE either way. A width break is only
// visible where it moves the band.
h::poke32(m, SLOT, 0x00080000);
h::poke32(m, SLOT + 4, 0x00080000);
call_25e7c(m, SLOT, 0);
if h::rd32(m, SLOT) != 0x0007FE00 {
    throw "g7: want +0 7FE00, got " + h::rd32(m, SLOT);
}
if h::rd32(m, SLOT + 4) != 0x0007FE00 {
    throw "g7: want +4 7FE00, got " + h::rd32(m, SLOT + 4);
}
print("g7 ok");

print("diff_25e7c ok: the curve words and 8 vectors (four modes, the");
print("divu overflow, mode 3's clamp, a negative pair and the width)");
