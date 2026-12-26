// diff_1bc88.rhai - ROM-vs-C differential for $1BC88, marble
// against marble, ported as sis_marble_bump. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1bc88.rhai \
//     --machine marblemadness <roms>
//
// Call shape: link.w then movem.l, so the one argument - the
// record pointer - is at A6+8, and the answer is a WORD in D0.
//
// THE FOUR RECORDS ARE REAL ADDRESSES AND NOT STAGED. $24AC6
// names sis_slots[0] at $400018, sis_slots[1] at $4000FA,
// sis_marbrec[0] at $4009A4 and sis_marbrec[1] at $400A20, and
// the routine compares the argument against the first two BY
// ADDRESS to decide whether it is a player. A staged copy
// somewhere else would answer "not a player" for all four and
// every vector would take the same arm, so these vectors stage
// the real records in place.
//
// WHAT THE VECTORS ASSERT. The answer word, both records'
// velocity longs, the argument's three position longs, and on
// the non-player arms the stun word at +$6C, the mode and the
// drag. The cue and the squash call reach routines of their
// own and are oracle_effects' business.

import "mach" as h;

// THE MODDED SET, so the port is compared against Atari's
// routine rather than against itself (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");
let a = open_lenient("marblemadness", "/home/pjl/ws/mame-runtime/roms");

const LEVEL = 0x400394;
const PUB_X = 0x400690;
const PUB_Y = 0x400692;
const NORM = 0x400694;
const SAVE_X = 0x400684;
const SAVE_Y = 0x400688;
const SAVE_G = 0x40068C;
const P0 = 0x400018;
const P1 = 0x4000FA;
const M0 = 0x4009A4;
const M1 = 0x400A20;

// Clear the four records and plant one pair's worth of state.
// `who` is the record the call is made on and `foe` the one it
// should meet; both are real addresses from the list above.
// Rhai function bodies cannot see the consts above, so the four
// record addresses and the published cells are spelled again here.
fn setup(mm, level, who, foe, foe_x, foe_y, foe_g, foe_mode, cls) {
    h::budget(mm, 2);
    for base in [0x400018, 0x4000FA, 0x4009A4, 0x400A20] {
        for i in 0..0x7C {
            h::poke8(mm, base + i, 0);
        }
    }
    h::poke16(mm, 0x400394, level);
    // The published position is where the caller left the
    // moving record; $1BC88 reads these three and never the
    // record's own +$C for the comparison.
    h::poke16(mm, 0x400690, 0x20);
    h::poke16(mm, 0x400692, 0x20);
    h::poke16(mm, 0x400694, 0x10);
    // The saved triple, which the hit restores into the record.
    h::poke32(mm, 0x400684, 0x00200000);
    h::poke32(mm, 0x400688, 0x00200000);
    h::poke32(mm, 0x40068C, 0x00100000);

    h::poke8(mm, who + 0x18, 1);
    h::poke8(mm, who + 0x58, cls);
    h::poke32(mm, who + 0x00, 0x00030000);
    h::poke32(mm, who + 0x04, 0x00020000);
    // A record whose velocity should be negative says so by its
    // cls: the field is otherwise only read for the value ten, so
    // a vector can borrow it to ask for a signed velocity without
    // another parameter on every call below.
    if cls == 0x77 {
        h::poke8(mm, who + 0x58, 0);
        h::poke32(mm, who + 0x00, 0xFFFD0000);
        h::poke32(mm, foe + 0x00, 0xFFFC0000);
    }
    h::poke32(mm, who + 0x0C, 0x00990000);
    h::poke32(mm, who + 0x10, 0x00990000);
    h::poke32(mm, who + 0x14, 0x00990000);

    h::poke8(mm, foe + 0x18, 1);
    h::poke8(mm, foe + 0x1A, foe_mode);
    h::poke32(mm, foe + 0x00, 0x00010000);
    h::poke32(mm, foe + 0x04, 0x00040000);
    h::poke32(mm, foe + 0x0C, foe_x);
    h::poke32(mm, foe + 0x10, foe_y);
    h::poke32(mm, foe + 0x14, foe_g);
    h::poke16(mm, foe + 0x6C, 0xFFFF);
    h::arm_trap(mm);
}

// Run one vector on both machines and compare everything the
// routine can touch on the pair.
fn vector(mm, aa, label, level, who, foe, fx, fy, fg, mode, cls) {
    let got = [];
    for leg in [[aa, "rom"], [mm, "our"]] {
        let e = leg[0];
        setup(e, level, who, foe, fx, fy, fg, mode, cls);
        let ans = h::plant(e, 0x401280, 0x1BC88, label + "-" + leg[1], 7,
                           [who]);
        let row = [ans & 0xFFFF];
        for base in [who, foe] {
            row.push(h::rd32(e, base + 0x00));
            row.push(h::rd32(e, base + 0x04));
            row.push(h::rd32(e, base + 0x0C));
            row.push(h::rd32(e, base + 0x10));
            row.push(h::rd32(e, base + 0x14));
            row.push(h::rd16(e, base + 0x6C));
            row.push(h::rd8(e, base + 0x1A));
            row.push(h::rd8(e, base + 0x56));
            row.push(h::rd8(e, base + 0x18));
        }
        got.push(row);
    }
    let names = ["answer",
                 "who vel_x", "who vel_y", "who pos_x", "who pos_y",
                 "who ground", "who +$6C", "who mode", "who drag",
                 "who status",
                 "foe vel_x", "foe vel_y", "foe pos_x", "foe pos_y",
                 "foe ground", "foe +$6C", "foe mode", "foe drag",
                 "foe status"];
    for k in 0..names.len() {
        if got[0][k] != got[1][k] {
            throw label + ": " + names[k] + " rom=$" + got[0][k].to_hex() +
                  " our=$" + got[1][k].to_hex();
        }
    }
    got[0][0]
}

h::arm_trap(m);
h::arm_trap(a);
let vectors = 0;

// T0: TWO PLAYERS MEETING, which is the arm with the SMALLER
// push: both are players, so the shift is twelve. The foe sits
// one tile away on each axis, well inside the window.
let r = vector(m, a, "both-players", 0, P0, P1,
               0x001F0000, 0x001F0000, 0x00100000, 0, 0);
if r == 0 { throw "both-players: expected a hit"; }
vectors += 1;

// T1: A PLAYER AND A MARBLE RECORD, the MIXED pair, whose shift
// is fourteen. Level 1 so the walk reaches all four records;
// level 0 counts only two and would never look at $4009A4.
r = vector(m, a, "mixed", 1, P0, M0,
           0x001F0000, 0x001F0000, 0x00100000, 0, 0);
if r == 0 { throw "mixed: expected a hit"; }
vectors += 1;

// T2: AND THE PAIR THE OTHER WAY ROUND, called on the marble
// record. The stun arm now fires on the ARGUMENT rather than on
// the foe, which is the half a one-sided vector cannot see.
r = vector(m, a, "mixed-rev", 1, M0, P0,
           0x001F0000, 0x001F0000, 0x00100000, 0, 0);
if r == 0 { throw "mixed-rev: expected a hit"; }
vectors += 1;

// T3: TWO MARBLE RECORDS, which is neither-is-a-player: the
// shift is twelve again and BOTH get stunned.
r = vector(m, a, "both-marbles", 1, M0, M1,
           0x001F0000, 0x001F0000, 0x00100000, 0, 0);
if r == 0 { throw "both-marbles: expected a hit"; }
vectors += 1;

// T4: THE LEVEL COUNT. The same pair as T1 on level 0, where
// the walk stops after the two slots and never reaches $4009A4.
r = vector(m, a, "level0-count", 0, P0, M0,
           0x001F0000, 0x001F0000, 0x00100000, 0, 0);
if r != 0 { throw "level0-count: level 0 should not reach a marble record"; }
vectors += 1;

// T5: SEVEN APART ON ONE AXIS, WHICH THE BLEND REJECTS. The
// window at $1BD0A admits -7 to 7 inclusive, but seven on one
// axis blends to 7*16 = 112, and $1BDA0 wants UNDER $70 = 112.
// So the window is strictly looser than the blend on both tile
// axes and the largest difference that can hit is six.
//
// THAT MAKES THE TWO TILE WINDOWS UNOBSERVABLE through the
// answer at any position the game can hold, and T6 is the only
// vector here that can see them at all.
r = vector(m, a, "x-seven", 0, P0, P1,
           0x00190000, 0x00200000, 0x00100000, 0, 0);
if r != 0 { throw "x-seven: the blend should reject seven apart"; }
vectors += 1;

// T6: THE X WINDOW, reached the only way it can be. The blend
// multiplies the absolute difference by sixteen in a WORD, so a
// difference of $1000 wraps that product to zero and blends to
// nothing: without the window this pair would be the closest
// thing on the board. A port that dropped the window, or
// widened it, hits here and misses everywhere else.
//
// NO POSITION IN PLAY REACHES THIS. A tile index is a byte, so
// the difference cannot pass 255 from real positions; this is
// a staged input, and it is staged because it is the only one
// that distinguishes the window from the blend.
r = vector(m, a, "x-window", 0, P0, P1,
           0x10200000, 0x00200000, 0x00100000, 0, 0);
if r != 0 { throw "x-window: $1000 apart should miss"; }
vectors += 1;

// T7: AND THE SAME ON Y, since the two windows are separate
// instructions and a port could keep one and lose the other.
r = vector(m, a, "y-window", 0, P0, P1,
           0x00200000, 0x10200000, 0x00100000, 0, 0);
if r != 0 { throw "y-window: $1000 apart on y should miss"; }
vectors += 1;

// T8 AND T9: THE GROUND WINDOW, which is -14 to 14 and so
// WIDER than the other two. The norm is $10, so $02 is fourteen
// away and hits while $01 is fifteen and does not. A port that
// used the tile window here would reject both.
r = vector(m, a, "gnd-edge-in", 0, P0, P1,
           0x00200000, 0x00200000, 0x00020000, 0, 0);
if r == 0 { throw "gnd-edge-in: fourteen apart should hit"; }
vectors += 1;

r = vector(m, a, "gnd-edge-out", 0, P0, P1,
           0x00200000, 0x00200000, 0x00010000, 0, 0);
if r != 0 { throw "gnd-edge-out: fifteen apart should miss"; }
vectors += 1;

// T10: THE BLENDED DISTANCE, which is what rejects a pair that
// passed all three windows. Seven on each axis gives
// 7*16 + 7*6 = 154, over the limit of $70, so a corner-to-corner
// pair inside the box is still too far.
r = vector(m, a, "corner-too-far", 0, P0, P1,
           0x00190000, 0x00190000, 0x00100000, 0, 0);
if r != 0 { throw "corner-too-far: the blend should reject this"; }
vectors += 1;

// T11: AND JUST INSIDE THE BLEND. Six on one axis and zero on
// the other is 96, under $70 = 112.
r = vector(m, a, "blend-in", 0, P0, P1,
           0x001A0000, 0x00200000, 0x00100000, 0, 0);
if r == 0 { throw "blend-in: ninety-six should be near enough"; }
vectors += 1;

// T12, T13 AND T14: THE THREE BARRED MODES. A foe in mode 4, 2
// or $0B is skipped however close it is, and nothing else is.
for mode in [4, 2, 0x0B] {
    r = vector(m, a, "mode" + mode, 0, P0, P1,
               0x001F0000, 0x001F0000, 0x00100000, mode, 0);
    if r != 0 { throw "mode" + mode + ": a barred mode should miss"; }
    vectors += 1;
}

// T15: AND A MODE THAT IS NOT BARRED, so the three tests above
// are not passing because every mode misses. Mode 3 is next to
// two of the barred ones and hits.
r = vector(m, a, "mode3", 0, P0, P1,
           0x001F0000, 0x001F0000, 0x00100000, 3, 0);
if r == 0 { throw "mode3: an unbarred mode should hit"; }
vectors += 1;

// T16: THE ARGUMENT'S OWN cls OF TEN, which bars the collision
// from the other side. Read on the record passed in, not on the
// foe.
r = vector(m, a, "cls10", 0, P0, P1,
           0x001F0000, 0x001F0000, 0x00100000, 0, 10);
if r != 0 { throw "cls10: a cls of ten should bar the hit"; }
vectors += 1;

// T17: AND A cls OF NINE, so T15 is about the value and not
// about the field being read at all.
r = vector(m, a, "cls9", 0, P0, P1,
           0x001F0000, 0x001F0000, 0x00100000, 0, 9);
if r == 0 { throw "cls9: only ten bars the hit"; }
vectors += 1;

// T18: A DEAD FOE. Status is the first gate and setup leaves it
// at 1, so this vector clears it afterwards.
setup(m, 0, P0, P1, 0x001F0000, 0x001F0000, 0x00100000, 0, 0);
setup(a, 0, P0, P1, 0x001F0000, 0x001F0000, 0x00100000, 0, 0);
h::poke8(m, P1 + 0x18, 0);
h::poke8(a, P1 + 0x18, 0);
h::arm_trap(m);
h::arm_trap(a);
let ar = h::plant(a, 0x401280, 0x1BC88, "dead-rom", 7, [P0]);
let mr = h::plant(m, 0x401280, 0x1BC88, "dead-our", 7, [P0]);
if (ar & 0xFFFF) != (mr & 0xFFFF) {
    throw "dead-foe: answer rom=" + (ar & 0xFFFF) + " our=" + (mr & 0xFFFF);
}
if (ar & 0xFFFF) != 0 { throw "dead-foe: a dead foe should miss"; }
vectors += 1;

// T20: THE MINOR AXIS'S WEIGHT, which is three eighths and the
// only vector that can see it. Six and three blend to
// 6*16 + 3*6 = 114, over $70 = 112, so the pair misses; at any
// weight under six it would be under 112 and hit. Every other
// vector here has one axis at zero, where the weight multiplies
// nothing.
r = vector(m, a, "blend-weight", 0, P0, P1,
           0x001A0000, 0x001D0000, 0x00100000, 0, 0);
if r != 0 { throw "blend-weight: six and three should blend over the limit"; }
vectors += 1;

// T21: AND THE PAIR ONE TILE CLOSER, so T20 fails for its blend
// and not because a minor axis of three misses on its own.
// 6*16 + 2*6 = 108, under the limit.
r = vector(m, a, "blend-weight-in", 0, P0, P1,
           0x001A0000, 0x001E0000, 0x00100000, 0, 0);
if r == 0 { throw "blend-weight-in: six and two should hit"; }
vectors += 1;

// T22: THE WEIGHT FROM THE OTHER SIDE. T20 and T21 straddle the
// limit at a major axis of six, where the headroom is sixteen
// and so only a LIGHTER weight shows: three eighths and a
// quarter both admit two and reject three. Five and five has a
// headroom of thirty-two: 5*16 + 5*6 = 110 hits, and at any
// weight above six it would be over 112 and miss.
r = vector(m, a, "blend-weight-hi", 0, P0, P1,
           0x001B0000, 0x001B0000, 0x00100000, 0, 0);
if r == 0 { throw "blend-weight-hi: five and five should hit"; }
vectors += 1;

// T23: A NEGATIVE VELOCITY, which the push table's index has to
// take the absolute value of: $24AD6 has eight entries and a
// velocity of -3 would index $FFFD. The cls of $77 asks setup
// for the signed pair; see the note there.
r = vector(m, a, "neg-velocity", 1, P0, M0,
           0x001F0000, 0x001F0000, 0x00100000, 0, 0x77);
if r == 0 { throw "neg-velocity: expected a hit"; }
vectors += 1;

// T19: THE SQUASH ARM, which needs the ground difference at or
// above zero AND the argument's support_state nonzero. T0
// through T17 all leave support_state clear, so none of them
// reaches it.
setup(m, 1, P0, M0, 0x001F0000, 0x001F0000, 0x00100000, 0, 0);
setup(a, 1, P0, M0, 0x001F0000, 0x001F0000, 0x00100000, 0, 0);
h::poke8(m, P0 + 0x36, 1);
h::poke8(a, P0 + 0x36, 1);
h::arm_trap(m);
h::arm_trap(a);
h::plant(a, 0x401280, 0x1BC88, "squash-rom", 7, [P0]);
h::plant(m, 0x401280, 0x1BC88, "squash-our", 7, [P0]);
// The squashed record is taken out of play: status 2, which the
// non-squash vectors leave at 1.
if h::rd8(a, M0 + 0x18) != h::rd8(m, M0 + 0x18) {
    throw "squash: status rom=" + h::rd8(a, M0 + 0x18) +
          " our=" + h::rd8(m, M0 + 0x18);
}
if h::rd8(a, M0 + 0x18) != 2 {
    throw "squash: expected the foe to be taken out of play, got " +
          h::rd8(a, M0 + 0x18);
}
vectors += 1;

// T24: THE SQUASH'S GROUND TEST, which T19 cannot see because
// its difference is exactly zero. Here the foe sits one step
// HIGHER, so the difference is -1 and the squash must not run
// however the support state reads.
setup(m, 1, P0, M0, 0x001F0000, 0x001F0000, 0x00110000, 0, 0);
setup(a, 1, P0, M0, 0x001F0000, 0x001F0000, 0x00110000, 0, 0);
h::poke8(m, P0 + 0x36, 1);
h::poke8(a, P0 + 0x36, 1);
h::arm_trap(m);
h::arm_trap(a);
h::plant(a, 0x401280, 0x1BC88, "above-rom", 7, [P0]);
h::plant(m, 0x401280, 0x1BC88, "above-our", 7, [P0]);
if h::rd8(a, M0 + 0x18) != h::rd8(m, M0 + 0x18) {
    throw "squash-above: status rom=" + h::rd8(a, M0 + 0x18) +
          " our=" + h::rd8(m, M0 + 0x18);
}
if h::rd8(a, M0 + 0x18) != 1 {
    throw "squash-above: a foe above us should stay in play, got " +
          h::rd8(a, M0 + 0x18);
}
vectors += 1;

print("diff_1bc88: " + vectors + " vectors ok");
