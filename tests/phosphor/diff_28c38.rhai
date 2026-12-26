// diff_28c38.rhai - ROM-vs-C differential for $28C38, one tick of the
// bonus countdown, ported as sis_timer_tick. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28c38.rhai \
//     --machine marblemadness <roms>
//
// A THREE-STAGE CLOCK IN SIX BYTES: a seconds word at +$0, a
// prescaler at +$2 that reloads 9, and one at +$4 that reloads 5.
// Six calls carry the +$4 stage, ten of those carry +$2, and sixty
// calls therefore move the word by one, which at a call a frame is a
// second.
//
// THE RELOADS ARE 5 AND 9 AND THE STAGES ARE SIX AND TEN. Each stage
// is decremented and THEN tested with `bge`, so the carry happens on
// the call that takes it to -1 rather than to 0. Every off-by-one in
// here is one call of clock drift a second, so both boundaries are
// vectors in both directions.
//
// $FF IN +$4 IS A STOPPED CLOCK, not a count of 255: $28C3E tests for
// it before anything is decremented. The vector below pins that the
// byte is LEFT ALONE, which is what separates stopped from counting.
//
// THE ANSWER IS TWO BITS AND THEY ARE SET IN DIFFERENT PLACES. $28C72
// ors in 2 whenever the word moved; $28C6E ors in 1 only when the word
// now reads -1, and falls through to $28C72. So 3 is the expiring
// tick, 2 is an ordinary second, and 0 is the other fifty-nine calls.
// A port that returned 1 alone on expiry would pass a caller that only
// tests bit 0 and break the one that tests bit 1.
//
// THE RECORD IS STAGED IN SCRATCH RAM, not at either address the game
// uses, because the routine takes its pointer as an argument and this
// is about the arithmetic rather than about which timer it is.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE: $28C38 is substituted.
let m = open_lenient("marblemadness", "build/romset-mod");

const T = 0x401200;      // the staged record, below the planted stack

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Stage a timer and tick it once. Returns nothing; read the cells.
fn tick(m, secs, tenths, sixths) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke16(m, 0x401200, secs);
    h::poke8(m, 0x401202, tenths);
    h::poke8(m, 0x401203, 0x5A);      // +$3, which this routine must not touch
    h::poke8(m, 0x401204, sixths);
    h::poke8(m, 0x401205, 0x5A);      // +$5, likewise
    h::plant(m, 0x401280, 0x28C38, "28c38", 30, [0x401200]);
}

// THE ANSWER IS THE LOW BYTE OF D0, sign-extended to a long by $28C78
// and $28C7A. Only the two bits matter and both are in that byte, so
// the mask is what the callers read rather than the whole register.
fn answer(m) {
    return m.regs(0)["D0"] & 0xFF;
}

// ---- the stop sentinel ----

tick(m, 100, 9, 0xFF);
want(answer(m), 0, "28c38 a stopped clock answers 0");
want(m.read(0, 0x401204), 0xFF, "28c38 and its sixths byte is left alone");
want(m.read(0, 0x401202), 9, "28c38 and the tenths byte too");
want(h::rd16(m, 0x401200), 100, "28c38 and the seconds word");
vectors += 4;

// ---- the +$4 stage: six calls, not five ----

// 5 steps to 4 and carries nothing.
tick(m, 100, 9, 5);
want(m.read(0, 0x401204), 4, "28c38 sixths 5 steps to 4");
want(m.read(0, 0x401202), 9, "28c38 and does not carry");
want(answer(m), 0, "28c38 and answers 0");
vectors += 3;

// 0 is still a value it takes: it steps to -1 and THAT carries.
tick(m, 100, 9, 0);
want(m.read(0, 0x401204), 5, "28c38 sixths 0 carries and reloads 5");
want(m.read(0, 0x401202), 8, "28c38 and the tenths stage steps");
want(answer(m), 0, "28c38 a tenths step alone still answers 0");
vectors += 3;

// 1 steps to 0 and does NOT carry, which is the other side of that.
tick(m, 100, 9, 1);
want(m.read(0, 0x401204), 0, "28c38 sixths 1 steps to 0");
want(m.read(0, 0x401202), 9, "28c38 and 0 is not yet a carry");
vectors += 2;

// ---- the +$2 stage: ten of those, not nine ----

// Both prescalers at the bottom: the word moves.
tick(m, 100, 0, 0);
want(m.read(0, 0x401204), 5, "28c38 both stages reload");
want(m.read(0, 0x401202), 9, "28c38 tenths reloads 9");
want(h::rd16(m, 0x401200), 99, "28c38 and the seconds word steps");
want(answer(m), 2, "28c38 a second answers 2");
vectors += 4;

// Tenths at 1 with sixths carrying: steps to 0, no word movement.
tick(m, 100, 1, 0);
want(m.read(0, 0x401202), 0, "28c38 tenths 1 steps to 0");
want(h::rd16(m, 0x401200), 100, "28c38 and the word holds");
want(answer(m), 0, "28c38 and answers 0");
vectors += 3;

// ---- expiry ----

// The word reaching -1 is the expiring tick: both bits.
tick(m, 0, 0, 0);
want(h::rd16(m, 0x401200), 0xFFFF, "28c38 the word reaches -1");
want(answer(m), 3, "28c38 the expiring tick answers 3");
vectors += 2;

// One second above that is an ordinary tick.
tick(m, 1, 0, 0);
want(h::rd16(m, 0x401200), 0, "28c38 1 steps to 0");
want(answer(m), 2, "28c38 reaching 0 is not expiry");
vectors += 2;

// AND BELOW -1 IT IS NOT EXPIRY EITHER, because the test is an
// equality against -1 and not a sign test. $28C6A is `cmp.w` with
// `bne`, so a word already past -1 keeps counting and answers 2.
tick(m, 0xFFFF, 0, 0);
want(h::rd16(m, 0x401200), 0xFFFE, "28c38 -1 steps to -2");
want(answer(m), 2, "28c38 and -2 is not the expiring tick");
vectors += 2;

// ---- the reserved bytes ----

tick(m, 100, 0, 0);
want(m.read(0, 0x401203), 0x5A, "28c38 leaves +$3 alone");
want(m.read(0, 0x401205), 0x5A, "28c38 leaves +$5 alone");
vectors += 2;

print("diff_28c38 ok: " + vectors + " vectors - both prescaler " +
      "boundaries, the stop sentinel, the two answer bits and the " +
      "two reserved bytes");
