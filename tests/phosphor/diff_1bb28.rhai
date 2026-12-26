// diff_1bb28.rhai - ROM-vs-C differential for the $1BB28 record
// publish, ported as sis_pubrec. Stages a record's two position
// bytes, calls the entry, then asserts the published words and
// that the split tail ran. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1bb28.rhai \
//     --machine marblemadness <roms>
//
// The entry reads the bytes at record +4 and +5, shifts each
// left three into a word, stores them at $400690 and $400692,
// then runs $1BB50. That tail is pinned on its own by
// diff_1bb50.rhai, so this asserts the two published words and
// only that the tail ran, rather than restating its outputs.
//
// The bytes are read signed and the shift is into a word, so a
// byte of $FF publishes $FFF8 and not $07F8. P2 and P3 pin that.

import "mach" as h;

const REC = 0x400900;
const G690 = 0x400690;
const G692 = 0x400692;
const TILEX = 0x40069E;

fn check(m, label, bx, by, wx, wy) {
    for i in 0..16 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 4, bx);
    h::poke8(m, 0x400900 + 5, by);
    h::poke16(m, 0x400690, 0x5A5A);
    h::poke16(m, 0x400692, 0x5A5A);
    // A sentinel in one of the tail's outputs, so a tail that
    // never ran is visible.
    h::poke16(m, 0x40069E, 0x5A5A);

    h::plant(m, 0x401280, 0x1BB28, label, 60, [0x400900]);

    if h::rd16(m, 0x400690) != wx {
        throw label + ": $400690 want " + wx + " got " +
            h::rd16(m, 0x400690);
    }
    if h::rd16(m, 0x400692) != wy {
        throw label + ": $400692 want " + wy + " got " +
            h::rd16(m, 0x400692);
    }
    if h::rd16(m, 0x40069E) == 0x5A5A {
        throw label + ": the $1BB50 tail did not run";
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1BB28 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// P0: plain positive bytes, shifted left three.
check(m, "1bb28", 4, 6, 0x20, 0x30);
check(m, "1bb28-zero", 0, 0, 0, 0);

// P1: the largest positive byte.
check(m, "1bb28-max", 0x7F, 0x7F, 0x3F8, 0x3F8);

// P2: a negative byte publishes a negative word, because the
// byte is read signed before the shift.
check(m, "1bb28-neg", 0xFF, 0xFF, 0xFFF8, 0xFFF8);

// P3: the sign bit boundary.
check(m, "1bb28-sign", 0x80, 0x80, 0xFC00, 0xFC00);

// P4: the two bytes are independent.
check(m, "1bb28-mixed", 1, 0xFF, 8, 0xFFF8);

print("1bb28 ok: 6 vectors");
