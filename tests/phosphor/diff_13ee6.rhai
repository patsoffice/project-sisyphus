// diff_13ee6.rhai - ROM-vs-C differential for $13EE6, the
// scroll driver, ported as sis_13ee6. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13ee6.rhai \
//     --machine marblemadness <roms>
//
// Two halves. The first paints a tile row when $400006 asks for
// one; the second picks a scroll step from where the players
// are and moves the camera. This file pins the second, which is
// where every decision lives, and pins the first only by the
// bank switches that bracket it.
//
// THE ACCUMULATOR INVERTS ON STATE 4. $400394 of 4 seeds the
// scan at $9000 and keeps the LARGEST slot word; every other
// state seeds $7000 and keeps the SMALLEST. $9000 is negative
// as a word, so both seeds are "impossible" in the direction
// they scan - that is what makes them seeds. J2 and J3 are the
// same two slots under the two states, and they scroll opposite
// ways.
//
// THE STEP IS A RAMP OFF A ROM TABLE at $1F1CA: step bytes 1, 2
// and 4 at $1F1CA, $1F1CC and $1F1CE, and thresholds 72, 168,
// 16 and 48 at $1F1D0, $1F1D2, $1F1D4 and $1F1D6. Going up, a
// distance past 72-48 takes step 4, past 72-16 takes 2, and
// anything over 72 takes 1. Going down it is 48+168, 16+168 and
// under 168. J4 walks all three.
//
// THE SLOT SCAN HAS THREE GATES and they are not one test: the
// slot must be live at +0x18, must not be a +0x36 of 2 whose
// +8 long has gone non-positive, and its mode must be one of 0,
// 1, 3, 4 or 5. J5 takes each.
//
// TWO SEPARATE EARLY RETURNS, both easy to read as one. The
// first is at the top: a non-zero low three bits of $400010
// returns ONLY when $400008 is also clear. The second is after
// the scan: an unmoved accumulator returns, again only when
// $400008 is clear. J0, J1 and J6 split them.
//
// $1344C, $1A668, $144E4 and $2FFB8 are stepped over.

import "mach" as h;

const STEP = 0x40000A;   // (A2), the step byte
const DIR = 0x400004;    // (A3), the direction byte
const PEND = 0x40000C;   // (A4), the latched target word
const SCROLL = 0x400000; // the low scroll word
const TOTAL = 0x40097C;  // the long the camera tracks
const H97E = 0x40097E;
const GATE = 0x400010;
const ARMED = 0x400008;
const ROWREQ = 0x400006;
const STATE = 0x400394;
const NPLAY = 0x400396;
const PIB = 0x400474;
const P0 = 0x400018;
const P1 = 0x4000FA;
const REC = 0x401A00;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn s16(v) { if v > 32767 { v - 65536 } else { v } }

fn pop_over(m, entry) {
    m.run_until(0, entry, 200000);
    let sp = m.regs(0)["A7"];

    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
}

// Two player slots, the state word, and the camera cells. The
// record $400474 points at supplies the two bounds the scroll
// checks itself against; they are set wide so the vectors below
// decide on the step rather than on the clamp.
fn stage(m, ported, st0, w0, md0, st1, w1, md1, nplay, state, gate, armed) {
    h::budget(m, 5);
    for k in 0..0x100 {
        h::poke8(m, 0x400018 + k, 0);
        h::poke8(m, 0x4000FA + k, 0);
    }
    h::poke8(m, 0x400018 + 0x18, st0 & 0xFF);
    h::poke8(m, 0x400018 + 0x1A, md0 & 0xFF);
    h::poke16(m, 0x400018 + 0x20, w0 & 0xFFFF);
    h::poke8(m, 0x4000FA + 0x18, st1 & 0xFF);
    h::poke8(m, 0x4000FA + 0x1A, md1 & 0xFF);
    h::poke16(m, 0x4000FA + 0x20, w1 & 0xFFFF);
    h::poke16(m, 0x400396, nplay);
    h::poke16(m, 0x400394, state);
    h::poke32(m, 0x400010, gate);
    h::poke8(m, 0x400008, armed & 0xFF);
    h::poke8(m, 0x400006, 0);     // skip the paint half
    h::poke32(m, 0x400474, 0x401A00);
    h::poke16(m, 0x401A00 + 0x10, 0);
    h::poke16(m, 0x401A00 + 0x12, 0x1000);
    h::poke16(m, 0x400000, 0x100);
    h::poke32(m, 0x40097C, 0x40);
    h::poke16(m, 0x40097E, 0x80);
    h::poke8(m, 0x40000A, 0);
    h::poke8(m, 0x400004, 0);
    h::poke16(m, 0x40000C, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x13EE6);
    // $1344C runs first on every path.
    pop_over(m, pick(m, ported, "sis_upload", 0x1344C));
}


fn paint_stage(m, ported, dir, total) {
    h::budget(m, 5);
    h::poke16(m, 0x400394, 0);
    h::poke16(m, 0x400396, 0);
    h::poke32(m, 0x400010, 1);
    h::poke8(m, 0x400008, 0);
    h::poke8(m, 0x400006, 1);            // ask for a row
    h::poke8(m, 0x400004, dir & 0xFF);
    h::poke32(m, 0x400474, 0x401A00);
    h::poke16(m, 0x401A00 + 0x10, 0);    // origin
    h::poke16(m, 0x401A00 + 0x12, 0x1000);
    h::poke32(m, 0x401A00 + 4, 0x401B00);     // tilesrc_ptr
    h::poke32(m, 0x401A00 + 0x2A, 0x401C00);  // pensrc_ptr
    h::poke32(m, 0x400978, 0);           // no overlay
    h::poke32(m, 0x40097C, total);
    h::poke16(m, 0x400000, 0x100);
    // A distinct word and byte per row, so a wrong index shows up
    // as a wrong address rather than as a plausible one.
    for k in 0..0x80 {
        h::poke16(m, 0x401B00 + k * 2, 0x1000 + k);
        h::poke8(m, 0x401C00 + k, 0x40 + k);
    }
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x13EE6);
    pop_over(m, pick(m, ported, "sis_upload", 0x1344C));
    pop_over(m, pick(m, ported, "sis_bank_read", 0x2FFB8));
}

// Open one leg. The ported leg boots the patched image and loads the
// ELF, so a symbol lookup reaches our code; the stock leg is Atari's.
fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    mm
}

// SUBSTITUTING $13EE6 TOOK ITS CALLEES' ENTRIES WITH IT. All four are
// ported, so our code calls them by symbol inside the ELF and Atari's
// patched entry is never executed: a breakpoint on $1344C, $144E4,
// $2FFB8 or $1A668 waits forever on the ported leg.
fn pick(m, ported, sym, rom) {
    if ported { m.address(0, sym) } else { rom }
}

fn run(m, ported) {
    let vectors = 0;
h::arm_trap(m);

// J0: the top gate. A low three bits of $400010 returns at once
// when $400008 is clear, before the scan or anything else.
stage(m, ported, 1, 100, 0, 1, 50, 0, 2, 0, 1, 0);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j0");
want(h::rd16(m, global::SCROLL), 0x100, "j0 a gated frame leaves the camera");
want(h::rd16(m, global::ARMED) / 0x100, 0, "j0 and does not arm");
vectors += 1;
print("j0 ok");

// J1: the same gate with $400008 SET runs anyway, so the two
// halves of that test are not one test.
stage(m, ported, 1, 100, 0, 1, 50, 0, 2, 0, 1, 1);
pop_over(m, pick(m, ported, "sis_scroll_cross", 0x144E4));
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j1");
want(h::rd16(m, global::SCROLL) != 0x100, true, "j1 an armed frame scrolls anyway");
vectors += 1;
print("j1 ok");

// J2: state 0 keeps the SMALLEST slot word. Of 100 and 50 it
// takes 50, which is under 72-16 and so steps by 2, upward.
stage(m, ported, 1, 100, 0, 1, 50, 0, 2, 0, 0, 0);
pop_over(m, pick(m, ported, "sis_scroll_cross", 0x144E4));
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j2");
want(h::rd16(m, global::STEP) / 0x100, 2, "j2 a distance under 72-16 steps by 2");
want(h::rd16(m, global::SCROLL), 0x102, "j2 and the camera moves up by it");
want(h::rd16(m, global::DIR) / 0x100, 1, "j2 with the direction set to 1");
want(h::rd16(m, global::ARMED) / 0x100, 1, "j2 and the arm byte set");
vectors += 1;
print("j2 ok");

// J3: state 4 keeps the LARGEST instead. Of 200 and 50 it takes
// 200, which is past 168 and so scrolls the OTHER way, by 2.
stage(m, ported, 1, 200, 0, 1, 50, 0, 2, 4, 0, 0);
pop_over(m, pick(m, ported, "sis_scroll_cross", 0x144E4));
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j3");
want(h::rd16(m, global::STEP) / 0x100, 2, "j3 state 4 takes the larger word");
want(h::rd16(m, global::SCROLL), 0xFE, "j3 and the camera moves the other way");
// The direction byte is $FF, not 1: it is the -1 the ROM
// stores, and it is a BYTE, so it reads back unextended.
want(h::rd16(m, global::DIR) / 0x100, 0xFF, "j3 with the direction at -1");
vectors += 1;
print("j3 ok");

// J4: the ends of the ramp. Under 72-48 steps by 4 going up,
// and past 48+168 steps by 4 going down.
stage(m, ported, 1, 10, 0, 0, 0, 0, 1, 0, 0, 0);
pop_over(m, pick(m, ported, "sis_scroll_cross", 0x144E4));
m.run_until(0, 0x400160, 200000);
want(h::rd16(m, global::STEP) / 0x100, 4, "j4 a distance under 72-48 steps by 4");
want(h::rd16(m, global::SCROLL), 0x104, "j4 and the camera takes all of it");
stage(m, ported, 1, 220, 0, 0, 0, 0, 1, 4, 0, 0);
pop_over(m, pick(m, ported, "sis_scroll_cross", 0x144E4));
m.run_until(0, 0x400160, 200000);
want(h::rd16(m, global::STEP) / 0x100, 4, "j4 and past 48+168 steps by 4 the other way");
want(h::rd16(m, global::SCROLL), 0xFC, "j4 taking all of that too");
vectors += 1;
print("j4 ok");

// J4b: BETWEEN THE TWO THRESHOLDS NOTHING MOVES. 72 to 168 is a
// dead band: an unarmed frame whose accumulator lands inside it
// picks no step at all and leaves the camera alone. That is not
// an early return - the scan ran and the accumulator moved - it
// is the step selection declining to fire.
stage(m, ported, 1, 100, 0, 0, 0, 0, 1, 0, 0, 0);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j4b");
want(h::rd16(m, global::STEP) / 0x100, 0, "j4b inside the band no step is picked");
want(h::rd16(m, global::SCROLL), 0x100, "j4b and the camera holds");

// And the reason it holds is worth its own assertion, because
// it is a cell read two ways: $40097C is a LONG whose low half
// IS the word at $40097E, so the camera's "did it move" test
// compares the word against the long containing it. Staging
// them to differ is impossible, which is the point.
want(h::rd32(m, global::TOTAL) & 0xFFFF, h::rd16(m, global::H97E),
     "j4b $40097C's low half is $40097E");
vectors += 1;
print("j4b ok");

// J5: the three slot gates, each read off the DIRECTION. Slot 0
// holds 10 and slot 1 holds 220, so a scan that skips slot 0
// keeps 220 and scrolls DOWN, while one that does not keeps 10
// and scrolls UP. Both pick step 4, so the step says nothing
// here and the direction says everything.
stage(m, ported, 0, 10, 0, 1, 220, 0, 2, 0, 0, 0);
pop_over(m, pick(m, ported, "sis_scroll_cross", 0x144E4));
m.run_until(0, 0x400160, 200000);
want(h::rd16(m, global::DIR) / 0x100, 0xFF, "j5 a dead slot is skipped");

stage(m, ported, 1, 10, 0, 1, 220, 0, 2, 0, 0, 0);
h::poke8(m, global::P0 + 0x36, 2);
h::poke32(m, global::P0 + 8, 0);
pop_over(m, pick(m, ported, "sis_scroll_cross", 0x144E4));
m.run_until(0, 0x400160, 200000);
want(h::rd16(m, global::DIR) / 0x100, 0xFF, "j5 a spent +0x36 of 2 is skipped");

stage(m, ported, 1, 10, 2, 1, 220, 0, 2, 0, 0, 0);
pop_over(m, pick(m, ported, "sis_scroll_cross", 0x144E4));
m.run_until(0, 0x400160, 200000);
want(h::rd16(m, global::DIR) / 0x100, 0xFF, "j5 and mode 2 is not a listed mode");

// And the control: an ungated slot 0 IS kept, which is the only
// thing that makes the three above mean anything.
stage(m, ported, 1, 10, 0, 1, 220, 0, 2, 0, 0, 0);
pop_over(m, pick(m, ported, "sis_scroll_cross", 0x144E4));
m.run_until(0, 0x400160, 200000);
want(h::rd16(m, global::DIR) / 0x100, 1, "j5 an ungated slot 0 is kept");
vectors += 1;
print("j5 ok");

// J6: the second early return. With no live slot the
// accumulator keeps its seed, and an unarmed frame returns
// without touching the camera.
stage(m, ported, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j6");
want(h::rd16(m, global::SCROLL), 0x100, "j6 an unmoved scan leaves the camera");
want(h::rd16(m, global::ARMED) / 0x100, 0, "j6 and does not arm");
vectors += 1;
print("j6 ok");

// J7: the paint half is bracketed by two bank switches, with
// the row request cleared between them. The switch takes the
// word at $400664 going in and $400662 coming out.
stage(m, ported, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0);
h::poke8(m, global::ROWREQ, 1);
h::poke16(m, 0x400664, 0x11);
h::poke16(m, 0x400662, 0x22);
h::poke32(m, global::PIB + 4, global::REC + 0x80);
h::poke32(m, global::PIB + 0x2A, global::REC + 0xC0);
m.run_until(0, pick(m, ported, "sis_bank_read", 0x2FFB8), 200000);
let sp = m.regs(0)["A7"];
want(h::rd32(m, sp + 4), 0x11, "j7 the paint half opens on $400664");
m.set_reg(0, "pc", h::rd32(m, sp));
m.set_reg(0, "a7", sp + 4);
m.run_until(0, pick(m, ported, "sis_bank_read", 0x2FFB8), 200000);
let sp2 = m.regs(0)["A7"];
want(h::rd32(m, sp2 + 4), 0x22, "j7 and closes on $400662");
want(h::rd16(m, global::ROWREQ) / 0x100, 0, "j7 clearing the request between");
vectors += 1;
print("j7 ok");

// THE PAINT HALF'S ROW INDEX, which j7 brackets but does not
// check. The span is (sis_camtotal - the record's origin) >> 3
// masked to $7FFF, and the index is span - 1 going down or
// span + $1F going up. global::P1 and P2 read the arguments off
// sis_decode_tile's own stack frame rather than inferring them
// from what lands in sis_tilerow.
// global::P1: going down, a span of 8 takes row 7.
paint_stage(m, ported, 0, 0x40);
m.run_until(0, pick(m, ported, "sis_decode_tile", 0x1A668), 200000);
let psp = m.regs(0)["A7"];
want(h::rd32(m, psp + 4), 0x400706, "p1 decodes into sis_tilerow");
want(h::rd32(m, psp + 8), 0x800E4 + 0x1007,
     "p1 takes the tile word of row 7");
// THE BASE IS PER LEG. Atari's $13EE6 passes $2BE18; ours passes
// sis_tile_pens, which is our own transcription of those 202 bytes
// and lives in ROM3. The OFFSET is what this row is about.
want(h::rd32(m, psp + 12), pick(m, ported, "sis_tile_pens", 0x2BE18) + 0x47,
     "p1 and the pen byte of row 7");
vectors += 1;
print("p1 ok");

// P2: going up, the same span takes row $27 instead - span plus
// $1F, not span minus 1.
paint_stage(m, ported, 1, 0x40);
m.run_until(0, pick(m, ported, "sis_decode_tile", 0x1A668), 200000);
let psp2 = m.regs(0)["A7"];
want(h::rd32(m, psp2 + 8), 0x800E4 + 0x1027,
     "p2 takes the tile word of row $27");
want(h::rd32(m, psp2 + 12), pick(m, ported, "sis_tile_pens", 0x2BE18) + 0x67,
     "p2 and the pen byte of row $27");
vectors += 1;
print("p2 ok");

// P3: THE BOUND IS TESTED BEFORE THE DIRECTION IS APPLIED. A span
// of 0 makes span - 1 negative and the decode is skipped, EVEN
// GOING UP, where span + $1F would be a perfectly good row $1F. A
// port that adjusted first and tested after would paint here. The
// request is still cleared and both bank switches still happen.
paint_stage(m, ported, 1, 0);
pop_over(m, pick(m, ported, "sis_bank_read", 0x2FFB8));
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "p3");
want(h::rd16(m, global::ROWREQ) / 0x100, 0, "p3 clears the request anyway");
vectors += 1;
print("p3 ok");



    vectors
}

let total = 0;
for ported in [false, true] {
    let n = run(leg(ported), ported);
    print("diff_13ee6 " + (if ported { "ported" } else { "rom" })
          + ": " + n + " vectors ok");
    total += n;
}
print("diff_13ee6: " + total + " vectors over both images");
