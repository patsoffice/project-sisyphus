// diff_14966.rhai - ROM-vs-C differential for $14966, the
// type $04 actor tick, ported as sis_actor_tick. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14966.rhai \
//     --machine marblemadness <roms>
//
// THREE BLOCKS, EACH WITH ITS OWN GATE. A dead slot at +0x18
// returns at once. Otherwise the frame counter at +0x24 is
// bumped and compared against the limit at +0x25: under it, only
// a mode of 2 runs the state machine; at or over it the counter
// clears and the sequence pointer at +0x58 advances by the
// signed step at +0x26 scaled by 4. Reaching a $FFFFFFFF entry
// or walking onto +0x5C rewinds to +0x5C and always steps the
// machine. Last, modes 1, 5 and 6 run a chase whose own gate is
// the counter at +0x27, open only on 6..$25.
//
// THE CHASE MOVES AND THEN MAYBE UNMOVES. It saves the position
// longs to $400684/$400688, adds the velocity, republishes, and
// asks sis_rground again: if the ground under the slot changed,
// both longs go back. So the observable is whether the move
// stuck, which J8 and J9 take from both sides.
//
// A THIRD SCORING CONVENTION. The octagonal score here is max +
// 3*(min>>3) on deltas shifted right 12, unsigned - the same
// SHAPE as $15670 and $15148 - but the ROM does it in WORD ops
// (lsr.w, mulu.w, add.w) where $15670 uses long ones and $15148
// uses signed ones. Three routines, three conventions, no shared
// helper; this comment is the reason why.
//
// No boot is needed or wanted: every cell read is poked first.

import "mach" as h;

const FOE = 0x401302;    // the foe slot under test
const SEQ = 0x401E00;    // a sequence table for +0x58/+0x5C
const TGT = 0x400018;    // $1EFF6[0], the chased slot

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// A live foe with the tick block disarmed: the counter sits well
// under its limit and the mode is not 2, so nothing steps the
// state machine and the case sees only what it stages.
fn stage_foe(m, foe, seq, mode) {
    h::poke16(m, 0x400396, 0);
    for k in 0..0x62 {
        h::poke8(m, foe + k, 0);
    }
    h::poke8(m, foe + 0x18, 1);
    h::poke8(m, foe + 0x1A, mode);
    h::poke8(m, foe + 0x24, 0);
    h::poke8(m, foe + 0x25, 10);
    h::poke8(m, foe + 0x26, 1);
    h::poke8(m, foe + 0x27, 0);
    h::poke32(m, foe + 0x58, seq);
    h::poke32(m, foe + 0x5C, seq);
    for k in 0..8 {
        h::poke32(m, seq + k * 4, 0x1000 + k);
    }
}

fn call_14966(m, foe, label) {
    h::plant(m, 0x401280, 0x14966, label, 200000, [foe]);
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $14966 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// J0: a dead slot returns before the counter is even bumped.
stage_foe(m, FOE, SEQ, 1);
h::poke8(m, FOE + 0x18, 0);
h::poke8(m, FOE + 0x24, 3);
call_14966(m, FOE, "j0");
want(h::rd16(m, FOE + 0x24) / 0x100, 3, "j0 dead slot does not tick");
vectors += 1;
print("j0 ok");

// The sequence cases below run with a mode of 7, which $15148
// rejects outright and returns from. The rewind path calls it
// unconditionally, and its stepper writes +0x58 from +0x5C, so
// any mode it accepts would land on top of the store these
// cases are about.

// J1: under the limit with a mode that is not 2, so the counter
// bumps and the sequence pointer stays where it was.
stage_foe(m, FOE, SEQ, 7);
h::poke8(m, FOE + 0x24, 3);
h::poke8(m, FOE + 0x25, 10);
call_14966(m, FOE, "j1");
want(h::rd16(m, FOE + 0x24) / 0x100, 4, "j1 counter bumps");
want(h::rd32(m, FOE + 0x58), SEQ, "j1 under the limit does not advance");
vectors += 1;
print("j1 ok");

// J2: the counter reaching the limit clears it and advances the
// pointer by the +0x26 step scaled by 4. Entry 1 is not the
// terminator and is not +0x5C, so there is no rewind.
stage_foe(m, FOE, SEQ, 7);
h::poke8(m, FOE + 0x24, 9);
h::poke8(m, FOE + 0x25, 10);
h::poke8(m, FOE + 0x26, 1);
call_14966(m, FOE, "j2");
want(h::rd16(m, FOE + 0x24) / 0x100, 0, "j2 counter clears");
want(h::rd32(m, FOE + 0x58), SEQ + 4, "j2 advances by the step");
vectors += 1;
print("j2 ok");

// J3: the entry it lands on is $FFFFFFFF, so the pointer rewinds
// to +0x5C instead.
stage_foe(m, FOE, SEQ, 7);
h::poke8(m, FOE + 0x24, 9);
h::poke8(m, FOE + 0x26, 2);
h::poke32(m, SEQ + 8, 0xFFFFFFFF);
call_14966(m, FOE, "j3");
want(h::rd32(m, FOE + 0x58), SEQ, "j3 terminator rewinds to +0x5C");
vectors += 1;
print("j3 ok");

// J4: a step of 0 leaves the pointer equal to +0x5C, which is
// the other rewind test and reaches the same store.
stage_foe(m, FOE, SEQ, 7);
h::poke8(m, FOE + 0x24, 9);
h::poke8(m, FOE + 0x26, 0);
call_14966(m, FOE, "j4");
want(h::rd32(m, FOE + 0x58), SEQ, "j4 landing on +0x5C rewinds");
vectors += 1;
print("j4 ok");

// J5: on the rewind, a POSITIVE step with a mode of 0 or 3 also
// folds the velocity into the position. The step of 0 in J4 is
// not positive, so that case must not have moved.
// The fold's own gate is a mode of 0 or 3, so this one case
// cannot use 7. Arm 0 does not write +0x0C, so the folded
// position still survives $15148 running underneath.
stage_foe(m, FOE, SEQ, 0);
h::poke8(m, FOE + 0x24, 9);
h::poke8(m, FOE + 0x26, 2);
h::poke32(m, SEQ + 8, 0xFFFFFFFF);
h::poke32(m, FOE, 0x10000);
h::poke32(m, FOE + 0x0C, 0x40000);
call_14966(m, FOE, "j5");
want(h::rd32(m, FOE + 0x0C), 0x50000, "j5 rewind folds velocity in");
vectors += 1;
print("j5 ok");

// J6: the chase gate. A +0x27 of 5 is rejected from below, so
// the velocity longs are left alone rather than cleared.
stage_foe(m, FOE, SEQ, 1);
h::poke8(m, FOE + 0x27, 5);
h::poke32(m, FOE, 0x1234);
call_14966(m, FOE, "j6");
want(h::rd32(m, FOE), 0x1234, "j6 +0x27 of 5 skips the chase");
want(h::rd16(m, FOE + 0x26) & 0xFF, 6, "j6 +0x27 still bumps");
vectors += 1;
print("j6 ok");

// J7: a +0x27 of $26 is rejected from above, the other edge.
stage_foe(m, FOE, SEQ, 1);
h::poke8(m, FOE + 0x27, 0x26);
h::poke32(m, FOE, 0x1234);
call_14966(m, FOE, "j7");
want(h::rd32(m, FOE), 0x1234, "j7 +0x27 of $26 skips the chase");
vectors += 1;
print("j7 ok");

// J8: inside the window with a target that fails the match - it
// is dead - so the velocity longs are CLEARED rather than left,
// which is what separates the rejected chase from a skipped one.
stage_foe(m, FOE, SEQ, 1);
h::poke8(m, FOE + 0x27, 6);
h::poke32(m, FOE, 0x1234);
h::poke16(m, FOE + 0x56, 0);
h::poke8(m, TGT + 0x18, 0);
call_14966(m, FOE, "j8");
want(h::rd32(m, FOE), 0, "j8 a failed match clears velocity");
vectors += 1;
print("j8 ok");

// J9: the same window with mode 5, to show the chase block is
// reached from all three of 1, 5 and 6 rather than 1 alone.
stage_foe(m, FOE, SEQ, 5);
h::poke8(m, FOE + 0x27, 6);
h::poke32(m, FOE, 0x1234);
h::poke16(m, FOE + 0x56, 0);
h::poke8(m, TGT + 0x18, 0);
call_14966(m, FOE, "j9");
want(h::rd32(m, FOE), 0, "j9 mode 5 reaches the chase too");
vectors += 1;
print("j9 ok");

// J10: mode 2 is NOT one of the three, so the chase never runs
// and +0x27 is not bumped either.
stage_foe(m, FOE, SEQ, 4);
h::poke8(m, FOE + 0x27, 6);
h::poke32(m, FOE, 0x1234);
call_14966(m, FOE, "j10");
want(h::rd32(m, FOE), 0x1234, "j10 mode 4 skips the chase");
want(h::rd16(m, FOE + 0x26) & 0xFF, 6, "j10 +0x27 not bumped");
vectors += 1;
print("j10 ok");

// ---- the chase ARITHMETIC, which J8 and J9 never reach ----
//
// Everything above stops at the five-part match. J8 stages a target
// that FAILS it and sees the velocity longs cleared; the forty-five
// instructions from $14AD6 to $14B6C, which run when it succeeds,
// had nothing on them. These vectors are that block.
//
// THE MATCH WANTS FIVE THINGS, all read off the target $1EFF6[+0x56]
// names: live at +0x18, a +0x1B equal to the foe's, a clear +0x36, a
// +0x14 equal to the ground sis_rground just answered, and a +0x1A
// of 0, 1, 5 or 7.
//
// THE GROUND IS MEASURED AND NOT PREDICTED. $14A6E writes
// (hop << 16) + ground to the foe's +0x14 BEFORE the match is
// tested, and with a +0x27 of 6 the hop byte is sis_acthop[0], which
// is 0 - so the long it leaves there IS the ground. A failed match
// clears the velocity longs, so the foe cannot move and the probe is
// repeatable.
stage_foe(m, FOE, SEQ, 1);
h::poke8(m, FOE + 0x27, 6);
h::poke8(m, TGT + 0x18, 0);
call_14966(m, FOE, "ground probe");
let ground = h::rd32(m, FOE + 0x14);

print("ground reads $" + ground.to_hex());

// A target that passes all five, at the deltas asked for. The foe's
// own +0x0C/+0x10 are zero out of stage_foe, so the target's are the
// deltas themselves.
// The addresses come in as arguments because a Rhai fn cannot see
// the script's consts - which is why stage_foe above takes `foe` and
// `seq` rather than reading FOE and SEQ.
fn stage_target(m, tgt, ground, dx, dy) {
    h::poke8(m, tgt + 0x18, 1);
    h::poke8(m, tgt + 0x1A, 0);
    h::poke8(m, tgt + 0x1B, 0);
    h::poke8(m, tgt + 0x36, 0);
    h::poke32(m, tgt + 0x14, ground);
    h::poke32(m, tgt + 0x0C, dx);
    h::poke32(m, tgt + 0x10, dy);
}

fn stage_chase(m, foe, seq, mode) {
    stage_foe(m, foe, seq, mode);
    h::poke8(m, foe + 0x27, 6);
    h::poke16(m, foe + 0x56, 0);
}

// J11: the whole chain, on deltas chosen so every step divides out.
// dx $10000 and dy $8000 give seeds of $1000 and $800, magnitudes of
// $10 and 8 on the >>12, and - since $10 beats 8 UNSIGNED - a score
// of $10 + 3*(8>>3) = 19. The wrong arm would answer 8 + 3*($10>>3)
// = 14, so this vector alone decides the formula.
//
// $10000/19 is 3449 and $8000/19 is 1724; scaled by $800 and shifted
// down 4 those are 441472 and 220672, and the >>5 blend onto the
// seeds gives 4096 + 13668 and 2048 + 6832.
stage_chase(m, FOE, SEQ, 1);
stage_target(m, TGT, ground, 0x10000, 0x8000);
call_14966(m, FOE, "j11");
want(h::rd32(m, FOE), 17764, "j11 blends the x velocity");
want(h::rd32(m, FOE + 4), 8880, "j11 blends the y velocity");
vectors += 1;
print("j11 ok");

// J12: the other arm of the score, where the y magnitude wins. dx
// $8000 and dy $18000 give 8 and $18, so the score is
// $18 + 3*(8>>3) = 27 - a different number from J11's, deliberately,
// so the two cases cannot agree by symmetry.
//
// $8000/27 is 1213 and $18000/27 is 3640, scaling to 155264 and
// 465920, blending onto seeds of 2048 and 6144.
stage_chase(m, FOE, SEQ, 1);
stage_target(m, TGT, ground, 0x8000, 0x18000);
call_14966(m, FOE, "j12");
want(h::rd32(m, FOE), 6836, "j12 takes the y arm of the score");
want(h::rd32(m, FOE + 4), 20512, "j12 y arm, y velocity");
vectors += 1;
print("j12 ok");

// J13: a score of ZERO, and the thing to know is that it does not
// zero the velocity. $14B3E clears the quotients and FALLS INTO the
// blend, so the longs become seed + ((0 - seed) >> 5) rather than 0.
// Deltas under $1000 put both magnitudes at 0 and the score with
// them: $800 and $400 seed $80 and $40, and -$80>>5 is -4 exactly.
//
// This is why it is its own vector. J8 also ends with the longs not
// equal to their seeds, but by CLEARING them - a port that zeroed
// here would pass J8 and fail the game.
stage_chase(m, FOE, SEQ, 1);
stage_target(m, TGT, ground, 0x800, 0x400);
call_14966(m, FOE, "j13");
want(h::rd32(m, FOE), 124, "j13 a zero score still blends");
want(h::rd32(m, FOE + 4), 62, "j13 zero score, y");
vectors += 1;
print("j13 ok");

// J14: THE DIVIDE OVERFLOWS, and this vector exists to ask the board
// what the ROM does about it rather than to argue from the port.
//
// $14B32 is `divs.w D1w,D0` - a 32-bit dividend over a 16-bit
// divisor - and the 68010 leaves the destination UNAFFECTED when the
// quotient will not fit in 16 bits. Our C is
// (int16_t)((int32_t)dx / (int16_t)sc), which computes the whole
// quotient and truncates it, so the two cannot agree there.
//
// IT IS REACHABLE BECAUSE OF A TRUNCATION THE PORT COPIES FAITHFULLY.
// $14B00 keeps only the low WORD of |dx| >> 12, so a dx of $10000000
// shifts to $10000 and reads as a magnitude of ZERO while the delta
// is enormous. The y delta then sets the score by itself: $5000 >> 12
// is 5, the x magnitude of 0 does not beat it, and the score is
// 5 + 3*(0>>3) = 5.
//
// $10000000/5 is $3333333, which needs 26 bits. If the ROM leaves D0
// alone the quotient reads as its low word, 0, the x velocity scales
// to 0 and the blend gives $1000000 - $1000000>>5 = $F80000. A
// truncating divide would make the quotient $3333 instead and land
// on 16305356. The y side divides cleanly either way: $5000/5 is
// $1000, scaling to 524288 and blending onto 1280.
stage_chase(m, FOE, SEQ, 1);
stage_target(m, TGT, ground, 0x10000000, 0x5000);
call_14966(m, FOE, "j14");
want(h::rd32(m, FOE), 0xF80000, "j14 an overflowing divide keeps D0");
want(h::rd32(m, FOE + 4), 17624, "j14 the y side still divides");
vectors += 1;
print("j14 ok");

// J15 to J18: the other four ways to fail the match. J8 fails it on
// +0x18 alone, so a port that dropped any of the rest would still
// pass it. Each of these is J11's staging with ONE gate broken, and
// each expects the cleared longs rather than J11's blend.
stage_chase(m, FOE, SEQ, 1);
stage_target(m, TGT, ground, 0x10000, 0x8000);
h::poke8(m, TGT + 0x1B, 1); // the foe's is 0
call_14966(m, FOE, "j15");
want(h::rd32(m, FOE), 0, "j15 a +0x1B mismatch fails the match");
vectors += 1;
print("j15 ok");

stage_chase(m, FOE, SEQ, 1);
stage_target(m, TGT, ground, 0x10000, 0x8000);
h::poke8(m, TGT + 0x36, 1);
call_14966(m, FOE, "j16");
want(h::rd32(m, FOE), 0, "j16 a set +0x36 fails the match");
vectors += 1;
print("j16 ok");

stage_chase(m, FOE, SEQ, 1);
stage_target(m, TGT, ground, 0x10000, 0x8000);
h::poke32(m, TGT + 0x14, ground + 1);
call_14966(m, FOE, "j17");
want(h::rd32(m, FOE), 0, "j17 a ground mismatch fails the match");
vectors += 1;
print("j17 ok");

stage_chase(m, FOE, SEQ, 1);
stage_target(m, TGT, ground, 0x10000, 0x8000);
h::poke8(m, TGT + 0x1A, 2); // 0, 1, 5 and 7 pass; 2 does not
call_14966(m, FOE, "j18");
want(h::rd32(m, FOE), 0, "j18 a +0x1A of 2 fails the match");
vectors += 1;
print("j18 ok");

print("diff_14966: " + vectors + " vectors ok");
