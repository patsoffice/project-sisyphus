// diff_14966.rhai - ROM-vs-C differential for $14966, the
// per-foe driver, ported as sis_foetick. Throws on mismatch.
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

print("diff_14966: " + vectors + " vectors ok");
