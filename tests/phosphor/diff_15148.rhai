// diff_15148.rhai - ROM-vs-C differential for $15148, the foe
// state machine, ported as sis_foestep. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15148.rhai \
//     --machine marblemadness <roms>
//
// SEVEN ARMS THROUGH A JUMP TABLE. The mode byte at +0x1A is
// sign-extended and rejected outside 0..6, then indexes a word
// table at $15188. Modes 0 and 3 share one body and modes 5 and
// 6 share another, which the table says outright:
//
//     0 -> $15196   1 -> $15316   2 -> $1527C   3 -> $15196
//     4 -> $15306   5 -> $153EA   6 -> $153EA
//
// J0 and J1 pin the two rejections, and every arm has at least
// one case below. $15460 is held in A3 across the whole routine
// and called from six places, so "ran the stepper" is the one
// thing nearly every arm has in common.
//
// ARM 0 AND 3 WALK THE WAYPOINT LIST in two steps that look
// alike and are not. The first compares the foe's tile position
// against the list HEAD at +0x4E and, on a hit, resets the whole
// sequence; the second compares against the CURRENT entry at
// +0x4A and only advances. Both advance by the same rule, the
// signed link byte at +2 scaled by 4 from the head, and both
// clear a mode of 3 to 0 on the way. J3 to J6 separate them.
//
// ARM 1 SCORES LIKE $15670 BUT SIGNED. Deltas shift right 12 and
// score max + 3*(min>>3), but the compare and the shift are both
// signed here where $15670's are unsigned, and the bands differ:
// under $70 catches the player, $70 to $BF sets a velocity from
// a divide, and $C0 or more just takes mode 6. An axis over $100
// skips the scoring entirely. J7 to J10 take all four.
//
// THE TARGET COMES FROM ROM. +0x56 indexes a long table at
// $1EFF6 holding $400018, $4000FA, $4009A4 and $400A20, so the
// cases that chase use index 0 and stage $400018 directly.
//
// No boot is needed or wanted: every cell read is poked first.

import "mach" as h;

const FOE = 0x401302;    // the foe slot under test
const WAY = 0x401E00;    // its waypoint list
const TGT = 0x400018;    // $1EFF6[0], the chased player slot

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// A foe slot with nothing set but the fields every arm reads.
// Position is the origin, so a waypoint of 0,0 is a hit.
// $400396 is pinned to 0 throughout: arm 0 ends in $15670, and
// with a count of 0 that returns at once, so these cases see
// arm 0's own stores rather than the target scan's stepper call
// landing on top of them.
fn stage_foe(m, foe, way, mode) {
    h::poke16(m, 0x400396, 0);
    for k in 0..0x62 {
        h::poke8(m, foe + k, 0);
    }
    h::poke8(m, foe + 0x18, 1);
    h::poke8(m, foe + 0x1A, mode);
    h::poke32(m, foe + 0x0C, 0);
    h::poke32(m, foe + 0x10, 0);
    h::poke32(m, foe + 0x4A, way);
    h::poke32(m, foe + 0x4E, way);
    h::poke32(m, foe + 0x5C, 0);
    h::poke32(m, foe + 0x58, 0);
}

// Four waypoint entries: x, y, link, pad. The link is the index
// the advance scales by 4 from the head.
fn put_way(m, way, i, x, y, link) {
    h::poke8(m, way + i * 4, x & 0xFF);
    h::poke8(m, way + i * 4 + 1, y & 0xFF);
    h::poke8(m, way + i * 4 + 2, link & 0xFF);
    h::poke8(m, way + i * 4 + 3, 0);
}

// The other three foes dead, so the target scan arm 0 ends in
// cannot claim anything.
fn clear_foes(m, foe) {
    for k in 1..4 {
        h::poke8(m, foe + k * 0x60 + 0x18, 0);
        h::poke8(m, foe + k * 0x60 + 0x1A, 0);
    }
}

fn call_15148(m, foe, label) {
    h::plant(m, 0x401280, 0x15148, label, 200000, [foe]);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $15148 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
// FOR sis_anim_rest. J4 stages it to make the reset arm's second
// test FALSE, so it has to be the address the port compares against
// and not Atari's copy: staged as a literal it flips the branch and
// J4's own assertion cannot tell, both arms advancing the pointer.
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// J0: a negative mode is rejected before the table, so nothing
// is touched - not even the stepper.
stage_foe(m, FOE, WAY, 0xFF);
clear_foes(m, FOE);
h::poke32(m, FOE + 0x5C, 0x5A5A5A5A);
call_15148(m, FOE, "j0");
want(h::rd32(m, FOE + 0x5C), 0x5A5A5A5A, "j0 negative mode rejected");
want(h::rd16(m, FOE + 0x1A) / 0x100, 0xFF, "j0 mode untouched");
vectors += 1;
print("j0 ok");

// J1: mode 7 is one past the table's last arm.
stage_foe(m, FOE, WAY, 7);
clear_foes(m, FOE);
h::poke32(m, FOE + 0x5C, 0x5A5A5A5A);
call_15148(m, FOE, "j1");
want(h::rd32(m, FOE + 0x5C), 0x5A5A5A5A, "j1 mode 7 rejected");
vectors += 1;
print("j1 ok");

// J2: arm 4 is two instructions - take mode 1, run the stepper.
stage_foe(m, FOE, WAY, 4);
clear_foes(m, FOE);
call_15148(m, FOE, "j2");
want(h::rd16(m, FOE + 0x1A) / 0x100, 1, "j2 arm 4 takes mode 1");
if h::rd32(m, FOE + 0x5C) == 0 {
    throw "j2: the stepper did not run";
}
vectors += 1;
print("j2 ok");

// J3: arm 0 with the HEAD matching. The sequence resets: +0x5C
// takes $20C18, velocity clears, +0x25 takes 2, and +0x4A moves
// to head + 4*link of the CURRENT entry, which is entry 2.
stage_foe(m, FOE, WAY, 0);
clear_foes(m, FOE);
put_way(m, WAY, 0, 0, 0, 2);
put_way(m, WAY, 1, 9, 9, 0);
put_way(m, WAY, 2, 8, 8, 0);
h::poke32(m, FOE + 0x4A, WAY);
call_15148(m, FOE, "j3");
want(h::rd32(m, FOE + 0x4A), WAY + 8, "j3 head hit advances by the link");
// +0x25 is an ODD offset, so it is the low half of the word at
// +0x24; reading a word AT it would return +0x26 instead.
want(h::rd16(m, FOE + 0x24) & 0xFF, 2, "j3 head hit stages +0x25");
vectors += 1;
print("j3 ok");

// J4: the head does NOT match but the current entry does, so the
// pointer advances and the stepper runs without the reset. +0x25
// stays clear, which is what separates this from J3.
stage_foe(m, FOE, WAY, 0);
clear_foes(m, FOE);
put_way(m, WAY, 0, 5, 5, 0);
put_way(m, WAY, 1, 0, 0, 3);
put_way(m, WAY, 3, 7, 7, 0);
h::poke32(m, FOE + 0x4A, WAY + 4);
h::poke32(m, FOE + 0x5C, m.address(0, "sis_anim_rest"));
call_15148(m, FOE, "j4");
want(h::rd32(m, FOE + 0x4A), WAY + 12, "j4 current hit advances");
vectors += 1;
print("j4 ok");

// J5: neither matches, so only the stepper runs and the pointer
// stays put.
stage_foe(m, FOE, WAY, 0);
clear_foes(m, FOE);
put_way(m, WAY, 0, 5, 5, 0);
put_way(m, WAY, 1, 6, 6, 0);
h::poke32(m, FOE + 0x4A, WAY + 4);
call_15148(m, FOE, "j5");
want(h::rd32(m, FOE + 0x4A), WAY + 4, "j5 a miss does not advance");
vectors += 1;
print("j5 ok");

// J6: mode 3 takes the same body and is cleared to 0 on a hit,
// which is what lets the arm end in the target scan.
stage_foe(m, FOE, WAY, 3);
clear_foes(m, FOE);
put_way(m, WAY, 0, 0, 0, 1);
put_way(m, WAY, 1, 4, 4, 0);
h::poke32(m, FOE + 0x4A, WAY);
call_15148(m, FOE, "j6");
want(h::rd16(m, FOE + 0x1A) / 0x100, 0, "j6 mode 3 clears to 0");
vectors += 1;
print("j6 ok");

// J7: arm 1, the target on top of the foe, so the score is 0 and
// under $70: the target is moved onto the foe, takes mode 7, and
// the foe takes mode 5.
stage_foe(m, FOE, WAY, 1);
clear_foes(m, FOE);
h::poke16(m, FOE + 0x56, 0);
h::poke32(m, FOE + 0x0C, 0x40000);
h::poke32(m, FOE + 0x10, 0x40000);
h::poke32(m, TGT + 0x0C, 0x40000);
h::poke32(m, TGT + 0x10, 0x40000);
h::poke8(m, TGT + 0x1A, 0);
call_15148(m, FOE, "j7");
want(h::rd16(m, FOE + 0x1A) / 0x100, 5, "j7 under $70 takes mode 5");
want(h::rd16(m, TGT + 0x1A) / 0x100, 7, "j7 target takes mode 7");
want(h::rd32(m, TGT + 0x0C), 0x40000, "j7 target moved onto the foe");
vectors += 1;
print("j7 ok");

// J8: a gap of $80000 scores $80, inside $70..$BF, so a velocity
// is divided out into the TARGET and the foe takes mode 6.
stage_foe(m, FOE, WAY, 1);
clear_foes(m, FOE);
h::poke16(m, FOE + 0x56, 0);
h::poke32(m, FOE + 0x0C, 0);
h::poke32(m, FOE + 0x10, 0);
h::poke32(m, TGT + 0x0C, 0x80000);
h::poke32(m, TGT + 0x10, 0);
h::poke32(m, TGT, 0);
h::poke32(m, TGT + 4, 0);
call_15148(m, FOE, "j8");
want(h::rd16(m, FOE + 0x1A) / 0x100, 6, "j8 mid band takes mode 6");
if h::rd32(m, TGT) == 0 {
    throw "j8: the mid band did not set a velocity";
}
vectors += 1;
print("j8 ok");

// J9: a gap of $C0000 scores $C0, the band's far edge, so mode 6
// is taken with no velocity written at all.
stage_foe(m, FOE, WAY, 1);
clear_foes(m, FOE);
h::poke16(m, FOE + 0x56, 0);
h::poke32(m, FOE + 0x0C, 0);
h::poke32(m, FOE + 0x10, 0);
h::poke32(m, TGT + 0x0C, 0xC0000);
h::poke32(m, TGT + 0x10, 0);
h::poke32(m, TGT, 0);
h::poke32(m, TGT + 4, 0);
call_15148(m, FOE, "j9");
want(h::rd16(m, FOE + 0x1A) / 0x100, 6, "j9 $C0 takes mode 6");
want(h::rd32(m, TGT), 0, "j9 $C0 writes no velocity");
vectors += 1;
print("j9 ok");

// J10: an axis over $100 skips the scoring entirely and lands on
// the same mode 6, by a different route.
stage_foe(m, FOE, WAY, 1);
clear_foes(m, FOE);
h::poke16(m, FOE + 0x56, 0);
h::poke32(m, FOE + 0x0C, 0);
h::poke32(m, FOE + 0x10, 0);
h::poke32(m, TGT + 0x0C, 0x200000);
h::poke32(m, TGT + 0x10, 0);
h::poke32(m, TGT, 0);
call_15148(m, FOE, "j10");
want(h::rd16(m, FOE + 0x1A) / 0x100, 6, "j10 over $100 takes mode 6");
want(h::rd32(m, TGT), 0, "j10 over $100 writes no velocity");
vectors += 1;
print("j10 ok");

// J11: arm 2 with both velocity longs zero takes mode 4 and
// stops, before any of the heavy callees.
stage_foe(m, FOE, WAY, 2);
clear_foes(m, FOE);
h::poke32(m, FOE, 0);
h::poke32(m, FOE + 4, 0);
call_15148(m, FOE, "j11");
want(h::rd16(m, FOE + 0x1A) / 0x100, 4, "j11 zero velocity takes mode 4");
vectors += 1;
print("j11 ok");

// J12: arm 5 snaps both position longs to the $40000 grid, runs
// the death jingle path, then takes mode 3.
stage_foe(m, FOE, WAY, 5);
clear_foes(m, FOE);
h::poke16(m, FOE + 0x56, 0);
h::poke32(m, FOE + 0x0C, 0x123456);
h::poke32(m, FOE + 0x10, 0x0ABCDE);
put_way(m, WAY, 0, 0, 0, 0);
h::poke8(m, TGT + 0x57, 0);
call_15148(m, FOE, "j12");
want(h::rd32(m, FOE + 0x0C), 0x140000, "j12 x snaps to the grid");
// $ABCDE keeps its bit 19, so the snap lands on $C0000, not on
// the $40000 the x case gives.
want(h::rd32(m, FOE + 0x10), 0xC0000, "j12 y snaps to the grid");
want(h::rd16(m, FOE + 0x1A) / 0x100, 3, "j12 arm 5 ends in mode 3");
want(h::rd16(m, TGT + 0x56) & 0xFF, 0x65, "j12 arm 5 stamps the target");
vectors += 1;
print("j12 ok");

// J13: arm 6 shares that body but skips the jingle and the
// stamp, which only mode 5 reaches.
stage_foe(m, FOE, WAY, 6);
clear_foes(m, FOE);
h::poke16(m, FOE + 0x56, 0);
h::poke32(m, FOE + 0x0C, 0x123456);
h::poke32(m, FOE + 0x10, 0x0ABCDE);
put_way(m, WAY, 0, 0, 0, 0);
h::poke8(m, TGT + 0x57, 0);
call_15148(m, FOE, "j13");
want(h::rd32(m, FOE + 0x0C), 0x140000, "j13 x still snaps");
want(h::rd16(m, FOE + 0x1A) / 0x100, 3, "j13 arm 6 ends in mode 3");
want(h::rd16(m, TGT + 0x56) & 0xFF, 0, "j13 arm 6 does not stamp");
vectors += 1;
print("j13 ok");

print("diff_15148: " + vectors + " vectors ok");
