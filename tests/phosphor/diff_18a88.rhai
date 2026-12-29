// diff_18a88.rhai - ROM-vs-C differential for $18A88, the game-over
// tally, ported as sis_final_tally in src/score.c. Throws on
// mismatch.
//
// THE GAME-OVER PAGE AND NOT THE PER-LEVEL ONE. $113D0's `case 6`
// reaches it with every level behind the player, and the strings
// say so: CONGRATULATIONS!, YOU HAVE COMPLETED, THE ULTIMATE RACE!,
// FINAL SCORE:. $118D2 is the per-level screen.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_18a88.rhai \
//     --machine marblemadness <roms>
//
// For each finished player it clears the text layer, paints two
// fixed strings, formats the seconds left and the losses with
// their thousands, works out a bonus, and then drains that bonus
// into the player's own score 250 at a time, redrawing and
// pausing on every step.
//
// WHAT THE TWO NUMBERS ARE, because the note here used to call
// them the score and the play count and they are neither. +$6A is
// the LEVEL CLOCK IN SECONDS (players.h: "$18A88 then pays it out
// at a thousand each", and $19348 adds three seconds per squashed
// level 5 creature, so a squash is worth 3000 here). +$D2 is
// LOSSES, the times this marble was lost and rebuilt, raised by
// $13ADE after a fall and $13D38 after being eaten. The actual
// score is +$BC, the long this screen pays INTO and which J6
// watches through $28608.
//
// THE BONUS IS $4E20 PLUS THE SECONDS' THOUSANDS LESS THE LOSSES',
// with both clamped first: the clock at $63 and the losses at
// $14, so the deduction can never exceed the allowance it comes
// out of. It is therefore always a multiple of 1000, which is why
// the 250-at-a-time drain always lands exactly on zero and the
// overshoot a short last step would cause is unreachable from
// any staging. J4 and J5 pin the two clamps.
//
// THE TWO ATTRIBUTES ARE SWAPPED BY +0x19, not chosen by it: one
// is $1400 when the byte is set and $1000 when clear, the other
// is the opposite, and every later call takes one or the other.
// J2 reads both out of the formatter's arguments.
//
// THE HEARTBEAT IS BUMPED FOUR TIMES PER PLAYER and once before
// the walk, which is what keeps $28788's deadman from firing
// through a tally that takes several seconds. J1 counts them.
//
// THE DRAIN SUBTRACTS BEFORE IT CREDITS, and credits the full
// 250 whatever is left: the accumulate is handed 250 on every
// step including the last. J6 counts the steps and the credit.
//
// Every callee is stepped over: $18CD2, $28C7E, $286B0, $28E3C,
// $28EB2, $28608, $28DB8 and the two BIOS blitters all have
// their own differentials, and the delays in particular cannot
// run under a masked fixture.

import "mach" as h;

const P0 = 0x400018;
const P1 = 0x4000FA;
const NPLAY = 0x400396;
const HEART = 0x4003F0;
const ROUNDS = 0x400658;

// THE PATCHED IMAGE, AND NOT THE ONE ON THE COMMAND LINE.
// check-phosphor runs this with --machine marblemadness
// $(MAME_ROMS), Atari's stock set, so a script that opens no
// romset compares Atari with the model and says nothing about the
// port. $18A88 is not substituted yet, so this changes nothing
// today; it is here so the file is armed the moment it is.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");
// WHERE THE CALLS ACTUALLY GO. All seven of this routine's
// cartridge callees are ported, and substitute.py rewrites the
// call OPERANDS, so on the patched image `jsr $18CD2` does not
// reach $18CD2: it reaches our sis_attract_spawn. Waiting at
// Atari's address matched nothing, the fixture ran on past every
// step-over, and the board reset itself at frame 5 into a line-F
// fault at $400AA0 - which is what a fixture that opened no
// romset could never see.
//
// The two BIOS vectors below stay numeric. $200 and $142 are
// below CARTRIDGE_BASE and are not substituted, so execution does
// still arrive at them.
let SPAWN = m.address(0, "sis_attract_spawn");
let ACLEAR = m.address(0, "sis_alpha_clear");
let NUMP = m.address(0, "sis_num_print");
let HOLD = m.address(0, "sis_frame_hold");
let SCOREADD = m.address(0, "sis_score_add");

for pair in [["sis_attract_spawn", SPAWN], ["sis_alpha_clear", ACLEAR],
             ["sis_num_print", NUMP], ["sis_frame_hold", HOLD],
             ["sis_score_add", SCOREADD]] {
    if pair[1] == () {
        throw "18a88: build/rom3.elf has no " + pair[0] +
              ", so this fixture cannot step over it";
    }
}

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn s32(v) {
    if v > 2147483647 { v - 4294967296 } else { v }
}

fn pop_over(m, entry, n) {
    m.run_until(0, entry, 200000);
    let sp = m.regs(0)["A7"];
    let args = [];
    let i = 0;

    while i < n {
        args.push(h::rd32(m, sp + 4 + i * 4));
        i += 1;
    }
    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
    args
}

fn pop_here(m, n) {
    let sp = m.regs(0)["A7"];
    let args = [];
    let i = 0;

    while i < n {
        args.push(h::rd32(m, sp + 4 + i * 4));
        i += 1;
    }
    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
    args
}

fn stage(m, st0, sc0, pl0, flip0, nplay) {
    h::budget(m, 5);
    for k in 0..0x100 {
        h::poke8(m, 0x400018 + k, 0);
        h::poke8(m, 0x4000FA + k, 0);
    }
    h::poke8(m, 0x400018 + 0x18, st0 & 0xFF);
    h::poke8(m, 0x400018 + 0x19, flip0 & 0xFF);
    h::poke16(m, 0x400018 + 0x6A, sc0 & 0xFFFF);
    h::poke16(m, 0x400018 + 0xD2, pl0 & 0xFFFF);
    h::poke16(m, 0x400396, nplay);
    h::poke8(m, 0x4003F0, 0);
    h::poke8(m, 0x400658, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x18A88);
}

h::arm_trap(m);

// J0: the scatter runs first, with a flavor of $1C and a -1, and
// the heartbeat is bumped before the walk even starts.
stage(m, 0, 0, 0, 0, 1);
let sc = pop_over(m, SPAWN, 2);
want(sc[0], 0x1C, "j0 the scatter takes a flavor of $1C");
want(s32(sc[1]), -1, "j0 and a -1");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j0");
want(h::rd16(m, HEART) / 0x100, 1, "j0 the heartbeat is bumped once");
want(h::rd16(m, ROUNDS) / 0x100, 0, "j0 and an unfinished player tallies nothing");
vectors += 1;
print("j0 ok");

// J1: a finished player bumps the round counter, clears the text
// layer, and bumps the heartbeat three more times - four in all
// with the one before the walk.
stage(m, 3, 0, 20, 0, 1);
pop_over(m, SPAWN, 2);
pop_over(m, ACLEAR, 1);
want(h::rd16(m, ROUNDS) / 0x100, 1, "j1 a finished player bumps $400658");
pop_over(m, 0x200, 2);
pop_over(m, 0x142, 2);
vectors += 1;
print("j1 ok");

// J2: the two attributes. With +0x19 clear the first is $1000
// and the second $1400; J3 swaps them. The score formatter takes
// the first, the thousands formatter the second.
let f1 = pop_over(m, NUMP, 6);
want(f1[0], 0, "j2 the seconds format as themselves");
want(f1[1], 1, "j2 with flags of 1");
want(f1[2], 0x0A, "j2 at column $A");
want(f1[3], 0x0F, "j2 and row $F");
want(f1[4], 2, "j2 with width 2");
want(f1[5], 0x1000, "j2 and the first attribute");
let f2 = pop_over(m, NUMP, 6);
want(f2[0], 0, "j2 the thousands are the seconds times $3E8");
want(f2[2], 0x21, "j2 at column $21");
want(f2[4], 5, "j2 with width 5");
want(f2[5], 0x1400, "j2 and the second attribute");
vectors += 1;
print("j2 ok");

// J4: the losses are clamped at $14 and their thousands
// subtracted, so 20 losses against a clock of 0 leave a bonus of
// exactly zero and no drain at all.
let f3 = pop_over(m, NUMP, 6);
want(f3[0], 20, "j4 the losses format at their clamp");
want(f3[2], 0x0C, "j4 at column $C");
want(f3[3], 0x11, "j4 and row $11");
let f4 = pop_over(m, NUMP, 6);
want(f4[0], 20 * 0x3E8, "j4 and its thousands");
let f5 = pop_over(m, NUMP, 6);
want(s32(f5[0]), 0, "j4 $4E20 less 20 thousands is a bonus of zero");
want(f5[2], 0x20, "j4 shown at column $20");
want(f5[3], 0x13, "j4 and row $13");
pop_over(m, 0x200, 2);
pop_over(m, 0x200, 2);
// A bonus of zero drains nothing, so the next thing is the long
// pause that ends the player.
let d0 = pop_over(m, HOLD, 1);
want(d0[0], 0x5A, "j4 and goes straight to the $5A pause");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j4");
want(h::rd16(m, HEART) / 0x100, 4, "j4 four heartbeats in all");
vectors += 1;
print("j4 ok");

// J3: +0x19 set swaps the two attributes.
stage(m, 3, 0, 20, 1, 1);
pop_over(m, SPAWN, 2);
pop_over(m, ACLEAR, 1);
let g1 = pop_over(m, 0x200, 2);
want(g1[1], 0x1400, "j3 a set +0x19 makes the first attribute $1400");
let g2 = pop_over(m, 0x142, 2);
want(g2[1], 0x1000, "j3 and the second $1000");
vectors += 1;
print("j3 ok");

// J5: the clock is clamped at $63 too. A clock of $64 formats as
// $63, which is the clamp and not the staged value.
stage(m, 3, 0x64, 20, 0, 1);
pop_over(m, SPAWN, 2);
pop_over(m, ACLEAR, 1);
pop_over(m, 0x200, 2);
pop_over(m, 0x142, 2);
let h1 = pop_over(m, NUMP, 6);
want(h1[0], 0x63, "j5 a clock of $64 clamps to $63");
vectors += 1;
print("j5 ok");

// J6: the drain. A clock of 0 against 19 losses leaves $3E8, which
// is four steps of 250: each subtracts first, then credits the
// full 250, and pauses for 2.
stage(m, 3, 0, 19, 0, 1);
pop_over(m, SPAWN, 2);
pop_over(m, ACLEAR, 1);
pop_over(m, 0x200, 2);
pop_over(m, 0x142, 2);
pop_over(m, NUMP, 6);
pop_over(m, NUMP, 6);
pop_over(m, NUMP, 6);
pop_over(m, NUMP, 6);
let b0 = pop_over(m, NUMP, 6);
want(s32(b0[0]), 0x3E8, "j6 nineteen losses leave a bonus of $3E8");
pop_over(m, 0x200, 2);
pop_over(m, 0x200, 2);
let steps = 0;
let credit = 0;
loop {
    m.run_until(0, [SCOREADD, HOLD], 200000);
    if m.regs(0)["PC"] == HOLD {
        let d = pop_here(m, 1);
        if d[0] == 0x5A { break; }
    } else {
        let a = pop_here(m, 2);
        want(a[0], P0, "j6 the accumulate gets the slot");
        credit += a[1];
        steps += 1;
    }
}
want(steps, 4, "j6 a bonus of $3E8 drains in four steps");
want(credit, 4 * 250, "j6 each crediting the full 250");
vectors += 1;
print("j6 ok");

print("diff_18a88: " + vectors + " vectors ok");
