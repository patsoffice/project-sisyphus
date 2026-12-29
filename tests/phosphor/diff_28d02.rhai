// diff_28d02.rhai - ROM-vs-C differential for $28D02, the scroll
// seam save/restore reached from $28972, ported as sis_seam_stash.
//
// Usage:
//   make check-phosphor-diff_28d02 MAME_ROMS=<roms>
//
// Takes one long argument whose LOW BYTE selects the direction:
// non-zero saves the seam and marks it, zero restores what was
// saved. $28D06 reads sp@(15), which is that low byte after the
// movem has pushed eight bytes.
//
// The cursor is built from the vertical scroll word at $400000:
//
//   a0 = $A00440 + ((scroll & $FFF8) * 16)
//   a1 = a0 + $1000, wrapped
//
// so the low three bits of the scroll are dropped - the seam moves
// in whole eight-row steps - and the x16 comes from an asl.l #3
// followed by an add.l of the value to itself, which is easy to
// read as x8.
//
// Sixteen rows follow, each four words wide and 128 bytes apart:
// eight bytes are consumed by the four words and $28D76 adds the
// remaining 120.
//
// SAVING ALSO WRITES. The save branch does not merely copy the four
// words aside; it replaces them with the row index and that index
// plus 16, 32 and 48. So a save is "stash and stamp", and a restore
// puts the stash back. A port that treats the save as read-only
// leaves the seam unmarked and the board disagrees on the first
// row.
//
// Both cursors wrap INDEPENDENTLY and after each row, against
// $A01FFF with an unsigned bls, by subtracting $2000. The window is
// therefore $A00000-$A01FFF, and a1 starts already wrapped when a0
// is high enough.

import "mach" as h;

const SCROLL = 0x400000;
const BASE = 0xA00440;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Fill the whole playfield window with a known pattern so a stash
// and a stamp are both visible.
fn fill(m, v) {
    for j in 0..0x1000 {
        h::poke16(m, 0xA00000 + j * 2, v);
    }
}

fn run(m, scroll, arg) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke16(m, 0x400000, scroll);
    h::plant(m, 0x401280, 0x28D02, "28d02", 60, [arg]);
}

// The cursor the script predicts, for a given scroll.
fn cursor(scroll) {
    let a0 = 0xA00440 + (scroll & 0xFFF8) * 16;
    a0
}

// OUR CHIPS AND NOT ATARI'S. Without this the script runs the
// implicit --machine set, the genuine ROM with no entry patches, so
// every plant below would land on Atari's own $28D02 and this file
// would compare Atari with Atari. It read that way for as long as the
// entry was unported.
let m = open_lenient("marblemadness", "build/romset-mod");

// ---------------- save ----------------

fill(m, 0x5A5A);
run(m, 0, 1);
let a0 = cursor(0);
let a1 = a0 + 0x1000;
print("scroll 0: a0 $" + a0.to_hex() + " a1 $" + a1.to_hex());

// Row 0 is stamped with 0, 16, 32, 48.
want(h::rd16(m, a0 + 0), 0, "28d02 row 0 word 0 stamped");
want(h::rd16(m, a0 + 2), 16, "28d02 row 0 word 1 stamped");
want(h::rd16(m, a0 + 4), 32, "28d02 row 0 word 2 stamped");
want(h::rd16(m, a0 + 6), 48, "28d02 row 0 word 3 stamped");
vectors += 4;

// And the originals went to the shadow.
want(h::rd16(m, a1 + 0), 0x5A5A, "28d02 row 0 stashed word 0");
want(h::rd16(m, a1 + 6), 0x5A5A, "28d02 row 0 stashed word 3");
vectors += 2;

// Row 1 is 128 bytes on and stamped with 1, 17, 33, 49.
want(h::rd16(m, a0 + 128), 1, "28d02 row 1 is 128 bytes on");
want(h::rd16(m, a0 + 130), 17, "28d02 row 1 word 1");
vectors += 2;

// Row 15 is the last one.
want(h::rd16(m, a0 + 15 * 128), 15, "28d02 row 15 stamped");
want(h::rd16(m, a0 + 16 * 128), 0x5A5A, "28d02 stops after sixteen rows");
vectors += 2;

// The fifth word of a row is untouched: only four are taken.
want(h::rd16(m, a0 + 8), 0x5A5A, "28d02 takes four words a row");
vectors += 1;

// ---------------- restore ----------------

// Saving then restoring must put the original pattern back.
fill(m, 0x1234);
run(m, 0, 1);
want(h::rd16(m, a0), 0, "28d02 save stamped before the restore");
h::budget(m, 99);
h::poke32(m, 0x401280, 0x400160);
h::poke32(m, 0x401284, 0);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x28D02);
m.run_until(0, 0x400160, 60);
h::check_clean(m, "28d02 restore");
want(h::rd16(m, a0 + 0), 0x1234, "28d02 restore puts word 0 back");
want(h::rd16(m, a0 + 6), 0x1234, "28d02 restore puts word 3 back");
want(h::rd16(m, a0 + 15 * 128), 0x1234, "28d02 restore reaches row 15");
vectors += 4;

// ---------------- the scroll cursor ----------------

// The low three bits of the scroll are dropped.
fill(m, 0x7777);
run(m, 7, 1);
want(h::rd16(m, cursor(0)), 0, "28d02 a scroll of 7 lands where 0 does");
vectors += 1;

fill(m, 0x7777);
run(m, 8, 1);
want(h::rd16(m, cursor(8)), 0, "28d02 a scroll of 8 moves the cursor");
want(h::rd16(m, cursor(0)), 0x7777, "28d02 and leaves the old row alone");
vectors += 2;

// The step is 8 * 16 = 128 bytes per eight rows of scroll.
want(cursor(8) - cursor(0), 128, "28d02 the cursor step is 128");
vectors += 1;

// THE TWO CURSORS DO NOT START THE SAME WAY. $28D2E wraps a1 as
// soon as it is built, but a0 is used exactly as computed - there
// is no matching check before the first row. So a scroll high
// enough to push a0 past $A01FFF writes row 0 OUTSIDE the
// playfield, and only row 1 onward is wrapped, by the per-row check
// at $28D94.
//
// A scroll that high is past anything the game sets - a0 stays in
// range for scrolls below $200 - but the asymmetry is real and a
// port that wraps both cursors up front would disagree here.
fill(m, 0x2222);
for j in 0..0x40 {
    h::poke16(m, 0xA02400 + j * 2, 0x2222);
}
run(m, 0x200, 1);
let hi = 0xA00440 + (0x200 & 0xFFF8) * 16;
want(hi, 0xA02440, "28d02 a scroll of 200 computes a0 past the window");
want(h::rd16(m, hi), 0, "28d02 row 0 is written UNWRAPPED");
want(h::rd16(m, hi - 0x2000), 0x2222,
     "28d02 and not at the wrapped address");
want(h::rd16(m, hi + 128 - 0x2000), 1, "28d02 row 1 is wrapped");
vectors += 4;

print("diff_28d02 ok: " + vectors + " vectors");
