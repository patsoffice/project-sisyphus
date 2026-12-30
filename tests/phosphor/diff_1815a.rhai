// diff_1815a.rhai - ROM-vs-C differential for $1815A, the
// attract waypoint chaser, ported as sis_roll_chase. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1815a.rhai \
//     --machine marblemadness <roms>
//
// The routine walks a script of four-byte entries through the
// pointer at $400446: an x tile, a y tile, a speed and a sound.
// A zero x ends the script. For each entry it works out how far
// the slot is from that waypoint and either CHASES it or, once
// both axes are inside $20, ARRIVES: fires the entry's sound,
// steps the pointer on, and loops to the next entry.
//
// THE LOOP IS THE SUBTLE PART. Arrival does not return - it
// advances the pointer and starts over, so one call can consume
// several entries. Only a chase or a terminator ends it.
//
// THE TERMINATOR HAS TWO EFFECTS. Stepping onto a zero x sets
// the timer at $40075A to 1 and stamps $FF into the slot's
// +0x6E, and only then is the advanced pointer stored back. J3
// takes that.
//
// A NEGATIVE SOUND BYTE MEANS SILENCE rather than an index, so
// J2 pins that the table is not read at all for it.
//
// $012A IS STILL STEPPED OVER and $26196 no longer is. The port
// performs the sound service for real now, through bios_perform,
// which pushes the three longs into the same places Atari's call
// site does, so the step-over reads them where it always did.
// $26196 is a different case: the port calls the ported
// sis_speed_step directly and Atari's address is never reached,
// so waiting for it would wait forever. Letting the limiter run
// changes nothing here, its caps being far above every velocity
// these groups make, and its scoring block being gated on the
// record being one of the two real slots, which $401E00 is not.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $1815A is substituted, so the entry
// patch has to be in the image under test.
let m = open_lenient("marblemadness", "build/romset-mod");

// THE ANSWER KEY IS OUR TABLE, NOT ATARI'S. The seven chains the
// waypoint's sound byte picks are sis_chasetext now, declared C with
// the text written out as literals, so the port hands the BIOS a
// pointer into our own .rodata where it used to hand one read out of
// $242AA. Keyed on Atari's address this case can never match, and
// keying it on ours is not a weaker test: tools/romcells.py --desc
// compares all 86 descriptors against Atari's bytes field by field
// and follows both text pointers to the strings, which is a stronger
// compare than the one literal this line used to make.
m.load_elf("build/rom3.elf");
let chasedir = m.address(0, "sis_chasetextdir");

const SLOT = 0x401E00;
const SCRIPT = 0x401F00;
const PTR = 0x400446;
const TIMER = 0x40075A;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn s32(v) {
    if v > 2147483647 { v - 4294967296 } else { v }
}

// Four-byte entries, terminated by a zero x.
fn put_script(m, at, rows) {
    let i = 0;

    while i < rows.len() {
        h::poke8(m, at + i * 4, rows[i][0] & 0xFF);
        h::poke8(m, at + i * 4 + 1, rows[i][1] & 0xFF);
        h::poke8(m, at + i * 4 + 2, rows[i][2] & 0xFF);
        h::poke8(m, at + i * 4 + 3, rows[i][3] & 0xFF);
        i += 1;
    }
    h::poke8(m, at + i * 4, 0);
    h::poke8(m, at + i * 4 + 1, 0);
}

// The distance is (tile << 19) - position + $40000, so a slot
// sits exactly on tile 1 at position $C0000, not $40000. That
// off-by-a-bias is what the first run of this script got wrong.
fn stage(m, slot, script, ptr, x, y) {
    for k in 0..0x80 {
        h::poke8(m, slot + k, 0);
    }
    h::poke32(m, slot + 0x0C, x);
    h::poke32(m, slot + 0x10, y);
    h::poke8(m, slot + 0x6E, 0x5A);
    h::poke32(m, ptr, script);
    h::poke16(m, 0x40075A, 0x5A5A);
}

fn start(m, slot) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1815A);
}

fn step_over(m, entry) {
    m.run_until(0, entry, 200000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let a = h::rd32(m, sp + 4);
    let b = h::rd32(m, sp + 8);
    let c = h::rd32(m, sp + 12);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    [a, b, c]
}

// Stop at the trap unless we are standing on it already, which a
// tail call in the port can leave us doing.
fn finish(m, label) {
    if m.regs(0)["PC"] != 0x400160 {
        m.run_until(0, 0x400160, 200000);
    }
    h::check_clean(m, label);
}

h::arm_trap(m);

// J0: a script that starts on its terminator does nothing at
// all, not even store the pointer back.
stage(m, SLOT, SCRIPT, PTR, 0xC0000, 0xC0000);
put_script(m, SCRIPT, []);
h::plant(m, 0x401280, 0x1815A, "j0", 200000, [SLOT]);
want(h::rd16(m, SLOT + 0x6E) / 0x100, 0x5A, "j0 an empty script is a no-op");
want(h::rd16(m, TIMER), 0x5A5A, "j0 and the timer is untouched");
want(h::rd32(m, PTR), SCRIPT, "j0 and the pointer stays");
vectors += 1;
print("j0 ok");

// J1: the slot sits on entry 0's tile, so it ARRIVES: the sound
// index 3 is looked up in sis_chasetextdir and handed to $012A, and
// the pointer advances to entry 1, which then chases.
stage(m, SLOT, SCRIPT, PTR, 0xC0000, 0xC0000);
put_script(m, SCRIPT, [[1, 1, 8, 3], [9, 9, 8, 0xFF]]);
start(m, SLOT);
let s = step_over(m, 0x12A);
want(s[0], h::rd32(m, chasedir + 3 * 4),
     "j1 the sound comes from sis_chasetextdir");
want(s[1], 0x3400, "j1 and the fixed second argument");
want(s[2], 0x5A, "j1 and the fixed third");
finish(m, "j1");
want(h::rd32(m, PTR), SCRIPT + 4, "j1 the pointer advanced one entry");
vectors += 1;
print("j1 ok");

// J2: the same arrival with a NEGATIVE sound byte fires nothing,
// so the next thing reached is the chase on entry 1.
stage(m, SLOT, SCRIPT, PTR, 0xC0000, 0xC0000);
put_script(m, SCRIPT, [[1, 1, 8, 0x80], [9, 9, 8, 0xFF]]);
start(m, SLOT);
finish(m, "j2");
want(h::rd32(m, PTR), SCRIPT + 4, "j2 a negative sound still advances");
// AND THE CALL DOES NOT END THERE. $1821E loops back, so entry 1 is
// chased in the same call; a port that returned after an arrival would
// advance the cursor exactly as far and leave the velocity at zero.
if h::rd32(m, SLOT) == 0 {
    throw "j2: arriving ended the call: the next entry is nine tiles " +
        "away and a chase moves the first velocity long";
}
vectors += 1;
print("j2 ok");

// J3: arriving onto the terminator sets the timer and stamps
// the slot, and the pointer is stored pointing AT it.
stage(m, SLOT, SCRIPT, PTR, 0xC0000, 0xC0000);
put_script(m, SCRIPT, [[1, 1, 8, 0x80]]);
h::plant(m, 0x401280, 0x1815A, "j3", 200000, [SLOT]);
want(h::rd16(m, TIMER), 1, "j3 the terminator sets the timer");
want(h::rd16(m, SLOT + 0x6E) / 0x100, 0xFF, "j3 and stamps +0x6E");
want(h::rd32(m, PTR), SCRIPT + 4, "j3 and the pointer rests on it");
vectors += 1;
print("j3 ok");

// J4: far from the waypoint, so it CHASES: the velocity longs
// move and $26196 runs, with the pointer left alone.
stage(m, SLOT, SCRIPT, PTR, 0, 0);
put_script(m, SCRIPT, [[1, 1, 8, 0x80]]);
start(m, SLOT);
finish(m, "j4");
want(h::rd32(m, PTR), SCRIPT, "j4 a chase does not advance");
if h::rd32(m, SLOT) == 0 && h::rd32(m, SLOT + 4) == 0 {
    throw "j4: the chase moved neither velocity long";
}
vectors += 1;
print("j4 ok");


// J4 ASKED ONLY WHETHER THE CHASE MOVED SOMETHING, so every number in
// the steering went unwitnessed: a teeth run broke the distance shift,
// the magnitude, the speed and the blend, and J0 through J4 passed each
// time. The four groups below are the same chase with the numbers
// worked through, each staged so one decision changes the answer.
//
// The arithmetic, once, since all four follow it:
//
//   dx   = (tile << 19) - pos + $40000        $18178, $1817A, $1817E
//   adx  = |dx| >> 12                         $181AE, $181B8
//   chase while adx >= $20 or ady >= $20      $181D0 `bls`
//   mag  = larger + (smaller >> 3) * 3        $18226, $18232
//   n    = divs.w(d, mag)                     $18242
//   speed = (tile speed << 16) >> 8, or $C0   $181A8, $18258, $18260
//   vel += ((speed * n >> 4) - vel) >> 3      $18266, $18276, $18282

// J5: a waypoint one tile away on both axes, from the origin. Equal
// distances, so the magnitude's two arms agree and this group says
// nothing about which is which; J6 does that.
//
//   dx = dy = $C0000, adx = ady = $C0
//   mag = $C0 + ($18 * 3) = $108
//   n = $C0000 / $108 = $BA2
//   speed = 8 << 8 = $800
//   vel = (($800 * $BA2) >> 4) >> 3 = $BA20
//
// IT ALSO CARRIES THE PULL, which no group here reached: the chase arm
// has one of its own at $18290, the same $6000 a frame as $17F66's.
stage(m, SLOT, SCRIPT, PTR, 0, 0);
put_script(m, SCRIPT, [[1, 1, 8, 0x80]]);
h::poke8(m, SLOT + 0x36, 1);
h::plant(m, 0x401280, 0x1815A, "j5", 200000, [SLOT]);
want(s32(h::rd32(m, SLOT)), 0xBA20, "j5 the first velocity long");
want(s32(h::rd32(m, SLOT + 4)), 0xBA20, "j5 and the second");
want(s32(h::rd32(m, SLOT + 8)), 0 - 0x6000, "j5 and the chase pulls too");
want(h::rd32(m, PTR), SCRIPT, "j5 a chase leaves the cursor alone");
vectors += 1;
print("j5 ok");

// J6: three tiles across and a tile_y of ZERO, which is two questions
// in one staging.
//
// A ZERO IN THE SECOND BYTE IS NOT A TERMINATOR. $18168 tests (A3) and
// nothing tests (1,A3), so this entry is live and chased.
//
// AND adx IS THE LARGER HERE, which J5 could not tell: $18222's `bls`
// picks the other arm, so the magnitude takes adx whole and three
// eighths of ady rather than the reverse.
//
//   dx = $1C0000, adx = $1C0;  dy = $40000, ady = $40
//   mag = $1C0 + (8 * 3) = $1D8
//   nx = $1C0000 / $1D8 = $F2F,  ny = $40000 / $1D8 = $22B
//   vel_x = (($800 * $F2F) >> 4) >> 3 = $F2F0, vel_y = $22B0
stage(m, SLOT, SCRIPT, PTR, 0, 0);
put_script(m, SCRIPT, [[3, 0, 8, 0x80]]);
h::plant(m, 0x401280, 0x1815A, "j6", 200000, [SLOT]);
want(s32(h::rd32(m, SLOT)), 0xF2F0, "j6 a zero y byte is still a " +
    "waypoint, and adx is the larger axis");
want(s32(h::rd32(m, SLOT + 4)), 0x22B0, "j6 and the second axis");
vectors += 1;
print("j6 ok");

// J7: EXACTLY $20 AWAY, which is the boundary itself, and close enough
// that the script's own speed is thrown away.
//
// $181D0 is `bls`, so $20 is still a chase: the slot sits $20000 short
// of the waypoint on x and exactly on it on y.
//
//   dx = $C0000 - $A0000 = $20000, adx = $20;  dy = 0, ady = 0
//   mag = $20, which is under $40, so $18258 replaces the whole speed
//   long with $C000 and $18260 reads it as $C0
//   nx = $20000 / $20 = $1000
//   vel_x = (($C0 * $1000) >> 4) >> 3 = $1800
//
// Were $20 an arrival instead, the cursor would move and the velocity
// would not; were the speed not replaced, $800 would give $10000.
stage(m, SLOT, SCRIPT, PTR, 0xA0000, 0xC0000);
put_script(m, SCRIPT, [[1, 1, 8, 0x80]]);
h::plant(m, 0x401280, 0x1815A, "j7", 200000, [SLOT]);
want(s32(h::rd32(m, SLOT)), 0x1800, "j7 $20 away still chases, at the " +
    "close-in speed");
want(s32(h::rd32(m, SLOT + 4)), 0, "j7 and the on-target axis stays");
want(h::rd32(m, PTR), SCRIPT, "j7 and it is a chase, not an arrival");
vectors += 1;
print("j7 ok");

// J8: PAST THE WAYPOINT ON ONE AXIS, so that distance is NEGATIVE and
// the abs at $181C0 is what the magnitude is built from. Read without
// it, ady would be $EC0 rather than $140 and every number below would
// move.
//
//   dx = $C0000, adx = $C0;  dy = $C0000 - $200000 = -$140000, ady = $140
//   mag = $140 + ($18 * 3) = $188
//   nx = $C0000 / $188 = $7D6,  ny = -$140000 / $188 = -$D0F
//   vel_x = (($800 * $7D6) >> 4) >> 3 = $7D60
//   vel_y = (($800 * -$D0F) >> 4) >> 3 = -$D0F0
//
// THE DIVIDE TRUNCATES TOWARD ZERO and the shifts do not: -$140000 over
// $188 is -3343.67 and divs.w answers -3343, while the `asr.l` that
// follows rounds the product down.
stage(m, SLOT, SCRIPT, PTR, 0, 0x200000);
put_script(m, SCRIPT, [[1, 1, 8, 0x80]]);
h::plant(m, 0x401280, 0x1815A, "j8", 200000, [SLOT]);
want(s32(h::rd32(m, SLOT)), 0x7D60, "j8 the near axis");
want(s32(h::rd32(m, SLOT + 4)), 0 - 0xD0F0, "j8 and the one it has " +
    "already passed, built from an absolute distance");
vectors += 1;
print("j8 ok");

// J9: BETWEEN THE TWO THRESHOLDS. J7's magnitude is $20, which is below
// $40 and below any smaller bound a port might use instead, so moving
// $18254's compare to $30 passed. This one lands the magnitude at $3C:
// still inside $40, so the close-in speed applies, and outside $30, so
// a port using that bound would keep the script's own speed.
//
//   dx = $20000, adx = $20;  dy = $30000, ady = $30
//   mag = $30 + (4 * 3) = $3C
//   nx = $20000 / $3C = $888,  ny = $30000 / $3C = $CCC
//   vel_x = (($C0 * $888) >> 4) >> 3 = $CCC, vel_y = $1332
stage(m, SLOT, SCRIPT, PTR, 0xA0000, 0x90000);
put_script(m, SCRIPT, [[1, 1, 8, 0x80]]);
h::plant(m, 0x401280, 0x1815A, "j9", 200000, [SLOT]);
want(s32(h::rd32(m, SLOT)), 0xCCC, "j9 a magnitude of $3C is still " +
    "close in");
want(s32(h::rd32(m, SLOT + 4)), 0x1332, "j9 and the second axis");
vectors += 1;
print("j9 ok");

print("diff_1815a: " + vectors + " vectors ok");
