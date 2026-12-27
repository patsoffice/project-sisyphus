// diff_1216a.rhai - pins $1216A, the absolute value on a long that
// $1CD00 measures a fall with. Calls the entry with one longword and
// asserts D0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1216a.rhai \
//     --machine marblemadness <roms>
//
// NOTHING PORTS THIS ROUTINE. src/romcall.h declares it as a reverse
// entry because $1CF54 is its only call site in the ROM and
// sis_plane_hit makes the same `jsr` Atari's code did. What this
// checks is therefore not a port but a READING: the four instructions
// at $1216A were taken from a disassembly to mean "the magnitude of
// the long at 4(SP)", and sis_plane_hit's fall test is written on
// that reading. If the reading is wrong the port is wrong with it and
// no other gate would say so, the routine being Atari's own code in
// both legs.
//
// $80000000 IS THE CASE THAT MATTERS TO THE CALLER. `neg.l` on it
// wraps to itself, there being no positive 32-bit value for it, so a
// drop of exactly that much comes back NEGATIVE and the comparison
// against $100000 fails: the marble lives. The same shape as $1B5A6
// and for the same reason, which diff_1b5a6 pins separately.
//
// D0 comes back as an unsigned 32-bit value, so the expectations are
// written in that spelling.

import "mach" as h;

fn check(m, label, v, want) {
    let got = h::plant(m, 0x401280, 0x1216A, label, 30, [v]);
    if got != want {
        throw label + ": abs(" + v + ") want " + want + " got " + got;
    }
}

h::arm_trap(m);

check(m, "1216a-neg", 0xFFFFFFFB, 5);
check(m, "1216a-pos", 5, 5);
check(m, "1216a-zero", 0, 0);
// The threshold the fall is measured against, from either side.
check(m, "1216a-drop", 0xFFE00000, 0x00200000);
check(m, "1216a-rise", 0x00200000, 0x00200000);
// And the wrap, which leaves a long the caller then reads as negative.
check(m, "1216a-wrap", 0x80000000, 0x80000000);

print("1216a ok: 6 vectors, including the $80000000 wrap");
