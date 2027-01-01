// diff_194ba.rhai - ROM-vs-C differential for the $194BA facing
// dispatch, ported as sis_facing. Stages a slot's mode and
// subtype bytes, calls the entry, then asserts the +0x1C script
// pointer. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_194ba.rhai \
//     --machine marblemadness <roms>
//
// Scope: the mode-2 arm, which is the one that acts on its own.
// Modes 0 and 1 hand off to $1960E or $1973C and then $1953E,
// each with its own differential, so asserting them here would
// assert those instead.
//
// Mode 2 picks one of three ROM script addresses by the subtype
// byte at +0x25: 7 gives $21F8A, 8 gives $21A62, anything else
// $21EFE. The entry stores the address itself, not a word read
// through it.
//
// The mode byte is signed, so a negative mode returns at once:
// $194BE tests it with BMI before anything else. F3 and F4 pin
// that, and that modes past 2 fall through untouched, which is
// what says the dispatch is a chain of equality tests rather
// than a range.

import "mach" as h;

const SLOT = 0x400900;
const SENT = 0x5A5A5A5A;

fn check(m, label, mode, sub, want) {
    for i in 0..0x40 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1A, mode);
    h::poke8(m, 0x400900 + 0x25, sub);
    h::poke32(m, 0x400900 + 0x1C, 0x5A5A5A5A);
    h::plant(m, 0x401280, 0x194BA, label, 60, [0x400900]);
    let got = h::rd32(m, 0x400900 + 0x1C);
    if got != want {
        throw label + ": +0x1C want " + want + " got " + got;
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $194BA is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE THREE LISTS THIS ROUTINE PLANTS ARE OURS. They were Atari's
// $21F8A, $21A62 and $21EFE; the cells are carried as C arrays now, so
// the value the routine writes is our address and the ELF is what knows
// it.
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// F0 to F2: the three mode-2 subtypes.
check(m, "194ba-sub7", 2, 7, m.address(0, "sis_mini_anim7"));
check(m, "194ba-sub8", 2, 8, m.address(0, "sis_mini_anim8"));
check(m, "194ba-other", 2, 0, m.address(0, "sis_mini_anim9"));
check(m, "194ba-sub9", 2, 9, m.address(0, "sis_mini_anim9"));

// F3: a negative mode returns before touching anything.
check(m, "194ba-neg", 0xFF, 7, 0x5A5A5A5A);
check(m, "194ba-neg80", 0x80, 7, 0x5A5A5A5A);

// F4: a mode past 2 falls through untouched.
check(m, "194ba-mode3", 3, 7, 0x5A5A5A5A);
check(m, "194ba-mode7f", 0x7F, 7, 0x5A5A5A5A);

// F5: the subtype is signed too, so $FF is not 7 or 8.
check(m, "194ba-subneg", 2, 0xFF, m.address(0, "sis_mini_anim9"));

print("194ba ok: the mode-2 arm, 9 vectors");
