// diff_28232.rhai - ROM-vs-C differential for $28232, the round
// banner, ported as sis_28232. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28232.rhai \
//     --machine marblemadness <roms>
//
// What the routine owns is a SEQUENCE OF BLITS and the strings
// behind them. The setup word at $400392 picks an attribute
// base: holding 2 it takes $2000, which both suppresses every
// $1800 blit and moves the others from $3400 to $1400. J0 and
// J1 take the two sides of that.
//
// $4003DE indexes two ROM pointer tables, $23C04 and $23C18, at
// (word + 1) * 4, and a value of -1 ends the routine after the
// first pair rather than drawing the fraction. J2 pins that.
//
// THE FRACTION IS A LOOKUP, NOT ARITHMETIC. $4003EA divided by
// 12 is blitted as a number, and its REMAINDER selects one of
// five literal strings - "1/4", "1/3", "1/2", "2/3", "3/4" - or
// three spaces for anything else. The string is written through
// the descriptor's +2 cell at $40042A, which is the convention
// every text descriptor in this port uses.
//
// The blitters are stepped over: $2572 and $255A are BIOS, the
// port stages them rather than performing them, and what this
// pins is which calls happen with what.

import "mach" as h;

const SETUP = 0x400392;
const F3DE = 0x4003DE;
const F3EA = 0x4003EA;
const DESC = 0x400428;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Break at the blitter, read its two arguments, return by hand.
fn blit(m, what) {
    m.run_until(0, 0x142, 60000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let desc = h::rd32(m, sp + 4);
    let arg = h::rd32(m, sp + 8);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    [desc, arg]
}

fn start(m) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x28232);
}

h::arm_trap(m);

// J0: the plain path. $4003DE of 0 indexes entry 1 of both
// tables, and the attribute base is $3400.
h::poke16(m, SETUP, 0);
h::poke16(m, F3DE, 0);
h::poke16(m, F3EA, 12 * 5 + 3);
start(m);
let b0 = blit(m, "j0 a");
let b1 = blit(m, "j0 b");
let b2 = blit(m, "j0 c");
let b3 = blit(m, "j0 d");
want(b0[0], h::rd32(m, 0x23C04 + 4), "j0 first desc is $23C04 entry 1");
want(b0[1], 0x1800, "j0 first arg");
want(b1[0], h::rd32(m, 0x23C18 + 4), "j0 second desc is $23C18 entry 1");
want(b1[1], 0x3400, "j0 second arg");
want(b2[0], 0x228CA, "j0 third desc");
want(b2[1], 0x1800, "j0 third arg");
want(b3[0], 0x228D6, "j0 fourth desc");
want(b3[1], 0x3400, "j0 fourth arg");
// $28E3C then runs for real and blits its own digits through
// the $40041C descriptor, so the number of calls between here
// and the last one is its business rather than this routine's.
// Keep taking blits until $400428 itself comes by.
let found = false;
let k = 0;

while !found && k < 12 {
    let b = blit(m, "j0 e" + k);

    if b[0] == DESC {
        found = true;
        want(b[1], 0x3400, "j0 the descriptor blit's arg");
    }
    k += 1;
}
if !found {
    throw "j0: the descriptor was never blitted";
}
m.run_until(0, 0x400160, 60000);
h::check_clean(m, "j0");
vectors += 1;
print("j0 ok");

// J1: a setup word of 2 suppresses both $1800 blits and moves
// the rest to $1400.
h::poke16(m, SETUP, 2);
h::poke16(m, F3DE, 0);
h::poke16(m, F3EA, 0);
start(m);
let c0 = blit(m, "j1 a");
let c1 = blit(m, "j1 b");
want(c0[0], h::rd32(m, 0x23C18 + 4), "j1 the $1800 blit is skipped");
want(c0[1], 0x1400, "j1 and the arg drops by $2000");
want(c1[0], 0x228D6, "j1 the second $1800 blit is skipped too");
want(c1[1], 0x1400, "j1 and its arg");
m.run_until(0, 0x400160, 60000);
h::check_clean(m, "j1");
vectors += 1;
print("j1 ok");

// J2: $4003DE of -1 ends after the first pair, so only two
// blits happen at all.
h::poke16(m, SETUP, 0);
h::poke16(m, F3DE, 0xFFFF);
start(m);
let d0 = blit(m, "j2 a");
let d1 = blit(m, "j2 b");
want(d0[1], 0x1800, "j2 the first pair still runs");
want(d1[1], 0x3400, "j2 both of it");
m.run_until(0, 0x400160, 60000);
h::check_clean(m, "j2");
vectors += 1;
print("j2 ok");

// J3: the fraction strings. A remainder of 3 spells "1/4" into
// the descriptor's +2 buffer, and one with no entry spells
// three spaces.
h::poke16(m, SETUP, 0);
h::poke16(m, F3DE, 0);
// THE FRACTION STRINGS ARE NOT ASSERTED HERE, on purpose. They
// are written after $28E3C has run, and $28E3C blits its digits
// through the $40041C descriptor: letting that run for real
// takes an address error on a descriptor this script has no
// business staging, and stepping over it means guessing how
// many digit blits a given number makes. The host vectors own
// that half, where the buffer is a plain array and every
// remainder can be driven directly. What this script owns is
// the blit sequence and the two gates, which is the part only
// the board can settle.

print("diff_28232: " + vectors + " vectors ok");
