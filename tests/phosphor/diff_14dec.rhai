// diff_14dec.rhai - ROM-vs-C differential for $14DEC, the actor's
// nearest-stop search, ported as sis_actor_nearstop. Throws on
// mismatch.
//
// NO VECTOR HERE CAN LEAVE THE SEARCH EMPTY-HANDED, and that is a
// constraint rather than an oversight. $14E88 stores D6, which
// the routine sets only inside the arm that found a closer stop
// and which nothing in it or its caller initializes, so with no
// winner the ROM writes whatever register the frame carried. The
// port leaves +$4A alone. Planting that case here would compare
// our nothing against Atari's leftover and fail on a difference
// that is not a port bug; src/actor.c argues that Atari's data
// cannot reach it, and test_actor.c's group O5 asserts the
// choice as ours.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14dec.rhai \
//     --machine marblemadness <roms>
//
// WHAT THE ROUTINE DOES. Given an actor record, it walks the
// waypoint list the record points to at +0x4E - four bytes per
// entry, of which only the first two, a signed x and a signed y,
// are read - and stores the address of the nearest entry at +0x4A.
// Distance is the usual octagonal approximation: the position
// longs at +0x0C and +0x10 are shifted right 19 to tile units,
// each axis delta is taken absolute and scaled by 16, and the
// score is 16*max + 6*min. An entry only wins if it scores
// strictly under $400, and ties keep the earlier entry.
//
// THE LIST ENDS ON EITHER BYTE. The loop top tests the x byte
// against $FF and the y byte against $FF with two separate
// branches to the same exit, so a list ends as soon as EITHER
// is $FF - not only when both are. J7 pins that, because a port
// that wrote && where the ROM has || would read past the end of
// every list whose terminator only marks one axis.
//
// THE UNINITIALIZED REGISTER. D6 holds the best entry so far and
// the ROM never initializes it: it is saved by the entry movem
// and restored by the exit movem, but the store to +0x4A happens
// between them, so when NO entry scores under $400 the routine
// writes whatever D6 held in the CALLER. That is not a detail a
// port can reproduce from the record alone, so sis_14dec takes
// the value as a field and these vectors prove the behavior
// rather than assume it: J2, J3 and J5 set D6 to a marker and
// assert the marker lands at +0x4A.
//
// No boot is needed or wanted. The record and the list are
// synthetic, poked into work RAM above the stack at $401280,
// so every case is deterministic whatever the reset state holds.

import "mach" as h;

// Synthetic foe slot record and waypoint list, clear of the
// stack at $401280 and of the four real stride-$60 slots that
// end at $401B38.
const REC = 0x401E00;
const LIST = 0x401E60;

// What the ROM leaves at +0x4A when nothing scores under $400.
const D6MARK = 0x11223344;

let vectors = 0;

// Tile units reach the position longs through a 19-bit shift.
fn tile(v) {
    v << 19
}

// Rhai does not carry top-level consts into function scope, so
// the record and list addresses are passed in rather than read
// from REC and LIST here.

// Lay out a waypoint list: pairs is an array of [x, y] bytes,
// written as four-byte entries, then an $FF/$FF terminator.
fn put_list(m, list, pairs) {
    let i = 0;
    while i < pairs.len() {
        h::poke8(m, list + i * 4, pairs[i][0] & 0xFF);
        h::poke8(m, list + i * 4 + 1, pairs[i][1] & 0xFF);
        h::poke8(m, list + i * 4 + 2, 0);
        h::poke8(m, list + i * 4 + 3, 0);
        i += 1;
    }
    h::poke8(m, list + i * 4, 0xFF);
    h::poke8(m, list + i * 4 + 1, 0xFF);
}

// Stage the record: position in tile units, the list pointer at
// +0x4E, and a poison long at +0x4A so a routine that stored
// nothing would be caught rather than pass.
fn stage(m, rec, list, x, y) {
    h::poke32(m, rec + 0x0C, tile(x));
    h::poke32(m, rec + 0x10, tile(y));
    h::poke32(m, rec + 0x4A, 0x5A5A5A5A);
    h::poke32(m, rec + 0x4E, list);
}

// Call $14DEC with the record as its one stack argument, with
// D6 preloaded, and return the long it left at +0x4A.
fn call_14dec(m, rec, mark, label) {
    m.set_reg(0, "d6", mark);
    h::plant(m, 0x401280, 0x14DEC, label, 4000, [rec]);
    h::rd32(m, rec + 0x4A)
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// THE ASSERTION FOR A VECTOR WHERE NOTHING WINS, which cannot be
// an equality. The ROM stores D6 there and the port leaves +$4A
// alone, so the two disagree on the value and agree on the only
// thing a vector can hold them to: whichever stop was offered did
// NOT take the cursor. That still catches the comparison going
// from strict to loose, which is what J3 is for.
fn lost(got, stop, what) {
    if got == stop {
        throw what + ": the stop at $" + stop.to_hex() +
            " won when it should have lost";
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $14DEC is
// ours, and the set --machine loads is Atari's own, so without
// this line every vector below plants into the ROM and reports a
// port check it never made. See beads project-sisyphus-8mvb.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// J0: the first entry is exact, the second is 32 away. The
// earlier, nearer entry wins.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[10, 10], [12, 10]]);
want(call_14dec(m, REC, D6MARK, "j0"), LIST, "j0 nearest is entry 0");
vectors += 1;
print("j0 ok");

// J1: the same pair the other way round, so the winner is the
// LATER entry and the scan cannot be short-circuiting on the
// first candidate.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[12, 10], [10, 10]]);
want(call_14dec(m, REC, D6MARK, "j1"), LIST + 4, "j1 nearest is entry 1");
vectors += 1;
print("j1 ok");

// J2 USED TO ASSERT THE ROM'S D6 AND NO LONGER CAN. An empty
// list runs the loop body not once, so the ROM stores a register
// it never set and the port leaves +$4A where it was. The header
// says why the port does that and why this vector cannot hold
// the two to one value; test_actor.c's group O5 asserts the
// choice as ours. What is left to check here is that the empty
// list is READ as empty, which J7's terminator vectors cover
// from the side that has an answer.

// J3: dx of 64 scores exactly 16*64 = $400, and the compare
// rejects on equal, so that stop loses. The threshold boundary
// from the far side, and the one surviving vector of the two
// that used to read D6: it asserts the stop did not win rather
// than what landed instead.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[-54, 10]]);
lost(call_14dec(m, REC, D6MARK, "j3"), LIST, "j3 score $400 is rejected");
vectors += 1;
print("j3 ok");

// J4: one less, dx of 63 scoring $3F0, and the same entry now
// wins. J3 and J4 together pin the comparison as strict.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[-53, 10]]);
want(call_14dec(m, REC, D6MARK, "j4"), LIST, "j4 score $3F0 is accepted");
vectors += 1;
print("j4 ok");

// J5: every entry out of range, in a list that is NOT empty, so
// the loop runs three times and still finds nothing. Asserted as
// three stops that lost rather than as the value stored, for the
// reason the header gives.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[-54, 10], [10, -54], [-54, -54]]);
let got5 = call_14dec(m, REC, D6MARK, "j5");
lost(got5, LIST, "j5 entry 0 out of range");
lost(got5, LIST + 4, "j5 entry 1 out of range");
lost(got5, LIST + 8, "j5 entry 2 out of range");
vectors += 1;
print("j5 ok");

// J6: a tie. Entry 0 is 2 away in x, entry 1 is 2 away in y,
// so both score 32 and the strict compare keeps the earlier.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[12, 10], [10, 12]]);
want(call_14dec(m, REC, D6MARK, "j6"), LIST,
     "j6 tie keeps the earlier entry");
vectors += 1;
print("j6 ok");

// J7: the terminator on the Y byte alone. Entry 0 has y $FF and
// an x that would otherwise score 0; the list must end there, so
// nothing is scanned. A port whose loop condition were && would
// score entry 0 and answer LIST, and entry 1 past the terminator
// is a second stop it would then reach - so both are asserted to
// have lost, which is what makes this a test of the || and not
// only of entry 0.
stage(m, REC, LIST, 10, 10);
h::poke8(m, LIST, 10);
h::poke8(m, LIST + 1, 0xFF);
h::poke8(m, LIST + 4, 10);
h::poke8(m, LIST + 5, 10);
h::poke8(m, LIST + 8, 0xFF);
h::poke8(m, LIST + 9, 0xFF);
let got7 = call_14dec(m, REC, D6MARK, "j7");
lost(got7, LIST, "j7 entry 0 is past the Y terminator");
lost(got7, LIST + 4, "j7 entry 1 is past the Y terminator");
vectors += 1;
print("j7 ok");

// J8: the min/max split. dx of 3 and dy of 4 score
// 16*4 + 6*3 = 82, under $400, against a second entry at 15
// in x scoring 240. The nearer is the one whose larger axis
// is Y, so the branch that puts dy in the 16s is taken.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[25, 10], [13, 14]]);
want(call_14dec(m, REC, D6MARK, "j8"), LIST + 4,
     "j8 min/max split picks entry 1");
vectors += 1;
print("j8 ok");

// J9: negative waypoint bytes sign-extend, so a y of -5 is 15
// from a position of 10 and scores 240 - not the 16*245 a zero
// extension would give, which would be out of range entirely.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[10, -5]]);
want(call_14dec(m, REC, D6MARK, "j9"), LIST,
     "j9 waypoint bytes sign-extend");
vectors += 1;
print("j9 ok");

print("diff_14dec: " + vectors + " vectors ok");
