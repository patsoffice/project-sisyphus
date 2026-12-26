// diff_261bc.rhai - ROM-vs-C differential for the $261BC speed
// limit, ported as sis_speed_limit. Stages a record's velocity
// pair and score accumulator, calls the entry with a cap, then
// asserts the clamped pair and the accumulator. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_261bc.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is needed
// or wanted: every cell read is poked first, and the only one
// outside the record is the curve at $1EEF8, which is ROM.
//
// THE EXPECTED VALUES BELOW ARE DERIVED, not observed. Each was
// computed from the instruction sequence - the magnitude, the
// curve interpolation, the `divu.w` and the two `muls.w` scales
// - and the ROM has to reproduce them. The curve's entries run
// $0200 to $5000; reading them as $0002 to $0050 makes every
// odometer step zero, which is the first thing this got wrong.
//
// TWO RECORDS ARE USED AND THE DIFFERENCE MATTERS. $400018 is
// player slot 0, which has the odometer; $401302 is actor
// record 0, which does not, and $26200 and $2620A compare the
// pointer against the two slot addresses outright to tell them
// apart. An actor record is $60 bytes and has no +$C4 at all,
// so a port that dropped that test would write past it.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");

fn stage(m, rec, vx, vy, acc) {
    h::poke32(m, rec, vx);
    h::poke32(m, rec + 4, vy);
    h::poke16(m, rec + 0xC4, acc);
}

fn want(m, rec, name, vx, vy, acc) {
    if h::rd32(m, rec) != vx {
        throw name + ": want vx $" + vx.to_hex() + ", got $"
            + h::rd32(m, rec).to_hex();
    }
    if h::rd32(m, rec + 4) != vy {
        throw name + ": want vy $" + vy.to_hex() + ", got $"
            + h::rd32(m, rec + 4).to_hex();
    }
    if h::rd16(m, rec + 0xC4) != acc {
        throw name + ": want acc $" + acc.to_hex() + ", got $"
            + h::rd16(m, rec + 0xC4).to_hex();
    }
}

h::arm_trap(m);

let slot = 0x400018;
let actor = 0x401302;

// S1: x the larger axis, magnitude over the cap. The magnitude
// is $300000, which is band 0 and fraction 0, so the odometer
// takes the curve's first entry shifted down nine: $200 >> 9
// is 1.
stage(m, slot, 0x00300000, 0x00100000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s1", 0x0003FFC0, 0x00015540, 1);
print("s1 ok");

// S2: THE AXES EXCHANGED, which takes the other arm of the
// magnitude. Both answer the same here, as they must: the two
// expressions differ only in which axis is shifted, and s1 and
// s2 are mirror images. What this case does read is that the
// clamp scales each axis by ITS OWN velocity and not by the
// larger one.
stage(m, slot, 0x00100000, 0x00300000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s2", 0x00015540, 0x0003FFC0, 1);
print("s2 ok");

// S3: NEGATIVE AXES, so the magnitude is taken with `neg.l` and
// the scale keeps the sign. A port that fed the signed value
// into the magnitude would get a different band here.
stage(m, slot, 0xFFD00000, 0xFFF00000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s3", 0xFFFC0040, 0xFFFEAAC0, 1);
print("s3 ok");

// S4: UNDER THE CAP, so the pair is left exactly alone and only
// the odometer moves. $26286 is `bcc`, skipping the clamp.
stage(m, slot, 0x00001000, 0x00001000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s4", 0x00001000, 0x00001000, 1);
print("s4 ok");

// S5: AN ACTOR RECORD GETS THE CLAMP AND NO ODOMETER. The same
// velocities as s1, so the clamped pair must match s1 exactly,
// while +$C4 is left as staged. The cell is $5A5A here rather
// than 0 so that "wrote zero" and "wrote nothing" are
// different answers.
stage(m, actor, 0x00300000, 0x00100000, 0x5A5A);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [actor, 0x40000]);
want(m, actor, "s5", 0x0003FFC0, 0x00015540, 0x5A5A);
print("s5 ok");

// S6: BAND 8, THE FLAT TOP OF THE CURVE. A magnitude of
// $440000 is band 8 and fraction 0, where the curve has
// reached $5000 and stays there: the step is $5000 >> 9, which
// is $28. This is the case that reads the band index at all,
// s1 to s5 all landing on band 0.
stage(m, slot, 0x00440000, 0x00000000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s6", 0x0003FF30, 0x00000000, 0x28);
print("s6 ok");

// S7: THE WRAP IS STRICTLY GREATER THAN $A0. Starting at $78,
// the step of $28 lands on exactly $A0, which $2626C's `ble`
// does NOT pay out: the accumulator stays and no score is
// asked for.
stage(m, slot, 0x00440000, 0x00000000, 0x78);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s7", 0x0003FF30, 0x00000000, 0xA0);
print("s7 ok");

// S8: AND ONE MORE WRAPS IT. From $79 the step reaches $A1,
// which is over, so $A0 comes off and the remainder is 1. S7
// and S8 are one apart on purpose: together they pin the
// comparison's edge, which `blt` or `bgt` in place of `ble`
// would move.
stage(m, slot, 0x00440000, 0x00000000, 0x79);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s8", 0x0003FF30, 0x00000000, 1);
print("s8 ok");

// S9: EQUAL AXES, where the two arms of the magnitude meet.
// $261DE is `bcs` and $25E9E in the sibling is `bls`, so the
// two routines take different arms on a tie; both arms compute
// the same value there, which is why no vector can hold them
// apart and this one only records that the tie is reached.
stage(m, slot, 0x00200000, 0x00200000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s9", 0x00040000, 0x00040000, 1);
print("s9 ok");

// S10: THE SMALLER AXIS IS SCALED BY THREE, and reading that
// took a y whose shifted LOW WORD is not zero. $261F6 is
// `move.w D0w,D3w` after an `lsr.l #3`, so only sixteen bits of
// the shifted axis survive: every case above has a y under
// $100000, where those bits are zero and the whole term
// vanishes. Dropping the multiply passed all nine: MEASURED.
//
// Here y is $108000, whose shift is $21000 and whose low word
// is $1000, so the term is $3000 and the magnitude $303000.
stage(m, slot, 0x00300000, 0x00108000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s10", 0x0003FC00, 0x00015EA0, 1);
print("s10 ok");

// S11: A NONZERO FRACTION, which no case above has either. A
// magnitude of $27000 is band 4 and fraction 7, where the curve
// steps from $1000 to $2000: the interpolation adds seven
// eighths of that difference, giving $1E00 and an odometer step
// of $F rather than the 8 the band alone would give.
//
// The cap is not reached here, so this case is the
// interpolation and nothing else.
stage(m, slot, 0x00027000, 0x00000000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s11", 0x00027000, 0x00000000, 0x0F);
print("s11 ok");

// S12: THE BAND IS FOUR BITS AND THE FIFTH IS DISCARDED.
// $2621C is `andi.w #$F`, so a magnitude whose shift lands on
// $90 reads entry 0 and not entry 16: the odometer steps by 1,
// where a five-bit mask would read the curve's last entry and
// step by $28. Every case above has a shift under $10 or one
// whose fifth bit is clear, so the wider mask passed all nine.
stage(m, slot, 0x00480000, 0x00000000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x40000]);
want(m, slot, "s12", 0x0003FFC0, 0x00000000, 1);
print("s12 ok");

// S13: SLOT 1 HAS THE ODOMETER TOO. $2620A compares against
// $4000FA, the second of the two, and nothing above uses it: a
// port testing only slot 0 passed all nine. The velocities are
// s6's, so the step is the same $28.
stage(m, 0x4000FA, 0x00440000, 0x00000000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [0x4000FA, 0x40000]);
want(m, 0x4000FA, "s13", 0x0003FF30, 0x00000000, 0x28);
print("s13 ok");

// S14: THE CAP IS COMPARED STRICTLY. At cap EQUAL to the
// magnitude the clamp is skipped, and this is the one case
// where that is visible: the factor at equality is not quite
// unity, so running the clamp would move both axes by a few
// units. Every case above is either well under the cap or well
// over it, so `<=` in place of `<` passed all nine.
stage(m, slot, 0x0003FF00, 0x00108000, 0);
h::plant(m, 0x401280, 0x261BC, "261bc", 300, [slot, 0x11FFA0]);
want(m, slot, "s14", 0x0003FF00, 0x00108000, 7);
print("s14 ok");

print("261bc ok: 14 vectors");
