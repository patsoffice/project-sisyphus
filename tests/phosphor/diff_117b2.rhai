// diff_117b2.rhai - ROM-vs-C differential for $117B2, the main
// loop, ported as sis_main_boot and sis_main_frame. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_117b2.rhai \
//     --machine marblemadness <roms>
//
// The cartridge's top level: a prologue that clears three bytes,
// runs the cold boot and arms the state machine, then a body
// that runs forever.
//
// IT IS AN INFINITE LOOP, so it is pinned in two pieces: the
// prologue and one pass of the body. The port splits the same
// way, a boot and a frame, with sis_main_loop the only thing
// that never returns, because a C routine that never returns
// cannot be entered by a fixture and left again.
//
// AND BOTH PIECES ARE ENTERED BY SYMBOL. Atari's body begins at
// $11804, eighty-two bytes past the entry, where substitute.py's
// six-byte JMP does not reach: entering there would run the
// ROM's own body in the patched image and compare Atari with
// Atari.
//
// SO IS EVERY CALLEE NOW, and $1464A was the last address here.
// All eight are ports, this loop is their only caller, and our C
// calls each one directly, so not one of the ROM entries is ever
// reached in the patched image: a break at an address waits for a
// call that does not come and the watchdog resets the board.
//
// THE REGISTER STAGING IS GONE WITH IT. Atari's body reaches
// three cells through A2, A3 and A4, which the prologue loads;
// ours names them, so a fixture that set those registers would
// be describing the ROM's addressing rather than the routine.
//
// THREE COUNTDOWNS, ALL OFF BY ONE IN DIFFERENT WAYS:
//
//   $400768  a WORD tested before and after. Already negative
//            and it is left alone; stepping onto -1 fires sound
//            $13 and sets bit 2 of $40076A. J2 and J3.
//   $4003B2  a BYTE that, when it steps onto zero, bumps
//            $4003B4 - and when it is ALREADY zero the coin
//            path runs instead. J4 and J5.
//   $4003B8  a word that calls $100E0 only on the step that
//            lands it on zero, not on every step. J7.
//
// $4003B4 IS COMPARED SIGNED AGAINST 8 and the branch is `ble`,
// so 8 itself does NOT trip it and 9 does. J6 sits on both.
//
// THE FRAME WAIT RUNS TWICE WHEN $400016 IS CLEAR and once when
// it is set, with $40039A set between them. J8 counts the calls.
//
// Everything the body calls has its own differential or is
// witnessed: $1101E, $158AC, $100E0, $13A98, $26F3E and $28DEA
// are all stepped over, which is also what keeps the fixture
// from being eaten by the state machine.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// The two halves of the port, and the five callees that are ports
// themselves. A Rhai `fn` sees no outer binding, so run_body takes
// what it needs as parameters.
let SYM_BOOT = m.address(0, "sis_main_boot");
let SYM_FRAME = m.address(0, "sis_main_frame");
let SYM_SCREEN = m.address(0, "sis_boot_screen");
let SYM_CUE = m.address(0, "sis_sound_request");
let SYM_RAND = m.address(0, "sis_rand");
let SYM_BUILD = m.address(0, "sis_display_build");
let SYM_WAIT = m.address(0, "sis_frame_wait");
// $11452 JOINED THE LIST. Its caller is a port and calls it directly,
// so a break at the ROM entry waits for a call that never comes and
// the watchdog resets the board instead.
let SYM_SETUP = m.address(0, "sis_attract_step");
// AND $1464A LAST, for the same reason and found the same way: J0 ran
// the prologue into a break at the ROM entry, the call went to our C
// instead, and the board reset in frame 61 with an address error out of
// the watchdog's handler.
let SYM_INIT = m.address(0, "sis_boot_init");
for sym in [SYM_BOOT, SYM_FRAME, SYM_SCREEN, SYM_CUE, SYM_RAND,
            SYM_BUILD, SYM_WAIT, SYM_SETUP, SYM_INIT] {
    if sym == () {
        throw "117b2: a symbol this script breaks on did not resolve, " +
            "so its vectors would stop at addresses nothing executes";
    }
}

const SND = 0x400768;
const ATT = 0x4003B2;
const CNT = 0x4003B4;
const DRAIN = 0x4003B8;
const HEART = 0x4003F0;
const FLAGS = 0x40076A;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn s16(v) {
    if v > 32767 { v - 65536 } else { v }
}

// Step over the call at `entry`, handing back its first pushed
// long. Callers that push nothing get a meaningless answer and
// ignore it.
fn pop_over(m, entry) {
    m.run_until(0, entry, 200000);
    let sp = m.regs(0)["A7"];
    let arg = h::rd32(m, sp + 4);

    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
    arg
}

// Step over the call the machine is ALREADY parked on, without
// running first. pop_over runs forward to find its target, so
// using it on the address already under the PC would execute the
// call instead of skipping it - and for a frame wait under a
// masked fixture that means spinning until the watchdog fires.
fn pop_here(m) {
    let sp = m.regs(0)["A7"];

    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
}

// Staging comes in two steps because the watchdog budget has to
// be recycled BEFORE anything is poked: a reset clears work RAM,
// so a recycle after staging would wipe the fixture. `stage`
// recycles and lays down every cell the body branches on; a
// caller pokes whatever else it watches; `run_body` then runs it
// to its first callee.
//
// Every gating cell goes in on every pass, because a recycle
// between two passes of the same vector would otherwise leave
// the second one reading a zeroed cell and taking another path.
fn stage(m, snd, att, cnt, drain, gate) {
    h::budget(m, 5);
    h::poke16(m, 0x400768, snd & 0xFFFF);
    h::poke8(m, 0x4003B2, att & 0xFF);
    h::poke8(m, 0x4003B4, cnt & 0xFF);
    h::poke16(m, 0x4003B8, drain & 0xFFFF);
    h::poke32(m, 0x400010, gate);
}

fn run_body(m, frame) {
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", frame);
    pop_over(m, m.address(0, "sis_game_step"));
}

h::arm_trap(m);

// J0: the prologue clears its three bytes before the cold boot
// is even called.
h::budget(m, 0);
h::poke8(m, 0x4003F4, 0x5A);
h::poke8(m, 0x4003F2, 0x5A);
h::poke8(m, 0x4003F0, 0x5A);
h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", SYM_BOOT);
m.run_until(0, SYM_INIT, 20000);
h::check_clean(m, "j0");
want(h::rd16(m, 0x4003F4) / 0x100, 0, "j0 the prologue clears $4003F4");
want(h::rd16(m, 0x4003F2) / 0x100, 0, "j0 and $4003F2");
want(h::rd16(m, HEART) / 0x100, 0, "j0 and the heartbeat byte");
vectors += 1;
print("j0 ok");

// J1: past the cold boot, it arms both state words and clears
// the two beside them.
h::poke16(m, 0x400390, 0x5A5A);
h::poke16(m, 0x400394, 0x5A5A);
h::poke16(m, 0x400392, 0x5A5A);
h::poke8(m, 0x4003E4, 0x5A);
pop_here(m);
m.run_until(0, SYM_SETUP, 20000);
h::check_clean(m, "j1");
want(h::rd16(m, 0x400390), 1, "j1 the attract word is armed");
want(h::rd16(m, 0x400394), 1, "j1 and the round word");
want(h::rd16(m, 0x400392), 0, "j1 and $400392 is cleared");
want(h::rd16(m, 0x4003E4) / 0x100, 0, "j1 and $4003E4 with it");
vectors += 1;
print("j1 ok");

// J2: the body bumps the heartbeat and clears the two counters
// the handler owns, and a sound word already negative is left
// alone - no decrement, no sound.
stage(m, 0xFFFF, 1, 0, 0, 7);
h::poke8(m, HEART, 0x10);
h::poke8(m, 0x400016, 0x5A);
h::poke8(m, 0x400014, 0x5A);
run_body(m, SYM_FRAME);
m.run_until(0, SYM_WAIT, 200000);
h::check_clean(m, "j2");
want(h::rd16(m, HEART) / 0x100, 0x11, "j2 the body bumps the heartbeat");
want(h::rd16(m, 0x400016) / 0x100, 0, "j2 and clears $400016");
want(h::rd16(m, 0x400014) / 0x100, 0, "j2 and $400014");
want(s16(h::rd16(m, SND)), -1, "j2 a negative sound word is left alone");
vectors += 1;
print("j2 ok");

// J3: a sound word of 0 steps onto -1, which fires sound $13
// and sets bit 2 of $40076A. One short of that - a word of 1 -
// only decrements.
stage(m, 1, 2, 0, 0, 7);
h::poke8(m, FLAGS, 0);
run_body(m, SYM_FRAME);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, SND), 0, "j3 a word of 1 just decrements");
want(h::rd16(m, FLAGS) / 0x100, 0, "j3 and fires nothing");
stage(m, 0, 2, 0, 0, 7);
h::poke8(m, FLAGS, 0);
run_body(m, SYM_FRAME);
let snd = pop_over(m, SYM_CUE);
want(snd, 0x13, "j3 stepping onto -1 fires sound $13");
m.run_until(0, SYM_WAIT, 200000);
want(s16(h::rd16(m, SND)), -1, "j3 and the word lands on -1");
want(h::rd16(m, FLAGS) / 0x100, 4, "j3 and bit 2 of $40076A is set");
vectors += 1;
print("j3 ok");

// J4: a non-zero $4003B2 counts down, and the step onto zero is
// what bumps $4003B4.
stage(m, 0xFFFF, 2, 0, 0, 7);
run_body(m, SYM_FRAME);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, ATT) / 0x100, 1, "j4 $4003B2 counts down");
want(h::rd16(m, CNT) / 0x100, 0, "j4 and does not bump $4003B4 yet");
stage(m, 0xFFFF, 1, 0, 0, 7);
run_body(m, SYM_FRAME);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, ATT) / 0x100, 0, "j4 the step onto zero");
want(h::rd16(m, CNT) / 0x100, 1, "j4 bumps $4003B4");
vectors += 1;
print("j4 ok");

// J5: with $4003B2 already zero the coin path runs instead. The
// low three bits of $400010 gate it; clear, it asks $158AC with
// a 7 and then branches on the ANSWER - which the fixture has to
// supply, since the call is stepped over. Zero bumps $4003B4.
stage(m, 0xFFFF, 0, 0, 0, 0);
run_body(m, SYM_FRAME);
let coin = pop_over(m, SYM_CUE);
want(coin, 7, "j5 the coin path asks $158AC with a 7");
m.set_reg(0, "d0", 0);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, CNT) / 0x100, 1, "j5 a zero answer bumps $4003B4");
want(h::rd16(m, ATT) / 0x100, 0, "j5 leaving $4003B2 alone");

// And a NON-zero answer goes the other way: $4003B2 is set to 4
// and $4003B4 is left where it was.
stage(m, 0xFFFF, 0, 0, 0, 0);
run_body(m, SYM_FRAME);
pop_over(m, SYM_CUE);
m.set_reg(0, "d0", 1);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, ATT) / 0x100, 4, "j5 a non-zero answer sets $4003B2 to 4");
want(h::rd16(m, CNT) / 0x100, 0, "j5 and bumps nothing");
// AND IT IS THE LOW THREE BITS, not the low byte: a gate of 8 has
// zero in all three and the coin path must still run. Every vector
// above stages 0 or 7, which a byte mask reads the same way, and a
// teeth test caught exactly that.
stage(m, 0xFFFF, 0, 0, 0, 8);
run_body(m, SYM_FRAME);
let coin8 = pop_over(m, SYM_CUE);
want(coin8, 7, "j5 a gate of 8 still reaches the coin path");
m.set_reg(0, "d0", 0);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, CNT) / 0x100, 1, "j5 and bumps $4003B4 with it");

// A bit INSIDE the mask shuts it off, which is the other half. BOTH
// bytes have to be checked: a coin path that ran would leave one of
// them changed whichever way the answer went, where checking only the
// count passes on a non-zero answer.
stage(m, 0xFFFF, 0, 0, 0, 1);
run_body(m, SYM_FRAME);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, CNT) / 0x100, 0, "j5 but a gate of 1 reaches nothing");
want(h::rd16(m, ATT) / 0x100, 0, "j5 and leaves $4003B2 alone");
vectors += 1;
print("j5 ok");

// J6: $4003B4 is compared SIGNED against 8 with a `ble`, so 8
// does not trip and 9 does. Tripping calls $100E0 and clears
// both bytes. $4003B2 is staged at 2 so its own countdown does
// not bump the very byte under test.
stage(m, 0xFFFF, 2, 8, 0, 7);
run_body(m, SYM_FRAME);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, CNT) / 0x100, 8, "j6 a count of 8 does not trip");
stage(m, 0xFFFF, 2, 9, 0, 7);
run_body(m, SYM_FRAME);
pop_over(m, SYM_SCREEN);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, CNT) / 0x100, 0, "j6 a count of 9 trips and clears it");
want(h::rd16(m, ATT) / 0x100, 0, "j6 and clears $4003B2 with it");
// AND THE COMPARE IS SIGNED, which only a high byte can show: $80 is
// -128 and must not trip, where an unsigned read of 128 would. The 8
// and 9 above sit on the boundary and agree either way.
stage(m, 0xFFFF, 2, 0x80, 0, 7);
run_body(m, SYM_FRAME);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, CNT) / 0x100, 0x80, "j6 a count of $80 does not trip");
vectors += 1;
print("j6 ok");

// J7: the drain calls $100E0 only on the step that lands it on
// zero. A drain of 2 steps to 1 and calls nothing.
stage(m, 0xFFFF, 2, 0, 2, 7);
run_body(m, SYM_FRAME);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, DRAIN), 1, "j7 a drain of 2 steps to 1");
stage(m, 0xFFFF, 2, 0, 1, 7);
run_body(m, SYM_FRAME);
pop_over(m, SYM_SCREEN);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, DRAIN), 0, "j7 and the step onto zero calls $100E0");
vectors += 1;
print("j7 ok");

// J8: the frame wait runs TWICE when $400016 is clear, with
// $40039A set between the two. The body clears $400016 itself,
// so the only way to see one wait is to set it after that - the
// handler's job on a live board.
stage(m, 0xFFFF, 2, 0, 0, 7);
h::poke8(m, 0x40039A, 0);
run_body(m, SYM_FRAME);
let bound = pop_over(m, SYM_RAND);
want(bound, 0x100, "j8 the random is asked for $100");
pop_over(m, SYM_BUILD);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, 0x40039A) / 0x100, 0, "j8 the first wait comes before $40039A");
pop_here(m);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, 0x40039A) / 0x100, 1, "j8 and the second after it is set");
vectors += 1;
print("j8 ok");

// J9: AND ONE WAIT WHEN THE TICK IS SET. The body clears the tick at
// its top, so the only way to see this is to set it after the state
// machine has been stepped over - which is the handler's job on a
// live board. The latch is then already written when the single wait
// is reached, and nothing follows it.
stage(m, 0xFFFF, 2, 0, 0, 7);
h::poke8(m, 0x40039A, 0);
run_body(m, SYM_FRAME);
h::poke8(m, 0x400016, 1);
pop_over(m, SYM_RAND);
pop_over(m, SYM_BUILD);
m.run_until(0, SYM_WAIT, 200000);
want(h::rd16(m, 0x40039A) / 0x100, 1,
     "j9 with the tick set the latch is written before the one wait");
pop_here(m);
let twice = true;
try { m.run_until(0, SYM_WAIT, 60); } catch { twice = false; }
if twice {
    throw "j9: a second wait ran with the tick set, so the first one " +
        "is not gated on it";
}
vectors += 1;
print("j9 ok");

vectors += 1;   // the seven symbols resolved, checked at the head

print("diff_117b2: " + vectors + " vectors ok");
