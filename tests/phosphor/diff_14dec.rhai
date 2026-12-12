// diff_14dec.rhai - ROM-vs-C differential for $14DEC, the foe
// waypoint picker, ported as sis_14dec. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14dec.rhai \
//     --machine marblemadness <roms>
//
// WHAT THE ROUTINE DOES. Given a foe slot record, it walks the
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

// J2: an empty list - the terminator is the first entry - so
// the loop body never runs and the caller's D6 is stored.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, []);
want(call_14dec(m, REC, D6MARK, "j2"), D6MARK, "j2 empty list stores D6");
vectors += 1;
print("j2 ok");

// J3: dx of 64 scores exactly 16*64 = $400, and the compare
// rejects on equal, so nothing wins and D6 is stored again.
// This is the threshold boundary from the far side.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[-54, 10]]);
want(call_14dec(m, REC, D6MARK, "j3"), D6MARK, "j3 score $400 is rejected");
vectors += 1;
print("j3 ok");

// J4: one less, dx of 63 scoring $3F0, and the same entry now
// wins. J3 and J4 together pin the comparison as strict.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[-53, 10]]);
want(call_14dec(m, REC, D6MARK, "j4"), LIST, "j4 score $3F0 is accepted");
vectors += 1;
print("j4 ok");

// J5: every entry out of range leaves D6 even though the list
// is not empty, which J2 alone would not separate.
stage(m, REC, LIST, 10, 10);
put_list(m, LIST, [[-54, 10], [10, -54], [-54, -54]]);
want(call_14dec(m, REC, D6MARK, "j5"), D6MARK,
     "j5 all out of range stores D6");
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
// an x that would otherwise score 0; the list must end there,
// so nothing is scanned and D6 is stored. A port whose loop
// condition were && would score entry 0 and return LIST.
stage(m, REC, LIST, 10, 10);
h::poke8(m, LIST, 10);
h::poke8(m, LIST + 1, 0xFF);
h::poke8(m, LIST + 4, 10);
h::poke8(m, LIST + 5, 10);
h::poke8(m, LIST + 8, 0xFF);
h::poke8(m, LIST + 9, 0xFF);
want(call_14dec(m, REC, D6MARK, "j7"), D6MARK,
     "j7 ends on the Y byte alone");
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
