// diff_1844a.rhai - ROM-vs-C differential for $1844A, the wave
// driver, ported as sis_enemy_tick. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1844a.rhai \
//     --machine marblemadness <roms>
//
// TWO GATES, THEN THIRTY-SIX RECORDS. Nothing happens unless the
// word at $400394 holds 3 AND the byte at $400760 is set. Then
// the stride-$10 records at $401650 are walked, each in one of
// two states told apart by the SIGN of its word at +2:
//
//   +2 >= 0  a countdown. Decrement; on reaching zero or less,
//            point +8 at $21342, set +2 to -1, insert a spawn
//            record, and remember this record as the lowest of
//            its group.
//   +2 <  0  only -1 exactly does anything: advance +8 by one
//            long, and if that lands on $FFFFFFFF, unqueue and
//            reload +2 from a table the id byte at +0 picks.
//
// THE TABLE THE RELOAD USES depends on that id: under $18 it is
// the ROM table at $242F6 indexed by id, and at $18 or over it
// is the table the POINTER at $400764 names, indexed by id less
// $18. J5 and J6 take both, because getting the bias wrong
// reads the right table at the wrong place and still looks
// plausible.
//
// A record whose +2 is -1 after all that gets the isometric
// pack run on it, which is the third call and the one that is
// easiest to drop.
//
// The three group sounds are not asserted here: they go to the
// sound latch rather than work RAM, and $158AC has its own
// differential. What these vectors own is the record walk.
//
// No boot is needed or wanted: every cell read is poked first.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb). This file predates the port and was
// written against `--machine`, the STOCK romset, where the entry
// patch is absent: as committed it compared Atari with Atari.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const GATE = 0x400394;
const ARM = 0x400760;
const RECS = 0x401650;
const SEQ = 0x401E00;
const TAB = 0x401E80;    // what the delay cursor is pointed at

// THE DELAY CURSOR IS THE RAM CELL AND IT HAS TO BE. This script PLANTS
// Atari's $1844A, and Atari's routine fetches the cursor from $400764
// with a movea.l; a case that staged the pointer anywhere else would
// stage our leg only and leave the planted one reading whatever the
// cell happened to hold.
//
// IT WAS A LOOKUP OF sis_enemy_delaycur IN build/rom3.elf FOR ONE
// COMMIT, after 1149d92 deleted the cell and made the cursor a
// free-standing C pointer. Every case here still passed, because both
// legs of each case read the staged table through OUR variable; what
// broke was check-effects 1844A, where Atari's planted routine read
// $400764 and found nothing. The cell is back and this is a plain poke
// again.
const CUR = 0x400764;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// All thirty-six records parked in the -1 state with their +8
// pointing at a long that is NOT the terminator, so a case sees
// only the record it stages.
fn stage(m, recs, seq, tab, ptr) {
    for k in 0..36 {
        let r = recs + k * 0x10;

        for j in 0..0x10 {
            h::poke8(m, r + j, 0);
        }
        h::poke16(m, r + 2, 0xFFFF);
        h::poke32(m, r + 8, seq);
    }
    for k in 0..8 {
        h::poke32(m, seq + k * 4, 0x1000 + k);
    }
    for k in 0..8 {
        h::poke16(m, tab + k * 2, 0x4400 + k);
    }
    h::poke32(m, ptr, tab);
    h::poke16(m, 0x400394, 3);
    h::poke8(m, 0x400760, 1);
}

// Park every record BUT the first in a countdown that will not
// expire, so the first is the only one the frame projects. The
// published pair is one pair of cells for the whole walk, so
// without this the vector reads whichever record went last.
fn only_first(m, recs) {
    for k in 1..36 {
        h::poke16(m, recs + k * 0x10 + 2, 5);
    }
}

fn call_1844a(m, label) {
    h::plant(m, 0x401280, 0x1844A, label, 400000, [])
}

h::arm_trap(m);

// J0: the state word is not 3, so nothing is touched.
stage(m, RECS, SEQ, TAB, CUR);
h::poke16(m, GATE, 2);
h::poke16(m, RECS + 2, 5);
call_1844a(m, "j0");
want(h::rd16(m, RECS + 2), 5, "j0 a state other than 3 does nothing");
vectors += 1;
print("j0 ok");

// J1: the arm byte clear, the other gate.
stage(m, RECS, SEQ, TAB, CUR);
h::poke8(m, ARM, 0);
h::poke16(m, RECS + 2, 5);
call_1844a(m, "j1");
want(h::rd16(m, RECS + 2), 5, "j1 a clear arm byte does nothing");
vectors += 1;
print("j1 ok");

// J2: a countdown that does not reach zero only decrements.
stage(m, RECS, SEQ, TAB, CUR);
h::poke16(m, RECS + 2, 5);
call_1844a(m, "j2");
want(h::rd16(m, RECS + 2), 4, "j2 the countdown decrements");
want(h::rd32(m, RECS + 8), SEQ, "j2 the pointer is untouched");
vectors += 1;
print("j2 ok");

// J3: a countdown reaching zero arms the record: +8 takes
// $21342 and +2 takes -1.
stage(m, RECS, SEQ, TAB, CUR);
h::poke16(m, RECS + 2, 1);
call_1844a(m, "j3");
want(h::rd16(m, RECS + 2), 0xFFFF, "j3 reaching zero sets -1");
// THE SEQUENCE IS OURS. $21342 was Atari's sis_enemy_seq; the routine
// arms the record with the C array's address, so the ELF is what this
// case can compare against.
want(h::rd32(m, RECS + 8), m.address(0, "sis_enemy_seq"),
     "j3 and points +8 at sis_enemy_seq");
vectors += 1;
print("j3 ok");

// J4: in the -1 state the pointer advances by one long, and a
// non-terminator there ends it.
stage(m, RECS, SEQ, TAB, CUR);
call_1844a(m, "j4");
want(h::rd32(m, RECS + 8), SEQ + 4, "j4 the pointer advances");
want(h::rd16(m, RECS + 2), 0xFFFF, "j4 and -1 is kept");
vectors += 1;
print("j4 ok");

// J5: the terminator with an id under $18, so +2 reloads from
// the ROM table at $242F6 indexed by the id.
stage(m, RECS, SEQ, TAB, CUR);
h::poke8(m, RECS, 3);
h::poke32(m, SEQ + 4, 0xFFFFFFFF);
call_1844a(m, "j5");
let want5 = h::rd16(m, 0x242F6 + 3 * 2);
want(h::rd16(m, RECS + 2), want5, "j5 an id under $18 uses $242F6");
vectors += 1;
print("j5 ok");

// J6: an id of $18 or over uses the table the delay cursor names, biased
// by $18. Id $1A therefore reads entry 2 of that table.
stage(m, RECS, SEQ, TAB, CUR);
h::poke8(m, RECS, 0x1A);
h::poke32(m, SEQ + 4, 0xFFFFFFFF);
call_1844a(m, "j6");
want(h::rd16(m, RECS + 2), 0x4402, "j6 an id over $18 biases by $18");
vectors += 1;
print("j6 ok");

// J7: the walk reaches the last of the thirty-six records, which
// a wrong count or stride would miss.
stage(m, RECS, SEQ, TAB, CUR);
h::poke16(m, RECS + 35 * 0x10 + 2, 5);
call_1844a(m, "j7");
want(h::rd16(m, RECS + 35 * 0x10 + 2), 4, "j7 the last record is walked");
vectors += 1;
print("j7 ok");

// J8: THE TERMINATOR IS A LONG AND NOT A WORD. Every sequence
// value above is either $FFFFFFFF or small, and reading the
// cursor as a word agrees with reading it as a long on both:
// $FFFFFFFF's high word is $FFFF and $00001000's is zero. A
// long of $FFFF0000 separates them. It is NOT the terminator, so
// the walk must carry on and leave the delay at -1.
stage(m, RECS, SEQ, TAB, CUR);
h::poke32(m, SEQ + 4, 0xFFFF0000);
h::poke8(m, RECS, 3);
call_1844a(m, "j8");
want(h::rd16(m, RECS + 2), 0xFFFF, "j8 a high word of -1 is not a terminator");
want(h::rd32(m, RECS + 8), SEQ + 4, "j8 and the cursor stays on it");
vectors += 1;
print("j8 ok");

// J9: THE PROJECTION, which nothing above reads. A record whose
// countdown expires is projected in the same frame, so staging
// a delay of 1 and reading +$C afterwards is what checks
// $18972 at all. EVERY ONE OF ITS FIVE BREAKS PASSED THE EIGHT
// VECTORS ABOVE: the tile scale, the column's bias, the two
// axes exchanged, the height dropped from the row, and the
// published pair not written. MEASURED.
//
// Tile (3, 5), height $100, the frame's ground base $200. The
// scaled pair is (24, 40), so the column is 40 - 24 + $88 and
// the row is $100 + $200 + $54 less (24 + 40) / 2.
stage(m, RECS, SEQ, TAB, CUR);
h::poke16(m, RECS + 2, 1);
h::poke8(m, RECS + 4, 3);
h::poke8(m, RECS + 5, 5);
h::poke16(m, RECS + 6, 0x0100);
h::poke16(m, 0x40097E, 0x0200);
only_first(m, RECS);
call_1844a(m, "j9");
want(h::rd32(m, RECS + 0xC), 0x00980334, "j9 the projected position");
want(h::rd16(m, 0x400690), 24, "j9 the published x");
want(h::rd16(m, 0x400692), 40, "j9 the published y");
vectors += 1;
print("j9 ok");

// J10: AND THE TILE BYTES ARE SIGNED. A tile x of -2 scales to
// -16, which the column adds rather than subtracts; a port
// reading the byte unsigned would scale $FE to 2032 and land
// nowhere near. Height and ground base both zero here, so the
// row is $54 less half of 8.
stage(m, RECS, SEQ, TAB, CUR);
h::poke16(m, RECS + 2, 1);
h::poke8(m, RECS + 4, 0xFE);
h::poke8(m, RECS + 5, 3);
h::poke16(m, RECS + 6, 0);
h::poke16(m, 0x40097E, 0);
only_first(m, RECS);
call_1844a(m, "j10");
want(h::rd32(m, RECS + 0xC), 0x00B00050, "j10 a negative tile byte");
want(h::rd16(m, 0x400690), 0xFFF0, "j10 the published x is negative");
vectors += 1;
print("j10 ok");

// J11: THE PROJECTION AFTER BOTH ARMS, which is a SECOND call
// for a record that just expired and the ONLY call for one that
// was already detaching. J9 and J10 cannot tell them apart,
// because the expiry arm projects too: deleting the one after
// the arms passed both. MEASURED.
//
// Here record 0 arrives already at -1 with a cursor that does
// not reach a terminator, so it takes neither arm's projection
// and only the one after them.
stage(m, RECS, SEQ, TAB, CUR);
only_first(m, RECS);
h::poke8(m, RECS + 4, 3);
h::poke8(m, RECS + 5, 5);
h::poke16(m, RECS + 6, 0x0100);
h::poke16(m, 0x40097E, 0x0200);
call_1844a(m, "j11");
want(h::rd16(m, RECS + 2), 0xFFFF, "j11 the record is still detaching");
want(h::rd32(m, RECS + 0xC), 0x00980334, "j11 and was projected anyway");
vectors += 1;
print("j11 ok");

// J12: ONLY -1 EXACTLY, in BOTH places that test the delay for
// it. Every record staged above is either counting down or at
// -1, so widening either test to "any negative" passed all
// eleven. MEASURED. A record at -2 must have its cursor left
// alone AND must not be projected.
stage(m, RECS, SEQ, TAB, CUR);
only_first(m, RECS);
h::poke16(m, RECS + 2, 0xFFFE);
h::poke32(m, RECS + 0xC, 0x5A5A5A5A);
h::poke8(m, RECS + 4, 3);
h::poke8(m, RECS + 5, 5);
call_1844a(m, "j12");
want(h::rd16(m, RECS + 2), 0xFFFE, "j12 a delay of -2 is left alone");
want(h::rd32(m, RECS + 8), SEQ, "j12 and its cursor does not advance");
want(h::rd32(m, RECS + 0xC), 0x5A5A5A5A, "j12 and it is not projected");
vectors += 1;
print("j12 ok");

// TWO BREAKS NOTHING HERE CAN CATCH, and nothing else can
// either:
//
//   - WRITING THE ROW'S HALVING AS A DIVIDE rather than an
//     arithmetic shift. The two differ only on a negative odd
//     sum, and both scaled tiles are multiples of eight, so the
//     sum is always even.
//
//   - DROPPING THE PROJECTION FROM THE EXPIRY ARM. That arm
//     sets the delay to -1, so the test after both arms
//     projects the record anyway: the ROM calls $18972 twice
//     for a record that expires this frame, with the same
//     record both times, and the second call cannot be told
//     from the first.
//
// Both are kept because they are what the 68010 does.

print("diff_1844a: " + vectors + " vectors ok");
