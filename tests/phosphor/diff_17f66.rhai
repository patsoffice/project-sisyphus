// diff_17f66.rhai - ROM-vs-C differential for $17F66, the
// marble driver, ported as sis_roll_accel. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_17f66.rhai \
//     --machine marblemadness <roms>
//
// One slot in, and which of FOUR paths it takes is the whole
// routine: dead, attract, steered, or falling.
//
// A +0x18 of 2 or 3 returns IMMEDIATELY, before even the
// dampener. J0 pins that by leaving a slot that every other
// path would move.
//
// THE ATTRACT MODE WORD AT $400390 OUTRANKS EVERYTHING below
// it: when it is 1 the chaser at $1815A drives the slot and
// this routine does nothing else, not even dampen. J1 takes it.
//
// THE STEER PATH IS GATED BY A LIST, not a range: +0x58 must be
// 0 or one of nine scattered mode bytes, and anything else
// falls through to the drop. J2 steers on 0 and J6 drops on a
// byte just outside the list.
//
// THE AXES ARE CROSSED AND ONE IS NEGATED: $4006A8 drives the
// FIRST velocity long and $4006AA the second, negated, each
// times $160. Swapping them or dropping the neg leaves a slot
// that still moves, just wrongly, so J2 uses two distinct
// values and checks both signs.
//
// A +0x1A of 1 or 5 RESCALES both axes by $1F less +0x56, in
// word ops with an arithmetic shift, and on 5 alone that factor
// is floored at 4. J3 and J4 pin the two halves.
//
// $1815A and $180BE are stepped over, each having its own
// differential, and stepping over $180BE is itself what J5
// witnesses: the driver reads the pair in work RAM, not the
// record's own bytes. $26196 USED TO BE STEPPED OVER TOO and is
// not reached at all now; see the note on `drive` below.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $17F66 is substituted, so the entry
// patch has to be in the image under test.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const SLOT = 0x401E00;
const MODE = 0x400390;
const TWOP = 0x400396;
const OUTA = 0x4006AA;
const OUTB = 0x4006A8;
const SCRIPT = 0x401F00;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn s32(v) {
    if v > 2147483647 { v - 4294967296 } else { v }
}

// A quiet slot: no mode bytes set, velocities zero, and the two
// steering bytes distinct so a crossed axis shows.
fn stage(m, slot, c6, c7) {
    for k in 0..0x100 {
        h::poke8(m, slot + k, 0);
    }
    h::poke8(m, slot + 0xC6, c6 & 0xFF);
    h::poke8(m, slot + 0xC7, c7 & 0xFF);
    h::poke16(m, 0x400390, 0);
    h::poke16(m, 0x400396, 0);
    h::poke8(m, 0x4006AA, 0x5A);
    h::poke8(m, 0x4006A8, 0x5A);
}

fn start(m, slot) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x17F66);
}

fn step_over(m, entry) {
    m.run_until(0, entry, 200000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let a = h::rd32(m, sp + 4);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    a
}

// Stop at the trap unless we are standing on it already. OUR PORT TAIL
// CALLS WHERE THE ROM DID NOT: the chaser arm ends in `jmp $1815A`
// rather than the ROM's `jsr` and branch, so step_over pops the planted
// return itself and leaves the PC at the trap. Asking run_until for a PC
// it is already at runs on and faults ON the trap, which reads exactly
// like the routine having gone wrong.
fn finish(m, label) {
    if m.regs(0)["PC"] != 0x400160 {
        m.run_until(0, 0x400160, 200000);
    }
    h::check_clean(m, label);
}

// Run a steering case to its end and hand back the two velocity longs.
//
// $26196 IS NO LONGER STEPPED OVER, because it is no longer entered:
// sis_roll_accel calls the ported sis_speed_step directly and Atari's
// address is never reached, so the step-over that used to isolate this
// routine's writes would wait for a call that is not coming.
//
// LETTING THE LIMITER RUN CHANGES NOTHING HERE, which is why the
// expectations below did not move. Its two caps are $40000 and $50000
// and the largest velocity any group makes is $F40, so the clamp cannot
// fire; and its scoring block is gated on the record BEING one of the
// two real slots, which $401E00 is not.
fn drive(m, slot, label) {
    start(m, slot);
    finish(m, label);
    [s32(h::rd32(m, slot)), s32(h::rd32(m, slot + 4))]
}

h::arm_trap(m);

// J0: a +0x18 of 2 returns before anything, and so does 3. The
// slot is left steerable and falling, so every other path would
// have moved it.
stage(m, SLOT, 5, 7);
h::poke8(m, SLOT + 0x18, 2);
h::poke8(m, SLOT + 0x36, 1);
h::plant(m, 0x401280, 0x17F66, "j0", 200000, [SLOT]);
want(h::rd32(m, SLOT), 0, "j0 a dead slot is untouched");
want(h::rd32(m, SLOT + 8), 0, "j0 and does not even fall");
h::poke8(m, SLOT + 0x18, 3);
h::plant(m, 0x401280, 0x17F66, "j0b", 200000, [SLOT]);
want(h::rd32(m, SLOT + 8), 0, "j0 and 3 reads the same way");
// AND THE VELOCITIES WITH IT. This slot's class is 0, which steers, so
// a port testing only for 2 takes the steer arm here and leaves +$08
// alone either way: the check above cannot tell the two apart.
want(h::rd32(m, SLOT), 0, "j0 a status of 3 does not steer either");
want(h::rd32(m, SLOT + 4), 0, "j0 nor on the second axis");
vectors += 1;
print("j0 ok");

// J1: attract mode hands the slot to the chaser and ends there, so
// nothing this routine does itself is reached.
//
// THE CHASER IS NO LONGER STEPPED OVER, because it is no longer
// entered at Atari's address: $1815A is substituted and this routine
// calls the port directly. The step-over that was here waited for a
// call that is not coming, let the whole routine run, and faulted on
// the trap, which reads like the routine going wrong.
//
// SO THE SCRIPT IS STAGED INSTEAD, in two halves. An empty one returns
// at once and leaves everything alone, which rules out BOTH of this
// routine's own arms: the slot's class is 0, which steers, and its
// support state is 1, which would drop.
stage(m, SLOT, 5, 7);
h::poke16(m, MODE, 1);
h::poke8(m, SLOT + 0x36, 1);
h::poke8(m, SCRIPT, 0);
h::poke8(m, SCRIPT + 1, 0);
h::poke32(m, 0x400446, SCRIPT);
h::plant(m, 0x401280, 0x17F66, "j1", 200000, [SLOT]);
want(h::rd32(m, SLOT), 0, "j1 attract mode drives nothing else");
want(h::rd32(m, SLOT + 8), 0, "j1 and skips the drop");

// And a far waypoint, which the chaser steers toward. An empty script
// cannot tell a call from no call, so this is the half that witnesses
// one: the velocity moves, and it does NOT move by $9A0, which is what
// this routine's own steer arm would have written from the same slot.
stage(m, SLOT, 5, 7);
h::poke16(m, MODE, 1);
h::poke8(m, SLOT + 0x36, 1);
h::poke8(m, SCRIPT, 9);
h::poke8(m, SCRIPT + 1, 9);
h::poke8(m, SCRIPT + 2, 8);
h::poke8(m, SCRIPT + 3, 0x80);
h::poke8(m, SCRIPT + 4, 0);
h::poke8(m, SCRIPT + 5, 0);
h::poke32(m, 0x400446, SCRIPT);
h::plant(m, 0x401280, 0x17F66, "j1b", 200000, [SLOT]);
if h::rd32(m, SLOT) == 0 {
    throw "j1: the chaser was not called: a waypoint nine tiles away " +
        "is a chase and a chase moves the first velocity long";
}
if s32(h::rd32(m, SLOT)) == 9 * 0x160 {
    throw "j1: the first velocity long moved by $9A0, which is this " +
        "routine's own trackball arm and not the chaser";
}
want(h::rd32(m, 0x400446), SCRIPT, "j1 a chase does not advance the " +
    "cursor");
vectors += 1;
print("j1 ok");

// J2: one player, +0x58 of 0 and +0x1A outside the rescale, so
// the two bytes copy out and go straight in: $4006A8 times $160
// into the first long and $4006AA times $160 NEGATED into the
// second.
stage(m, SLOT, 5, 7);
let r2 = drive(m, SLOT, "j2");
want(h::rd16(m, OUTA) / 0x100, 5, "j2 +0xC6 reaches $4006AA");
want(h::rd16(m, OUTB) / 0x100, 7, "j2 +0xC7 reaches $4006A8");
want(r2[0], 7 * 0x160, "j2 the first long takes $4006A8");
want(r2[1], -(5 * 0x160), "j2 and the second is negated");
vectors += 1;
print("j2 ok");

// J3: +0x1A of 1 rescales by $1F less +0x56, and the negative axis
// rounds down rather than toward zero: -$6E0 >> 8 is -7, not -6.
//
// THE ARITHMETIC SHIFT IS NOT WHAT DOES THAT, which this comment used
// to say. $18070's `asr.l #8` and a logical shift of the same count
// differ only in the top EIGHT bits, and $18072's `muls.w` reads the
// low word, so the two spell the same number here. Rounding down is the
// shift's own doing, arithmetic or not. A teeth run made the shift
// logical and every group still passed; the mutation was dropped as
// equivalent rather than left looking uncaught.
stage(m, SLOT, 5, 7);
h::poke8(m, SLOT + 0x1A, 1);
h::poke8(m, SLOT + 0x56, 0x0F);
let r3 = drive(m, SLOT, "j3");
want(r3[0], 9 * 0x10 * 8, "j3 the rescale uses $1F less +0x56");
want(r3[1], -7 * 0x10 * 8, "j3 and the shift is arithmetic");
vectors += 1;
print("j3 ok");

// J4: on +0x1A of 5 the factor is floored at 4, which only that
// mode does. Without the floor a +0x56 past $1B would steer
// backwards.
stage(m, SLOT, 5, 7);
h::poke8(m, SLOT + 0x1A, 5);
h::poke8(m, SLOT + 0x56, 0x40);
let r4 = drive(m, SLOT, "j4");
want(r4[0], 9 * 4 * 8, "j4 mode 5 floors the factor at 4");
want(r4[1], -7 * 4 * 8, "j4 and the other axis with it");
vectors += 1;
print("j4 ok");

// J5: two players take the effort pick instead of the slot's
// own bytes. Stepping over it leaves $4006A8 and $4006AA as
// staged, which is the witness: the driver reads THEM, not
// +0xC6 and +0xC7.
stage(m, SLOT, 5, 7);
h::poke16(m, TWOP, 1);
h::poke8(m, OUTA, 2);
h::poke8(m, OUTB, 3);
start(m, SLOT);
// THE STOP IS OUR SYMBOL AND NOT $180BE. sis_roll_accel is ours and
// calls sis_effort_pick as a plain C call, so the patched ROM entry is
// never executed and a stop there runs to the frame limit instead.
step_over(m, m.address(0, "sis_effort_pick"));
finish(m, "j5");
want(s32(h::rd32(m, SLOT)), 3 * 0x160, "j5 the pick drives the slot");
want(s32(h::rd32(m, SLOT + 4)), -(2 * 0x160), "j5 and the second axis");
vectors += 1;
print("j5 ok");

// J6: $32 is one past the last listed mode byte, so the slot
// falls instead of steering, and the drop is clamped.
stage(m, SLOT, 5, 7);
h::poke8(m, SLOT + 0x58, 0x32);
h::poke8(m, SLOT + 0x36, 1);
h::poke32(m, SLOT + 8, 0xFFFB0000);
let r6 = drive(m, SLOT, "j6");
want(r6[0], 0, "j6 an unlisted mode byte does not steer");
want(s32(h::rd32(m, SLOT + 8)), 0 - 0x50000, "j6 and the drop is clamped");
vectors += 1;
print("j6 ok");

// J7: a +0x36 of 2 drops even with a listed mode byte, which is
// the one case where the drop beats the steering.
stage(m, SLOT, 5, 7);
h::poke8(m, SLOT + 0x58, 0x2D);
h::poke8(m, SLOT + 0x36, 2);
let r7 = drive(m, SLOT, "j7");
want(r7[0], 0, "j7 a +0x36 of 2 outranks the mode byte");
want(s32(h::rd32(m, SLOT + 8)), 0 - 0x6000, "j7 and takes the drop");
vectors += 1;
print("j7 ok");


// J8: THE WHOLE CLASS LIST, AND THE HOLE IN IT. J2 through J7 use four
// classes between them, so dropping any of the other six from the list
// passed, and so did adding $32 to it until J6 happened to use that
// one. These two loops ask the question of every byte the list decides.
let listed = [0x00, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x38, 0x39, 0x3A, 0x3B];
for cls in listed {
    stage(m, SLOT, 5, 7);
    h::poke8(m, SLOT + 0x58, cls);
    h::poke8(m, SLOT + 0x36, 1);
    let r = drive(m, SLOT, "j8 class $" + cls.to_hex());
    want(r[0], 7 * 0x160, "j8 class $" + cls.to_hex() + " steers");
    want(h::rd32(m, SLOT + 8), 0, "j8 class $" + cls.to_hex() +
        " does not also drop");
}
for cls in [0x32, 0x33, 0x34, 0x35, 0x36, 0x37] {
    stage(m, SLOT, 5, 7);
    h::poke8(m, SLOT + 0x58, cls);
    h::poke8(m, SLOT + 0x36, 1);
    let r = drive(m, SLOT, "j8 class $" + cls.to_hex());
    want(r[0], 0, "j8 class $" + cls.to_hex() + " is in the hole and " +
        "must not steer");
    want(s32(h::rd32(m, SLOT + 8)), 0 - 0x6000, "j8 class $" +
        cls.to_hex() + " drops instead");
}
vectors += 1;
print("j8 ok");

// J9: MODE 1 HAS NO FLOOR, which is the other half of J4. J3 uses mode
// 1 with a drag of $0F, leaving a scale of $10 that a floor of 4 never
// touches, so giving mode 1 mode 5's floor passed. A drag of $40 takes
// the scale to -$21 and the push goes BACKWARDS on both axes, which is
// what the ROM does and what mode 5's floor exists to prevent.
stage(m, SLOT, 5, 7);
h::poke8(m, SLOT + 0x1A, 1);
h::poke8(m, SLOT + 0x56, 0x40);
let r9 = drive(m, SLOT, "j9");
want(r9[0], 9 * -33 * 8, "j9 mode 1 takes a negative scale");
want(r9[1], -7 * -33 * 8, "j9 and the second axis reverses with it");
vectors += 1;
print("j9 ok");

// J10: NO SUPPORT STATE, NO PULL. $1808E's `tst.b` guards the drop, and
// every group that reaches it stages a support state of 1 or 2, so
// removing the guard passed. An unlisted class with the byte at zero is
// the one case that asks.
stage(m, SLOT, 5, 7);
h::poke8(m, SLOT + 0x58, 0x32);
h::poke8(m, SLOT + 0x36, 0);
h::poke32(m, SLOT + 8, 0x11223344);
let r10 = drive(m, SLOT, "j10");
want(r10[0], 0, "j10 an unlisted class does not steer");
want(h::rd32(m, SLOT + 8), 0x11223344, "j10 and with no support " +
    "state it does not drop either");
vectors += 1;
print("j10 ok");

// J11: AND THE SPEED STEP IS REACHED. Every group above stays far below
// both of its caps, $40000 and $50000, so dropping the call to it
// passed. Staged just under the mode 0 cap, the push carries the
// velocity over it and the limiter scales BOTH axes back down.
stage(m, SLOT, 5, 7);
h::poke32(m, SLOT, 0x3FFFF);
let r11 = drive(m, SLOT, "j11");
if r11[0] >= 0x4099F {
    throw "j11: the first axis is $" + r11[0].to_hex() + ", so the " +
        "limiter never ran: $3FFFF plus $9A0 is over the $40000 cap";
}
if r11[0] < 0x3F000 {
    throw "j11: the first axis is $" + r11[0].to_hex() + ", which is " +
        "not a scale of $4099F but something else";
}
if r11[1] >= 0 {
    throw "j11: the second axis lost its sign in the limiter";
}
vectors += 1;
print("j11 ok");

print("diff_17f66: " + vectors + " vectors ok");
