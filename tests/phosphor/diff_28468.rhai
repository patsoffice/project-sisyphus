// diff_28468.rhai - ROM-vs-C differential for $28468, the tilt
// accumulator, ported as sis_28468. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28468.rhai \
//     --machine marblemadness <roms>
//
// It clamps the two tilt words at $4006A4 and $4006A6, reads
// the inputs, turns the two trackball deltas into a pair of
// diagonal deltas, snaps that pair to one axis when either side
// dominates, adds them, wraps each word at $18, and answers a
// flag word that starts $F003 with a bit cleared per thing that
// happened.
//
// THE DELTAS ARE ROTATED, NOT COPIED. With $4006AA as a and
// $4006A8 as b, the first word moves by -(a+b) and the second
// by (a-b), both in BYTE arithmetic. J2 and J3 pick a and b so
// that one of the two comes out zero, which is the only way to
// tell the rotation from a straight copy.
//
// THE SNAP IS A DOUBLING TEST: when one side's magnitude is
// more than twice the other's, the SMALLER side is zeroed, and
// the comparisons are unsigned on bytes. J2 zeroes the second
// word and J3 the first, in opposite directions.
//
// THE CLAMP AND THE WRAP BOTH FIRE, in that order and once
// each: a word staged at $100 is clamped to $40 and then wrapped
// down by $18 to $28, in one call. J0 takes that, and it is why
// the clamp cannot be read as the wrap.
//
// THE FLAG WORD IS CLEARED, NEVER SET. Bits 0 and 1 follow
// $4003AA's low two bits, bit 15 and 14 the second word's wrap
// up and down, and bits 12 and 13 the first word's. A port that
// ORed them in would answer $F003 forever.
//
// All three callees are stepped over: $2893C, $1AC18 and $180BE
// each have their own differential, and holding them off is
// what leaves the two delta bytes staged as this file set them.
//
// AND ALL THREE BREAKPOINTS MOVE BETWEEN THE LEGS. Our port
// calls sis_switch_sample, sis_trackball_sample and
// sis_effort_pick by symbol, each in a different translation
// unit, so Atari's patched entries are never executed on the
// ported leg and a breakpoint on one would wait for ever.
// Substituting a caller takes its callees' entries with it.
//
// THE ACCUMULATORS ARE BORROWED, which is why this file stages
// them rather than trusting what is there: they are
// sis_gdelta_0 and sis_gdelta_1, ground gradients $1CC62 writes
// during a round, and the menu uses the same two cells.

import "mach" as h;

const W0 = 0x4006A4;
const W1 = 0x4006A6;
const DB = 0x4006A8;
const DA = 0x4006AA;
const FOLD = 0x4003AA;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    mm
}

fn ctx_for(m, ported) {
    if ported {
        #{
            "entry": m.address(0, "sis_diag_input"),
            "sw": m.address(0, "sis_switch_sample"),
            "tb": m.address(0, "sis_trackball_sample"),
            "ep": m.address(0, "sis_effort_pick")
        }
    } else {
        #{ "entry": 0x28468, "sw": 0x2893C, "tb": 0x1AC18, "ep": 0x180BE }
    }
}

fn s16(v) {
    if v > 32767 { v - 65536 } else { v }
}

// None of the three callees takes an argument, so stepping one
// over is just popping its return address.
fn pop_over(m, entry) {
    m.run_until(0, entry, 20000);
    let sp = m.regs(0)["A7"];

    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
}

// Stage the two words, the two deltas and the fold byte, run
// the call with all three callees held off, and hand back the
// two words and the flag answer.
fn tilt(m, c, w0, w1, a, b, fold, label) {
    h::budget(m, 0);
    h::poke16(m, 0x4006A4, w0 & 0xFFFF);
    h::poke16(m, 0x4006A6, w1 & 0xFFFF);
    h::poke8(m, 0x4003AA, fold & 0xFF);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", c.entry);
    pop_over(m, c.sw);
    pop_over(m, c.tb);
    // The deltas go in after the trackball read would have
    // written them.
    m.run_until(0, c.ep, 20000);
    h::poke8(m, 0x4006AA, a & 0xFF);
    h::poke8(m, 0x4006A8, b & 0xFF);
    let sp = m.regs(0)["A7"];
    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
    m.run_until(0, 0x400160, 20000);
    h::check_clean(m, label);
    [s16(h::rd16(m, 0x4006A4)), s16(h::rd16(m, 0x4006A6)),
     m.regs(0)["D0"] & 0xFFFF]
}

fn run_leg(m, ported, tag) {
    h::arm_trap(m);
    let c = ctx_for(m, ported);

// J0: the clamp and the wrap in one call. $100 clamps to $40
// and wraps to $28; -$100 clamps to -$40 and wraps to -$28. The
// flag word loses bit 12 for the first word's wrap up and bit
// 14 for the second's wrap down.
let r0 = tilt(m, c, 0x100, 0xFF00, 0, 0, 3, tag + " j0");
want(r0[0], 0x28, tag + " j0 $100 clamps to $40 and wraps to $28");
want(r0[1], 0 - 0x28, tag + " j0 and -$100 the other way");
want(r0[2], 0xA003, tag + " j0 and both wraps clear their flag bits");
print("j0 ok");

// J1: a fold byte with both low bits clear takes bits 0 and 1
// out of the answer, and nothing else moves.
let r1 = tilt(m, c, 0, 0, 0, 0, 0, tag + " j1");
want(r1[0], 0, tag + " j1 a still trackball moves nothing");
want(r1[1], 0, tag + " j1 and neither word wraps");
want(r1[2], 0xF000, tag + " j1 the fold byte's low bits clear 0 and 1");
print("j1 ok");

// J2: a and b both 10. The first delta is -(a+b) and the second
// a-b, so the second is zero and the first dominates: the snap
// zeroes the second and only the first word moves, by -20.
let r2 = tilt(m, c, 0, 0, 10, 10, 3, tag + " j2");
want(r2[0], 0 - 20, tag + " j2 the first word takes -(a+b)");
want(r2[1], 0, tag + " j2 and the snap zeroes the second");
want(r2[2], 0xF003, tag + " j2 with no wrap and no fold");
print("j2 ok");

// J3: a is 10 and b is -10, so now the FIRST delta is zero and
// the second dominates. The snap goes the other way.
let r3 = tilt(m, c, 0, 0, 10, 0xF6, 3, tag + " j3");
want(r3[0], 0, tag + " j3 the snap zeroes the first");
want(r3[1], 20, tag + " j3 and the second word takes a-b");
print("j3 ok");

// J4: a is 10 and b is 0, so the two deltas are -10 and 10,
// neither more than twice the other, and BOTH words move. This
// is the case a port that always snapped would get wrong.
let r4 = tilt(m, c, 0, 0, 10, 0, 3, tag + " j4");
want(r4[0], 0 - 10, tag + " j4 an even pair keeps both deltas");
want(r4[1], 10, tag + " j4 and the second with it");
print("j4 ok");

// J5: the wrap fires on what the delta ADDS UP TO, not on the
// staged word, and the delta here is a-b, which is 20 rather
// than either of them: $14 plus $14 is $28, over $18, so it
// comes back $10 with bit 15 gone.
let r5 = tilt(m, c, 0, 0x14, 10, 0xF6, 3, tag + " j5");
want(r5[1], 0x10, tag + " j5 the wrap follows the delta over $18");
want(r5[2], 0x7003, tag + " j5 and clears bit 15");
print("j5 ok");

    6
}

let vectors = 0;

vectors += run_leg(leg(false), false, "rom");
vectors += run_leg(leg(true), true, "ours");

print("diff_28468: " + vectors + " vectors ok over both images");
