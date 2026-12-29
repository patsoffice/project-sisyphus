// diff_1605c.rhai - ROM-vs-C differential for the $1605C mode
// dispatch, ported as sis_modeset. Stages a slot's mode byte and
// record pointers, calls the entry, then asserts whether the
// +0x6E pointer advanced. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1605c.rhai \
//     --machine marblemadness <roms>
//
// The entry acts on three mode values and ignores every other:
// $20 advances the record by index 0, $22 advances it by the
// waypoint pick, and anything else leaves the slot alone. The
// advance itself is $160AE, pinned by diff_160ae.rhai.
//
// Scope: the $20 arm and the ignored modes. The $22 arm runs
// $15C46 first, which walks four waypoint records through the
// $1EFF6 pointer table, so it belongs with that routine's own
// differential rather than here.
//
// WHAT COVERS THE $22 ARM MEANWHILE is oracle_effects, and that
// is measured rather than assumed: dropping the arm entirely, and
// swapping the two arms' indices, both leave every vector in this
// file GREEN and both are caught by the oracle's 20 probes. So
// the two instruments divide this routine between them, and
// neither alone is enough.
//
// The gaps in the dispatch are the point. $1F is below the
// range, $21 falls between the two live values, and $23 is above
// $22, so all three leave +0x6E untouched. That is what says
// this is two equality-ish tests and not a range.

// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and every
// vector below passes with sis_mode_dispatch deleted.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

const SLOT = 0x400900;
const REC = 0x400A00;
const BASE = 0x400200;

fn check(m, label, mode, moved) {
    for i in 0..0x80 {
        h::poke8(m, 0x400900 + i, 0);
    }
    for i in 0..0x20 {
        h::poke8(m, 0x400A00 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1A, mode);
    h::poke32(m, 0x400900 + 0x72, 0x400200);
    h::poke32(m, 0x400900 + 0x6E, 0x400A00);
    // The byte index 0 reaches, so an advance is visible.
    h::poke8(m, 0x400A00 + 2, 12);

    h::plant(m, 0x401280, 0x1605C, label, 60, [0x400900, 0x1EFF6]);

    let got = h::rd32(m, 0x400900 + 0x6E);
    let want = if moved { 0x400200 + 72 } else { 0x400A00 };
    if got != want {
        throw label + ": +0x6E want " + want + " got " + got;
    }
}

h::arm_trap(m);

// M0: mode $20 advances by index 0.
check(m, "1605c-20", 0x20, true);

// M1: the gaps. $1F is below, $21 is between, $23 is above.
check(m, "1605c-1f", 0x1F, false);
check(m, "1605c-21", 0x21, false);
check(m, "1605c-23", 0x23, false);

// M2: well outside, either side.
check(m, "1605c-zero", 0, false);
check(m, "1605c-7f", 0x7F, false);

// M3: the mode is signed, so a high byte is negative and below
// the range rather than above it.
check(m, "1605c-neg", 0xFF, false);
check(m, "1605c-80", 0x80, false);

print("1605c ok: the $20 arm and the gaps, 8 vectors");
