// diff_251de.rhai - ROM-vs-C differential for $251DE, the
// player supervisor, ported as sis_251de. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_251de.rhai \
//     --machine marblemadness <roms>
//
// Once per frame it walks the player slots, tallying how many
// are idle and how many are finished, respawning the ones whose
// state and position say they should be, and then deciding from
// those two tallies whether the game is over.
//
// THREE SEPARATE TALLIES, and only two of them count. `d2`
// counts slots with a +0x18 of 0 OR 2, `d3` counts a +0x18 of 3,
// and `d4` is the walk's own index. A slot that falls through
// every test is counted by neither. J1 and J2 split the two.
//
// THE RESPAWN GATE IS FOUR TESTS DEEP, and the second is the one
// that reads backwards:
//
//   +0x18 must be neither 0, 2 nor 3
//   the player count must be exactly 2
//   the +0x20 word and the level must agree - see below
//   +0x36 must not be 2, and +0x1A must be 0, 1 or 5
//
// THE WORD TEST IS NOT A WINDOW, which is the trap in it. The
// slot respawns when the word is PAST $EC and the level is NOT
// 4, or when the word is BELOW -8 and the level IS 4; anything
// else is skipped. Read as a range it looks like "outside -8 to
// $EC", and that is wrong in both directions: a word of $100 at
// level 4 is skipped and a word of 0 is skipped at every level.
// J3 and J4 sit on all four corners of that.
//
// A SCORE UNDER 5 FLOORS AT 1 rather than going negative: the
// respawn subtracts 5 from +0x6A and, when that leaves it below
// zero, writes 1 and clears the two bytes after it. J5 takes it.
//
// THE GAME-OVER WORD HAS TWO PATHS AND THE SECOND NEEDS BOTH
// TALLIES. $400390 becomes 3 when the finished tally equals the
// player count, or when the finished tally is NON-ZERO and the
// idle tally is one less than the count. Two idle slots and no
// finished one therefore write nothing at all, which is J0 - the
// `tst.b d3` between the two tests is easy to read as part of
// the first and is the whole difference.
//
// AND IT IS WRITTEN ONLY IF IT IS NOT ALREADY 1: a 1 there is
// left alone, which is J7.
//
// $253EC is not ported, so it is stepped over and its argument
// witnessed; the rest - $1BBAA, $2822E, $17934, $1BAB2, $1CC62,
// $1B9CC, $158AC and $285B0 - all have their own differentials
// and are stepped over too.

import "mach" as h;

const P0 = 0x400018;
const P1 = 0x4000FA;
const NPLAY = 0x400396;
const LEVEL = 0x400394;
const STATE = 0x400390;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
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

fn pop_here(m) {
    let sp = m.regs(0)["A7"];

    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
}

// Both player slots, their states, their +0x20 words and the two
// state words. The walk's own callees are all stepped over, so
// what is staged here is what the supervisor reads.
fn stage(m, st0, w0, st1, w1, nplay, level, state) {
    h::budget(m, 5);
    for k in 0..0x100 {
        h::poke8(m, 0x400018 + k, 0);
        h::poke8(m, 0x4000FA + k, 0);
    }
    h::poke8(m, 0x400018 + 0x18, st0 & 0xFF);
    h::poke8(m, 0x4000FA + 0x18, st1 & 0xFF);
    h::poke16(m, 0x400018 + 0x20, w0 & 0xFFFF);
    h::poke16(m, 0x4000FA + 0x20, w1 & 0xFFFF);
    h::poke16(m, 0x400396, nplay);
    h::poke16(m, 0x400394, level);
    h::poke16(m, 0x400390, state);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x251DE);
    // $1BBAA is the first thing it calls, before the walk.
    pop_over(m, 0x1BBAA, 0);
}

h::arm_trap(m);

// J0: two idle slots and nobody finished. Neither reaches
// $253EC, and the word is NOT written: the idle path needs a
// non-zero finished tally too.
stage(m, 0, 0, 0, 0, 2, 1, 0);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j0");
want(h::rd16(m, STATE), 0, "j0 idle slots alone do not end the game");
vectors += 1;
print("j0 ok");

// J1: a +0x18 of 2 is counted by the SAME tally as 0, but only
// after $253EC has been given the slot. A score over $190 also
// takes the deadman first, which is why this one stays under it.
stage(m, 2, 0, 2, 0, 2, 1, 0);
let a1 = pop_over(m, 0x253EC, 1);
want(a1[0], P0, "j1 the first slot reaches $253EC");
let a2 = pop_over(m, 0x253EC, 1);
want(a2[0], P1, "j1 and so does the second");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j1");
want(h::rd16(m, STATE), 0,
     "j1 and a +0x18 of 2 counts on the same tally as 0");
vectors += 1;
print("j1 ok");

// J1b: one finished and one idle is what the second path wants -
// a non-zero finished tally and an idle tally one less than the
// count. Only the finished slot reaches $253EC.
stage(m, 3, 0, 0, 0, 2, 1, 0);
pop_over(m, 0x253EC, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j1b");
want(h::rd16(m, STATE), 3, "j1 one of each ends the game");
vectors += 1;
print("j1b ok");

// J2: a +0x18 of 3 is the OTHER tally. Both finished means every
// player is done, which is the other way to the same word.
stage(m, 3, 0, 3, 0, 2, 1, 0);
pop_over(m, 0x253EC, 1);
pop_over(m, 0x253EC, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j2");
want(h::rd16(m, STATE), 3, "j2 two finished slots end it too");
vectors += 1;
print("j2 ok");

// J3: a word past $EC at a level that is not 4 respawns. $17934
// is the first call past the gate, so reaching it is the
// witness.
stage(m, 1, 0x100, 3, 0, 2, 1, 0);
pop_over(m, 0x253EC, 1);
let r3 = pop_over(m, 0x17934, 1);
want(r3[0], P0, "j3 a word past $EC respawns off level 4");

// And a word of 0 is skipped at that same level, which is what
// makes this a threshold rather than a window.
stage(m, 1, 0, 3, 0, 2, 1, 0);
pop_over(m, 0x253EC, 1);
pop_over(m, 0x253EC, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j3 a word of 0 is skipped");
vectors += 1;
print("j3 ok");

// J4: level 4 inverts it. The same $100 word is now SKIPPED, and
// a word below -8 - which every other level skips - goes
// through.
stage(m, 1, 0x100, 3, 0, 2, 4, 0);
pop_over(m, 0x253EC, 1);
pop_over(m, 0x253EC, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j4 level 4 skips a word past $EC");
stage(m, 1, 0xFFF0, 3, 0, 2, 4, 0);
pop_over(m, 0x253EC, 1);
let r4 = pop_over(m, 0x17934, 1);
want(r4[0], P0, "j4 and takes one below -8 instead");
vectors += 1;
print("j4 ok");

// J5: the respawn's own tail. A +0x6A of 3 less 5 goes below
// zero, so it is floored at 1 and the two bytes after it are
// cleared; the slot ends at +0x1A of 4 with +0x57 at $65.
stage(m, 1, 0x100, 3, 0, 2, 1, 0);
h::poke16(m, P0 + 0x6A, 3);
h::poke8(m, P0 + 0x6C, 0x5A);
h::poke8(m, P0 + 0x6E, 0x5A);
pop_over(m, 0x253EC, 1);
pop_over(m, 0x17934, 1);
pop_over(m, 0x1BAB2, 1);
pop_over(m, 0x1CC62, 1);
pop_over(m, 0x1B9CC, 2);
let snd = pop_over(m, 0x158AC, 1);
want(snd[0], 0x3C, "j5 the respawn rings sound $3C");
want(h::rd16(m, P0 + 0x6A), 1, "j5 a score under 5 floors at 1");
want(h::rd16(m, P0 + 0x6C) / 0x100, 0, "j5 and +0x6C is cleared");
want(h::rd16(m, P0 + 0x6E) / 0x100, 0, "j5 and +0x6E with it");
let aw = pop_over(m, 0x285B0, 2);
want(aw[0], P0, "j5 the award gets the slot");
want(aw[1], 0x0F, "j5 and an index of $F");
want(h::rd16(m, P0 + 0x1A) / 0x100, 4, "j5 the slot ends in state 4");
want(h::rd16(m, P0 + 0x57) / 0x100, 0x65, "j5 with +0x57 at $65");
vectors += 1;
print("j5 ok");

// J6: a score over $190 takes the deadman before anything else,
// which is the ROM's own way of saying the board is wedged.
stage(m, 1, 0, 1, 0, 2, 1, 0);
h::poke16(m, P0 + 0x6A, 0x191);
m.run_until(0, 0x2822E, 200000);
h::check_clean(m, "j6 a score over $190 reaches the deadman");
vectors += 1;
print("j6 ok");

// J7: a state word already 1 is LEFT ALONE even when the tallies
// say the game is over.
stage(m, 3, 0, 3, 0, 2, 1, 1);
pop_over(m, 0x253EC, 1);
pop_over(m, 0x253EC, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j7");
want(h::rd16(m, STATE), 1, "j7 a state word of 1 is left alone");
vectors += 1;
print("j7 ok");

print("diff_251de: " + vectors + " vectors ok");
