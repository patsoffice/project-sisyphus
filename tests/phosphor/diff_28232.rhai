// diff_28232.rhai - ROM-vs-C differential for $28232, the attract
// mode's coinage line, ported as sis_coin_line. Throws on mismatch.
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
// $4003DE indexes two pointer tables, Atari's $23C04 and $23C18
// and now our sis_coinrule and sis_cointext, at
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

// OUR IMAGE AND NOT THE STOCK ONE. $28232 is substituted, so the entry
// patch has to be in the image under test.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE ELF, so a descriptor we declare can be named rather than
// spelled as Atari's address. src/textdesc.c's objects hold the
// same fields and point at our copy of the same text, which is what
// `make check-desc` compares; this only has to know which one the
// port passed.
m.load_elf("build/rom3.elf");

// THE DIRECTORIES ARE OURS NOW, so the answer key has to be too.
// These five wants read entry N of the pointer table exactly as
// $28268 does, which is also what proves the table itself; keyed on
// Atari's $23C04 they would compare our pointer with Atari's and
// could never match.
let coinrule = m.address(0, "sis_coinrule");
let cointext = m.address(0, "sis_cointext");

const SETUP = 0x400392;
const F3DE = 0x4003DE;
const F3EA = 0x4003EA;
const DESC = 0x400428;
// WHERE THE TWO DESCRIPTORS' TEXT GOES, staged exactly where $28580
// puts it. A script that never boots leaves both pointers at whatever
// the image holds, and then the number printer formats into that and the
// fraction is written somewhere this script cannot read; staging them is
// what lets J3 onward assert the glyphs rather than only the sequence.
//
// AND THE ADDRESSES ARE ATARI'S RATHER THAN SCRATCH, because the first
// try picked $401F00 and $401F40 and the blitter faulted inside itself:
// $257E is `movea.l #$401F42,A2` and $2658 reads $401F00, so that whole
// page is the BIOS's own workspace. Two buffers the game itself uses
// cannot collide with anything the game does.
const NUMBUF = 0x4006D0;
const FRACBUF = 0x4006E2;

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
    h::poke32(m, 0x40041E, 0x4006D0);  /* NUMBUF, the printer's */
    h::poke32(m, 0x40042A, 0x4006E2);  /* FRACBUF, the fraction's */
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
want(b0[0], h::rd32(m, coinrule + 4), "j0 first desc is rule entry 1");
want(b0[1], 0x1800, "j0 first arg");
want(b1[0], h::rd32(m, cointext + 4), "j0 second desc is text entry 1");
want(b1[1], 0x3400, "j0 second arg");
want(b2[0], m.address(0, "sis_creditsrule"), "j0 third desc");
want(b2[1], 0x1800, "j0 third arg");
want(b3[0], m.address(0, "sis_creditsline"), "j0 fourth desc");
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
want(c0[0], h::rd32(m, cointext + 4), "j1 the $1800 blit is skipped");
want(c0[1], 0x1400, "j1 and the arg drops by $2000");
want(c1[0], m.address(0, "sis_creditsline"),
     "j1 the second $1800 blit is skipped too");
want(c1[1], 0x1400, "j1 and its arg");
m.run_until(0, 0x400160, 60000);
h::check_clean(m, "j1");
vectors += 1;
print("j1 ok");

// J2: $4003DE of -1 ends after the first pair, so only two
// blits happen at all.
//
// AND NOTHING AFTER THEM, which is the half this group used to leave
// out: it read two blits, let the rest of the call run and asserted on
// neither, so moving the gate's own comparison off -1 passed. Both
// buffers are filled first and both have to come back untouched, which
// is what says the routine returned rather than drew more.
h::poke16(m, SETUP, 0);
h::poke16(m, F3DE, 0xFFFF);
for k in 0..6 {
    h::poke8(m, 0x4006D0 + k, 0xEE);   // NUMBUF
    h::poke8(m, 0x4006E2 + k, 0xEE);   // FRACBUF
}
start(m);
let d0 = blit(m, "j2 a");
let d1 = blit(m, "j2 b");
want(d0[1], 0x1800, "j2 the first pair still runs");
want(d1[1], 0x3400, "j2 both of it");
m.run_until(0, 0x400160, 60000);
h::check_clean(m, "j2");
for k in 0..6 {
    want(h::rd8(m, 0x4006D0 + k), 0xEE, "j2 free play prints no number");
    want(h::rd8(m, 0x4006E2 + k), 0xEE, "j2 and no fraction");
}
vectors += 1;
print("j2 ok");

// THE FRACTION STRINGS USED TO GO UNASSERTED HERE and the reason was
// written down: $28E3C would blit its digits through a descriptor this
// script had no business staging, and stepping over it meant guessing
// how many digit blits a number makes. Staging both buffers answers the
// first and lets the printer run for real, and the loop above already
// walks past however many blits it makes. What follows is the half that
// note handed to the host vectors.

// Read the count the line renders, in twelfths, and give back the
// quotient $28232 handed the number printer and the five bytes it wrote
// through the fraction descriptor.
fn render(m, twelfths) {
    h::poke16(m, 0x400392, 0);        // SETUP, the undimmed page
    h::poke16(m, 0x4003DE, 0);        // F3DE, one coin per play
    h::poke16(m, 0x4003EA, twelfths);
    for k in 0..6 {
        h::poke8(m, 0x4006E2 + k, 0xEE);   // FRACBUF, so a short write shows
    }
    for k in 0..6 {
        h::poke8(m, 0x4006D0 + k, 0xEE);   // NUMBUF, the same way
    }
    start(m);
    m.run_until(0, 0x400160, 200000);
    h::check_clean(m, "render " + twelfths);
    // THE QUOTIENT IS READ OFF THE DIGITS IT PRINTED. Breaking at $28E3C
    // was the first try and it hangs: that routine is substituted too, so
    // our line calls the port directly and Atari's address is never
    // reached. The formatter writes ASCII into the number descriptor's
    // own buffer, which both legs reach the same way.
    [h::rd8(m, 0x4006D0), h::rd8(m, 0x4006D1), h::rd8(m, 0x4006D2),
     h::rd8(m, 0x4006E2), h::rd8(m, 0x4006E3), h::rd8(m, 0x4006E4),
     h::rd8(m, 0x4006E5), h::rd8(m, 0x4006E6), h::rd8(m, 0x4006E7),
     // WHERE ON SCREEN EACH HALF WENT. bios_desc leaves the column and
     // the row in the descriptor's first two bytes and nothing clears
     // them, so reading them after the call is what pins the placement:
     // without this, swapping the fraction's two arguments passed.
     h::rd8(m, 0x400428), h::rd8(m, 0x400429),
     h::rd8(m, 0x40041C), h::rd8(m, 0x40041D)]
}

fn want_frac(got, a, b, c, what) {
    want(got[3], 0x20, what + " the leading space");
    want(got[4], a, what + " glyph 1");
    want(got[5], b, what + " glyph 2");
    want(got[6], c, what + " glyph 3");
    want(got[7], 0, what + " the terminator");
    want(got[8], 0xEE, what + " and nothing past it");
}

// J3: five twelfths and three, which is five and a quarter. The quotient
// reaches the printer and the remainder picks the glyphs.
let e3 = render(m, 12 * 5 + 3);
want(e3[0], 0x20, "j3 the quotient's leading pad");
want(e3[1], 0x35, "j3 and its digit: five and a quarter");
want(e3[2], 0, "j3 and the formatter's terminator");
want(e3[9], 0x23, "j3 the fraction's column");
want(e3[10], 0x1C, "j3 and its row");
want(e3[11], 0x21, "j3 the number's column, two to the left of it");
want(e3[12], 0x1C, "j3 and the same row");
want_frac(e3, 0x31, 0x2F, 0x34, "j3");
vectors += 1;
print("j3 ok");

// J4: EVERY REMAINDER, which is the only way to tell a table from a
// chain of five. Three of the twelve have no fraction and print spaces,
// and each of the five that does has to land on its own glyphs: a shift
// by one in either direction shows up here and nowhere else.
let want_glyphs = [
    [0x20, 0x20, 0x20],  //  0  no fraction
    [0x20, 0x20, 0x20],  //  1
    [0x20, 0x20, 0x20],  //  2
    [0x31, 0x2F, 0x34],  //  3  1/4
    [0x31, 0x2F, 0x33],  //  4  1/3
    [0x20, 0x20, 0x20],  //  5
    [0x31, 0x2F, 0x32],  //  6  1/2
    [0x20, 0x20, 0x20],  //  7
    [0x32, 0x2F, 0x33],  //  8  2/3
    [0x33, 0x2F, 0x34],  //  9  3/4
    [0x20, 0x20, 0x20],  // 10
    [0x20, 0x20, 0x20],  // 11
];

for r in 0..12 {
    let g = render(m, 12 * 2 + r);
    want(g[1], 0x32, "j4 remainder " + r + " keeps the quotient at two");
    want_frac(g, want_glyphs[r][0], want_glyphs[r][1], want_glyphs[r][2],
        "j4 remainder " + r);
}
vectors += 1;
print("j4 ok");

// J5: A NEGATIVE COUNT, which the operator menu can leave behind and
// which is the one input where the divide's direction shows. divs.w
// truncates toward zero, so -63 twelfths is -5 and a remainder of -3,
// and -3 matches no fraction: a port that floored would answer -6 and 9,
// and 9 is "3/4".
let e5 = render(m, 0 - (12 * 5 + 3));
// THE DIGITS SAY NOTHING HERE and the fraction says everything. The
// formatter renders a negative as " +" rather than as a number, so that
// pair cannot tell -5 from any other negative quotient; what it can tell
// is that the quotient reached it negative at all.
want(e5[1], 0x2B, "j5 the formatter does not render a negative");
want_frac(e5, 0x20, 0x20, 0x20, "j5 and a negative remainder has no glyph");
vectors += 1;
print("j5 ok");

// J6: THE TOP OF THE TABLES. A setting of 3 is entry 4, the last of the
// five, and it is the only entry the `+ 1` can reach past: J0 pins entry
// 1 and J2 pins entry 0, so an index that scaled by two rather than four
// would still land inside the table there and not here.
h::poke16(m, SETUP, 0);
h::poke16(m, F3DE, 3);
h::poke16(m, F3EA, 0);
start(m);
let f0 = blit(m, "j6 a");
let f1 = blit(m, "j6 b");
want(f0[0], h::rd32(m, coinrule + 16), "j6 the rule is entry 4");
want(f1[0], h::rd32(m, cointext + 16), "j6 and so is the text");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j6");
vectors += 1;
print("j6 ok");

print("diff_28232: " + vectors + " vectors ok");
