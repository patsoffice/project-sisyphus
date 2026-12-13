// diff_118d2.rhai - ROM-vs-C differential for $118D2, the final
// score display, ported as sis_118d2. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_118d2.rhai \
//     --machine marblemadness <roms>
//
// It paints the color RAM one way, walks the player slots
// formatting each finished player's score, waits, rings a sound
// picked by level, optionally rebuilds the terrain, walks the
// slots AGAIN to bank the scores, and repaints the color RAM a
// different way.
//
// THE COLOR WRITES ARE NOT A PROGRESSION and the two passes are
// not inverses: the first clears $B00000, $B00008, $B0003A,
// $B00010 and $B00018 and sets four others, the second sets all
// five of those and clears the two the first set. $B00016 and
// $B0001E belong to the first pass only and $B00006 and $B0000E
// to the second. J0 and J5 read every one of the fourteen.
//
// ONLY +0x18 OF 3 COUNTS. A slot in any other state is skipped
// whole, in both walks. J1 leaves player 1 at 2 and watches it
// stay untouched.
//
// THE SCORE IS CLAMPED AT $63 AND THEN MULTIPLIED BY $64, so the
// most that can ever be formatted is 9900 and a slot's own +0x6A
// of $64 formats as 9900 rather than 10000. J2 sits on the
// clamp.
//
// THE PER-PLAYER CONSTANTS DIFFER: player 0 blits $22B82 with
// attribute $2000, player 1 blits $22B9A with $2400, and the
// column comes from the byte table at $1D36E. J3 reads both.
//
// THE SCORE IS CARRIED BETWEEN THE TWO WALKS in a stack local,
// not re-read: the second walk hands $28608 the same long the
// first computed. J4 pins that by changing +0x6A between them,
// which must make no difference.
//
// Everything called is stepped over: the two BIOS blits, the
// formatter at $28E3C, the delay at $28DB8, the sound at $158AC,
// the terrain rebuild at $16EC6 and the accumulate at $28608.

import "mach" as h;

const P0 = 0x400018;
const P1 = 0x4000FA;
const NPLAY = 0x400396;
const LEVEL = 0x400394;
const CRAM = 0xB00000;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Step over the call the machine is already parked on, reading
// its arguments first. Running forward to an address the PC is
// already on would execute the call instead of skipping it,
// which for the frame delay here means spinning under a masked
// fixture until the watchdog fires.
fn pop_here(m, n) {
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

// Both players staged, `st0` and `st1` their +0x18 states and
// `sc0`/`sc1` their +0x6A scores.
fn stage(m, st0, sc0, st1, sc1, nplay, level) {
    h::budget(m, 5);
    for k in 0..0x100 {
        h::poke8(m, 0x400018 + k, 0);
        h::poke8(m, 0x4000FA + k, 0);
    }
    h::poke8(m, 0x400018 + 0x18, st0 & 0xFF);
    h::poke8(m, 0x4000FA + 0x18, st1 & 0xFF);
    h::poke16(m, 0x400018 + 0x6A, sc0 & 0xFFFF);
    h::poke16(m, 0x4000FA + 0x6A, sc1 & 0xFFFF);
    h::poke16(m, 0x400396, nplay);
    h::poke16(m, 0x400394, level);
    for k in 0..0x20 {
        h::poke16(m, 0xB00000 + k * 2, 0x5A5A);
    }
}

fn run_it(m) {
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x118D2);
}

h::arm_trap(m);

// J0: with nobody finished, both walks do nothing and only the
// color RAM moves. The first pass is read before the second
// overwrites it, by stopping at the delay.
stage(m, 0, 0, 0, 0, 2, 1);
run_it(m);
m.run_until(0, 0x28DB8, 200000);
h::check_clean(m, "j0");
want(h::rd16(m, CRAM + 0x00), 0, "j0 the first pass clears $B00000");
want(h::rd16(m, CRAM + 0x08), 0, "j0 and $B00008");
want(h::rd16(m, CRAM + 0x3A), 0, "j0 and $B0003A");
want(h::rd16(m, CRAM + 0x10), 0, "j0 and $B00010");
want(h::rd16(m, CRAM + 0x18), 0, "j0 and $B00018");
want(h::rd16(m, CRAM + 0x12), 0xAFFF, "j0 and sets $B00012");
want(h::rd16(m, CRAM + 0x1A), 0xAFFF, "j0 and $B0001A");
want(h::rd16(m, CRAM + 0x16), 0xF00F, "j0 and $B00016");
want(h::rd16(m, CRAM + 0x1E), 0xAF00, "j0 and $B0001E");
vectors += 1;
print("j0 ok");

// J1: the sound id is a LONG from the table at $1EF92, indexed by
// the level less one, and the terrain rebuild runs only for a
// level under 6.
pop_here(m, 1);
let snd = pop_over(m, 0x158AC, 1);
want(snd[0], h::rd32(m, 0x1EF92), "j1 level 1 takes the table's first long");
m.run_until(0, [0x16EC6, 0x11A2C], 200000);
want(m.regs(0)["PC"], 0x16EC6, "j1 a level under 6 rebuilds the terrain");
vectors += 1;
print("j1 ok");

// J5 is read here, at the end of the same run: the second color
// pass sets the five the first cleared and clears the two it
// set.
pop_here(m, 0);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j5");
want(h::rd16(m, CRAM + 0x00), 0xAFFF, "j5 the second pass sets $B00000");
want(h::rd16(m, CRAM + 0x08), 0xAFFF, "j5 and $B00008");
want(h::rd16(m, CRAM + 0x3A), 0xAFFF, "j5 and $B0003A");
want(h::rd16(m, CRAM + 0x10), 0xAFFF, "j5 and $B00010");
want(h::rd16(m, CRAM + 0x18), 0xAFFF, "j5 and $B00018");
want(h::rd16(m, CRAM + 0x06), 0xF00F, "j5 and sets $B00006");
want(h::rd16(m, CRAM + 0x0E), 0xAF00, "j5 and $B0000E");
want(h::rd16(m, CRAM + 0x12), 0, "j5 and clears $B00012");
want(h::rd16(m, CRAM + 0x1A), 0, "j5 and $B0001A");
vectors += 1;
print("j5 ok");

// J2: a finished player 0. Its three bytes are stamped, the
// score is clamped at $63 and multiplied by $64, and the
// formatter gets the per-player constants.
stage(m, 3, 0x64, 2, 0, 2, 6);
h::poke8(m, P0 + 0xD8, 0x5A);
h::poke8(m, P0 + 0x71, 0);
h::poke8(m, P0 + 0x70, 0x5A);
run_it(m);
let b0 = pop_over(m, 0x142, 2);
want(b0[0], 0x22B82, "j2 player 0 blits $22B82");
want(b0[1], 0x2000, "j2 with attribute $2000");
let f0 = pop_over(m, 0x28E3C, 6);
want(f0[0], 0x63 * 0x64, "j2 the score clamps at $63 and scales by $64");
want(f0[1], 0, "j2 the formatter's flags are zero");
want(f0[2], m.read(0, 0x1D36E), "j2 the column comes from $1D36E");
want(f0[3], 4, "j2 the row is 4");
want(f0[4], 5, "j2 the width is 5");
want(f0[5], 0x2000, "j2 and the attribute again");
want(h::rd16(m, P0 + 0xD8) / 0x100, 0, "j2 +0xD8 is cleared");
want(h::rd16(m, P0 + 0x70) / 0x100, 0, "j2 +0x70 is cleared");
want(h::rd16(m, P0 + 0x71) / 0x100, 0xFF, "j2 and +0x71 stamped $FF");
vectors += 1;
print("j2 ok");

// J3: player 1's constants differ, and an unfinished player 0 is
// skipped whole.
stage(m, 2, 0, 3, 5, 2, 6);
run_it(m);
let b1 = pop_over(m, 0x142, 2);
want(b1[0], 0x22B9A, "j3 player 1 blits $22B9A");
want(b1[1], 0x2400, "j3 with attribute $2400");
let f1 = pop_over(m, 0x28E3C, 6);
want(f1[0], 5 * 0x64, "j3 its own score is scaled");
want(f1[2], m.read(0, 0x1D36E + 1), "j3 and its own column");
want(f1[5], 0x2400, "j3 and its own attribute");
want(h::rd16(m, P0 + 0x71) / 0x100, 0, "j3 an unfinished player is skipped");
vectors += 1;
print("j3 ok");

// J4: the second walk hands over the long the FIRST walk
// computed, so changing +0x6A in between makes no difference.
// It also stamps +0x70 with $FF, undoing the first walk's clear.
pop_over(m, 0x28DB8, 1);
pop_over(m, 0x158AC, 1);
h::poke16(m, P1 + 0x6A, 0x3E7);
let acc = pop_over(m, 0x28608, 2);
want(acc[0], P1, "j4 the second walk hands over the slot");
want(acc[1], 5 * 0x64, "j4 and the score the first walk computed");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j4");
want(h::rd16(m, P1 + 0x70) / 0x100, 0xFF, "j4 and stamps +0x70 with $FF");
vectors += 1;
print("j4 ok");

print("diff_118d2: " + vectors + " vectors ok");
