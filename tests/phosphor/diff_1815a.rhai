// diff_1815a.rhai - ROM-vs-C differential for $1815A, the
// attract waypoint chaser, ported as sis_1815a. Throws on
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
// Both callees are stepped over: $012A is a BIOS service the
// port does not model and $26196 has its own differential.

import "mach" as h;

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
// index 3 is looked up in $242AA and handed to $012A, and the
// pointer advances to entry 1, which then chases.
stage(m, SLOT, SCRIPT, PTR, 0xC0000, 0xC0000);
put_script(m, SCRIPT, [[1, 1, 8, 3], [9, 9, 8, 0xFF]]);
start(m, SLOT);
let s = step_over(m, 0x12A);
want(s[0], h::rd32(m, 0x242AA + 3 * 4), "j1 the sound comes from $242AA");
want(s[1], 0x3400, "j1 and the fixed second argument");
want(s[2], 0x5A, "j1 and the fixed third");
step_over(m, 0x26196);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j1");
want(h::rd32(m, PTR), SCRIPT + 4, "j1 the pointer advanced one entry");
vectors += 1;
print("j1 ok");

// J2: the same arrival with a NEGATIVE sound byte fires nothing,
// so the next thing reached is the chase on entry 1.
stage(m, SLOT, SCRIPT, PTR, 0xC0000, 0xC0000);
put_script(m, SCRIPT, [[1, 1, 8, 0x80], [9, 9, 8, 0xFF]]);
start(m, SLOT);
step_over(m, 0x26196);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j2");
want(h::rd32(m, PTR), SCRIPT + 4, "j2 a negative sound still advances");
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
step_over(m, 0x26196);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j4");
want(h::rd32(m, PTR), SCRIPT, "j4 a chase does not advance");
if h::rd32(m, SLOT) == 0 && h::rd32(m, SLOT + 4) == 0 {
    throw "j4: the chase moved neither velocity long";
}
vectors += 1;
print("j4 ok");

print("diff_1815a: " + vectors + " vectors ok");
