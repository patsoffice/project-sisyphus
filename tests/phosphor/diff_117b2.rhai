// diff_117b2.rhai - ROM-vs-C differential for $117B2, the main
// loop, ported as sis_117b2_boot and sis_117b2_frame. Throws on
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
// IT IS AN INFINITE LOOP, so it is pinned in two pieces. The
// prologue runs from the entry and stops at the cold boot's own
// jsr; the body is entered at its head, $11804, with A2, A3 and
// A4 staged the way the prologue leaves them. The port splits
// the same way, a boot and a frame, because a C routine that
// never returns cannot be a host vector either.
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

fn run_body(m) {
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "a2", 0x4003B2);
    m.set_reg(0, "a3", 0x4003B4);
    m.set_reg(0, "a4", 0x400768);
    m.set_reg(0, "pc", 0x11804);
    pop_over(m, 0x1101E);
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
m.set_reg(0, "pc", 0x117B2);
m.run_until(0, 0x117DC, 20000);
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
pop_over(m, 0x1464A);
m.run_until(0, 0x117FE, 20000);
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
run_body(m);
m.run_until(0, 0x28DEA, 200000);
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
run_body(m);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, SND), 0, "j3 a word of 1 just decrements");
want(h::rd16(m, FLAGS) / 0x100, 0, "j3 and fires nothing");
stage(m, 0, 2, 0, 0, 7);
h::poke8(m, FLAGS, 0);
run_body(m);
let snd = pop_over(m, 0x158AC);
want(snd, 0x13, "j3 stepping onto -1 fires sound $13");
m.run_until(0, 0x28DEA, 200000);
want(s16(h::rd16(m, SND)), -1, "j3 and the word lands on -1");
want(h::rd16(m, FLAGS) / 0x100, 4, "j3 and bit 2 of $40076A is set");
vectors += 1;
print("j3 ok");

// J4: a non-zero $4003B2 counts down, and the step onto zero is
// what bumps $4003B4.
stage(m, 0xFFFF, 2, 0, 0, 7);
run_body(m);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, ATT) / 0x100, 1, "j4 $4003B2 counts down");
want(h::rd16(m, CNT) / 0x100, 0, "j4 and does not bump $4003B4 yet");
stage(m, 0xFFFF, 1, 0, 0, 7);
run_body(m);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, ATT) / 0x100, 0, "j4 the step onto zero");
want(h::rd16(m, CNT) / 0x100, 1, "j4 bumps $4003B4");
vectors += 1;
print("j4 ok");

// J5: with $4003B2 already zero the coin path runs instead. The
// low three bits of $400010 gate it; clear, it asks $158AC with
// a 7 and then branches on the ANSWER - which the fixture has to
// supply, since the call is stepped over. Zero bumps $4003B4.
stage(m, 0xFFFF, 0, 0, 0, 0);
run_body(m);
let coin = pop_over(m, 0x158AC);
want(coin, 7, "j5 the coin path asks $158AC with a 7");
m.set_reg(0, "d0", 0);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, CNT) / 0x100, 1, "j5 a zero answer bumps $4003B4");
want(h::rd16(m, ATT) / 0x100, 0, "j5 leaving $4003B2 alone");

// And a NON-zero answer goes the other way: $4003B2 is set to 4
// and $4003B4 is left where it was.
stage(m, 0xFFFF, 0, 0, 0, 0);
run_body(m);
pop_over(m, 0x158AC);
m.set_reg(0, "d0", 1);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, ATT) / 0x100, 4, "j5 a non-zero answer sets $4003B2 to 4");
want(h::rd16(m, CNT) / 0x100, 0, "j5 and bumps nothing");
vectors += 1;
print("j5 ok");

// J6: $4003B4 is compared SIGNED against 8 with a `ble`, so 8
// does not trip and 9 does. Tripping calls $100E0 and clears
// both bytes. $4003B2 is staged at 2 so its own countdown does
// not bump the very byte under test.
stage(m, 0xFFFF, 2, 8, 0, 7);
run_body(m);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, CNT) / 0x100, 8, "j6 a count of 8 does not trip");
stage(m, 0xFFFF, 2, 9, 0, 7);
run_body(m);
pop_over(m, 0x100E0);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, CNT) / 0x100, 0, "j6 a count of 9 trips and clears it");
want(h::rd16(m, ATT) / 0x100, 0, "j6 and clears $4003B2 with it");
vectors += 1;
print("j6 ok");

// J7: the drain calls $100E0 only on the step that lands it on
// zero. A drain of 2 steps to 1 and calls nothing.
stage(m, 0xFFFF, 2, 0, 2, 7);
run_body(m);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, DRAIN), 1, "j7 a drain of 2 steps to 1");
stage(m, 0xFFFF, 2, 0, 1, 7);
run_body(m);
pop_over(m, 0x100E0);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, DRAIN), 0, "j7 and the step onto zero calls $100E0");
vectors += 1;
print("j7 ok");

// J8: the frame wait runs TWICE when $400016 is clear, with
// $40039A set between the two. The body clears $400016 itself,
// so the only way to see one wait is to set it after that - the
// handler's job on a live board.
stage(m, 0xFFFF, 2, 0, 0, 7);
h::poke8(m, 0x40039A, 0);
run_body(m);
pop_over(m, 0x13A98);
pop_over(m, 0x26F3E);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, 0x40039A) / 0x100, 0, "j8 the first wait comes before $40039A");
pop_here(m);
m.run_until(0, 0x28DEA, 200000);
want(h::rd16(m, 0x40039A) / 0x100, 1, "j8 and the second after it is set");
vectors += 1;
print("j8 ok");

print("diff_117b2: " + vectors + " vectors ok");
