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
// $253EC IS PORTED NOW, so what gets stepped over is
// sis_player_step: our $251DE reaches it as a C call and the patched
// entry at $253EC is executed by nothing, which this script learned
// the hard way - it ran off to $402000 and faulted on a line-F
// opcode. Its argument is still the witness. The rest - $1BBAA,
// $17934, $1BAB2, $1CC62, $1B9CC, $158AC and $285B0 - all have their
// own differentials and are stepped over too. $2822E is NOT among them
// any more: J6 and J8 run into it rather than over it, because it is
// ours and it never returns.

import "mach" as h;

// THE PATCHED SET, SINCE $251DE IS SUBSTITUTED. On the stock set every
// assertion below would be about Atari's code and this script would
// compare it with itself.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// SIX OF THE CALLEES ARE PORTS AND ARE STOPPED AT BY SYMBOL. $17934,
// $1BAB2, $1CC62, $1B9CC, $158AC and $285B0 were all substituted before
// this routine was, so sis_players_watch calls them as C functions and
// their ROM entries are never reached: stepping over the addresses
// would wait for calls that no longer happen. The arguments are still
// on the stack, this ABI passing them there, so pop_over reads them the
// same way. $1BBAA and $253EC are Atari's still and keep their
// addresses.
//
// $2822E IS OURS NOW, which is why SYM_DEAD below is a symbol and not an
// address. The deadman is sis_deadman in src/sysctl.c, and it is the one
// port with no shim and no entry patch - four bytes cannot hold a
// six-byte JMP - so there is no $2822E for this script to wait at. The
// three vectors that reach the deadman waited on the ROM address until
// the port landed, and timed out into a watchdog reset when it did.
let SYM_PICK = m.address(0, "sis_respawn_pick");
let SYM_QUERY = m.address(0, "sis_query_point");
let SYM_GROUND = m.address(0, "sis_ground");
let SYM_TRACK = m.address(0, "sis_screen_track");
let SYM_SOUND = m.address(0, "sis_sound_request");
let SYM_AWARD = m.address(0, "sis_award");
let SYM_STEP = m.address(0, "sis_player_step");
let SYM_DEAD = m.address(0, "sis_deadman");
if SYM_PICK == () || SYM_QUERY == () || SYM_GROUND == ()
   || SYM_TRACK == () || SYM_SOUND == () || SYM_AWARD == ()
   || SYM_STEP == () || SYM_DEAD == () {
    throw "251de: a ported callee did not resolve, so the respawn arm " +
        "would read as no calls at all";
}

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
    // $1BBAA is the first thing it calls, before the walk. IT IS OURS
    // NOW, so the stop names the port: $251DE is substituted too, which
    // makes the call an ordinary C call inside our own code and leaves
    // the patched entry at $1BBAA unreached. Naming the ROM address
    // here stopped the script with a line-F fault at the plant's trap.
    pop_over(m, m.address(0, "sis_mark_regions"), 0);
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
let a1 = pop_over(m, SYM_STEP, 1);
want(a1[0], P0, "j1 the first slot reaches $253EC");
let a2 = pop_over(m, SYM_STEP, 1);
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
pop_over(m, SYM_STEP, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j1b");
want(h::rd16(m, STATE), 3, "j1 one of each ends the game");
vectors += 1;
print("j1b ok");

// J2: a +0x18 of 3 is the OTHER tally. Both finished means every
// player is done, which is the other way to the same word.
stage(m, 3, 0, 3, 0, 2, 1, 0);
pop_over(m, SYM_STEP, 1);
pop_over(m, SYM_STEP, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j2");
want(h::rd16(m, STATE), 3, "j2 two finished slots end it too");
vectors += 1;
print("j2 ok");

// J3: a word past $EC at a level that is not 4 respawns. $17934
// is the first call past the gate, so reaching it is the
// witness.
stage(m, 1, 0x100, 3, 0, 2, 1, 0);
pop_over(m, SYM_STEP, 1);
let r3 = pop_over(m, SYM_PICK, 1);
want(r3[0], P0, "j3 a word past $EC respawns off level 4");

// And a word of 0 is skipped at that same level, which is what
// makes this a threshold rather than a window.
stage(m, 1, 0, 3, 0, 2, 1, 0);
pop_over(m, SYM_STEP, 1);
pop_over(m, SYM_STEP, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j3 a word of 0 is skipped");
vectors += 1;
print("j3 ok");

// J4: level 4 inverts it. The same $100 word is now SKIPPED, and
// a word below -8 - which every other level skips - goes
// through.
stage(m, 1, 0x100, 3, 0, 2, 4, 0);
pop_over(m, SYM_STEP, 1);
pop_over(m, SYM_STEP, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j4 level 4 skips a word past $EC");
stage(m, 1, 0xFFF0, 3, 0, 2, 4, 0);
pop_over(m, SYM_STEP, 1);
let r4 = pop_over(m, SYM_PICK, 1);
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
pop_over(m, SYM_STEP, 1);
pop_over(m, SYM_PICK, 1);
pop_over(m, SYM_QUERY, 1);
pop_over(m, SYM_GROUND, 1);
pop_over(m, SYM_TRACK, 2);
let snd = pop_over(m, SYM_SOUND, 1);
want(snd[0], 0x3C, "j5 the respawn rings sound $3C");
want(h::rd16(m, P0 + 0x6A), 1, "j5 a score under 5 floors at 1");
want(h::rd16(m, P0 + 0x6C) / 0x100, 0, "j5 and +0x6C is cleared");
want(h::rd16(m, P0 + 0x6E) / 0x100, 0, "j5 and +0x6E with it");
let aw = pop_over(m, SYM_AWARD, 2);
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
m.run_until(0, SYM_DEAD, 200000);
h::check_clean(m, "j6 a score over $190 reaches the deadman");
vectors += 1;
print("j6 ok");

// J7: a state word already 1 is LEFT ALONE even when the tallies
// say the game is over.
stage(m, 3, 0, 3, 0, 2, 1, 1);
pop_over(m, SYM_STEP, 1);
pop_over(m, SYM_STEP, 1);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j7");
want(h::rd16(m, STATE), 1, "j7 a state word of 1 is left alone");
vectors += 1;
print("j7 ok");

// J8 TO J17 EXIST BECAUSE OF A TEETH RUN. Everything above witnesses
// WHICH CALLEE IS REACHED WITH WHAT, and that turns out to say very
// little about the walk: sixteen deliberate breakages passed it,
// including the row threshold off by one in either direction, the row
// read unsigned, the slot-count gate removed, the settle test removed,
// mode 5 dropped, the respawn position unshifted or swapped, the tile
// cells cleared rather than set, the timer paying four instead of five,
// and the game-over test losing its second tally. These arms assert the
// state the walk leaves and the calls it does NOT make.

// Did a run reach `stop` before it reached the trap? The trap is where
// a finished walk lands, so a pc of `stop` means the call happened and
// a pc of $400160 means it did not.
//
// THE PORT IS STEPPED OVER ON THE WAY, and it has to be: the chain
// below sis_player_step divides by something in the slot and a fixture
// slot of mostly zeros takes a zero-divide trap inside it. That trap is
// how this script reported the substitution: three `run_until` lists
// still named the ROM entry at $253EC, which our $251DE no longer
// reaches, so the step-over stopped stopping and the fixture ran into
// the divide at $34F54. The arms below stage status 1, which is
// the one status that reaches it and then carries on.
fn reached(m, step, stop) {
    loop {
        m.run_until(0, [stop, step, 0x400160], 200000);
        let at = m.pc(0);
        if at == stop { return true; }
        if at == 0x400160 { return false; }
        pop_here(m);
    }
}

// J8: THE DEADMAN THRESHOLD IS AN INEQUALITY. $190 exactly does not
// take it and $191 does, which J6 above cannot tell apart.
stage(m, 1, 0, 1, 0, 2, 1, 0);
h::poke16(m, P0 + 0x6A, 0x190);
if reached(m, SYM_STEP, SYM_DEAD) {
    throw "j8: a clock of exactly $190 took the deadman";
}
stage(m, 1, 0, 1, 0, 2, 1, 0);
h::poke16(m, P0 + 0x6A, 0x191);
m.run_until(0, [SYM_DEAD, SYM_STEP, 0x400160], 200000);
if m.pc(0) != SYM_DEAD {
    throw "j8: a clock of $191 did not take the deadman first";
}
vectors += 2;
print("j8 ok");

// J9: AN IDLE SLOT IS NOT HANDED TO $253EC AT ALL. J0 runs two of them
// to the end without looking, so a walk that called it for every slot
// passed.
stage(m, 0, 0, 0, 0, 2, 1, 0);
if reached(m, SYM_STEP, SYM_STEP) {
    throw "j9: an idle slot was handed to $253EC";
}
vectors += 1;
print("j9 ok");

// J10: THE RESPAWN NEEDS EXACTLY TWO SLOTS. One player with a fallen
// marble is left where it is.
stage(m, 1, 0x100, 0, 0, 1, 1, 0);
if reached(m, SYM_STEP, SYM_PICK) {
    throw "j10: a single player's fall respawned";
}
vectors += 1;
print("j10 ok");

// J11: THE ROW THRESHOLD, ON BOTH SIDES OF ITSELF. $EC is skipped and
// $ED is taken, off level 4.
stage(m, 1, 0xEC, 3, 0, 2, 1, 0);
if reached(m, SYM_STEP, SYM_PICK) {
    throw "j11: a row of exactly $EC respawned";
}
stage(m, 1, 0xED, 3, 0, 2, 1, 0);
if !reached(m, SYM_STEP, SYM_PICK) {
    throw "j11: a row of $ED did not respawn";
}
vectors += 2;
print("j11 ok");

// J12: the same on level 4's own side. -8 is skipped and -9 is taken.
stage(m, 1, 0xFFF8, 3, 0, 2, 4, 0);
if reached(m, SYM_STEP, SYM_PICK) {
    throw "j12: a row of exactly -8 respawned at level 4";
}
stage(m, 1, 0xFFF7, 3, 0, 2, 4, 0);
if !reached(m, SYM_STEP, SYM_PICK) {
    throw "j12: a row of -9 did not respawn at level 4";
}
vectors += 2;
print("j12 ok");

// J13: AND THE ROW IS SIGNED. $FFF0 off level 4 is -16, which is not
// past $EC; read as an unsigned 65520 it would respawn every frame.
stage(m, 1, 0xFFF0, 3, 0, 2, 1, 0);
if reached(m, SYM_STEP, SYM_PICK) {
    throw "j13: a negative row respawned off level 4";
}
vectors += 1;
print("j13 ok");

// J14: a settled slot stays put however far it has fallen, and mode 5
// is one of the three that do not.
stage(m, 1, 0x100, 3, 0, 2, 1, 0);
h::poke8(m, P0 + 0x36, 2);
if reached(m, SYM_STEP, SYM_PICK) {
    throw "j14: a settled slot respawned";
}
stage(m, 1, 0x100, 3, 0, 2, 1, 0);
h::poke8(m, P0 + 0x1A, 5);
if !reached(m, SYM_STEP, SYM_PICK) {
    throw "j14: a slot in mode 5 did not respawn";
}
stage(m, 1, 0x100, 3, 0, 2, 1, 0);
h::poke8(m, P0 + 0x1A, 3);
if reached(m, SYM_STEP, SYM_PICK) {
    throw "j14: a slot in mode 3 respawned";
}
vectors += 3;
print("j14 ok");

// J15: WHAT THE RESPAWN WRITES INTO THE SLOT. The two search cells go
// in shifted left sixteen and in their own order, the tile pair is set
// to $FFFF rather than cleared, the region comes from the search, the
// three velocity longs and the two trail entries are cleared, and the
// loss is counted. Every callee is stepped over so none of them can be
// what wrote these.
stage(m, 1, 0x100, 3, 0, 2, 1, 0);
h::poke32(m, 0x400462, 0x11);
h::poke32(m, 0x400466, 0x22);
h::poke8(m, 0x400472, 0x33);
h::poke16(m, 0x400696, 0);
h::poke16(m, 0x400698, 0);
h::poke32(m, P0 + 0x00, 0x5A5A5A5A);
h::poke32(m, P0 + 0x04, 0x5A5A5A5A);
h::poke32(m, P0 + 0x08, 0x5A5A5A5A);
h::poke32(m, P0 + 0x22, 0x5A5A5A5A);
h::poke32(m, P0 + 0x26, 0x5A5A5A5A);
h::poke16(m, P0 + 0xD2, 7);
h::poke16(m, P0 + 0x6A, 20);
pop_over(m, SYM_STEP, 1);
pop_over(m, SYM_PICK, 1);
pop_over(m, SYM_QUERY, 1);
pop_over(m, SYM_GROUND, 1);
pop_over(m, SYM_TRACK, 2);
pop_over(m, SYM_SOUND, 1);
pop_over(m, SYM_AWARD, 2);
pop_over(m, SYM_STEP, 1);
m.run_until(0, [0x400160], 200000);
h::check_clean(m, "j15");
want(h::rd32(m, P0 + 0x0C), 0x110000, "j15 the respawn x shifts up a word");
want(h::rd32(m, P0 + 0x10), 0x220000, "j15 and the y with it");
want(h::rd16(m, P0 + 0x1B) / 0x100, 0x33, "j15 the region comes from the search");
want(h::rd16(m, 0x400696), 0xFFFF, "j15 the tile x is set, not cleared");
want(h::rd16(m, 0x400698), 0xFFFF, "j15 and the tile y with it");
want(h::rd32(m, P0 + 0x00), 0, "j15 the first velocity long is cleared");
want(h::rd32(m, P0 + 0x04), 0, "j15 the second");
want(h::rd32(m, P0 + 0x08), 0, "j15 the third");
want(h::rd32(m, P0 + 0x22), 0, "j15 the second trail entry");
want(h::rd32(m, P0 + 0x26), 0, "j15 the third");
want(h::rd16(m, P0 + 0xD2), 8, "j15 the loss is counted");
want(h::rd16(m, P0 + 0x6A), 15, "j15 and the clock pays five");
vectors += 12;
print("j15 ok");

// J16: the clock floor fires BELOW zero and not at it. Five exactly
// leaves zero standing.
stage(m, 1, 0x100, 3, 0, 2, 1, 0);
h::poke16(m, P0 + 0x6A, 5);
pop_over(m, SYM_STEP, 1);
pop_over(m, SYM_PICK, 1);
pop_over(m, SYM_QUERY, 1);
pop_over(m, SYM_GROUND, 1);
pop_over(m, SYM_TRACK, 2);
pop_over(m, SYM_SOUND, 1);
pop_over(m, SYM_AWARD, 2);
pop_over(m, SYM_STEP, 1);
m.run_until(0, [0x400160], 200000);
want(h::rd16(m, P0 + 0x6A), 0, "j16 a clock of five lands on zero");
vectors += 1;
print("j16 ok");

// J17: THE GAME-OVER WORD NEEDS BOTH TALLIES. One idle slot and one
// that falls through every test leaves the idle tally at one, which is
// the slot count less one - and the word stays put, because the
// finished tally is zero.
stage(m, 0, 0, 1, 0, 2, 1, 0);
pop_over(m, SYM_STEP, 1);
m.run_until(0, [0x400160], 200000);
h::check_clean(m, "j17");
want(h::rd16(m, STATE), 0,
     "j17 an idle tally of count less one cannot end it alone");
vectors += 1;
print("j17 ok");

print("diff_251de: " + vectors + " vectors ok");
