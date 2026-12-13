// diff_1844a.rhai - ROM-vs-C differential for $1844A, the wave
// driver, ported as sis_1844a. Throws on mismatch.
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

const GATE = 0x400394;
const ARM = 0x400760;
const RECS = 0x401650;
const PTR764 = 0x400764;
const SEQ = 0x401E00;
const TAB = 0x401E80;    // what $400764 is pointed at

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

fn call_1844a(m, label) {
    h::plant(m, 0x401280, 0x1844A, label, 400000, [])
}

h::arm_trap(m);

// J0: the state word is not 3, so nothing is touched.
stage(m, RECS, SEQ, TAB, PTR764);
h::poke16(m, GATE, 2);
h::poke16(m, RECS + 2, 5);
call_1844a(m, "j0");
want(h::rd16(m, RECS + 2), 5, "j0 a state other than 3 does nothing");
vectors += 1;
print("j0 ok");

// J1: the arm byte clear, the other gate.
stage(m, RECS, SEQ, TAB, PTR764);
h::poke8(m, ARM, 0);
h::poke16(m, RECS + 2, 5);
call_1844a(m, "j1");
want(h::rd16(m, RECS + 2), 5, "j1 a clear arm byte does nothing");
vectors += 1;
print("j1 ok");

// J2: a countdown that does not reach zero only decrements.
stage(m, RECS, SEQ, TAB, PTR764);
h::poke16(m, RECS + 2, 5);
call_1844a(m, "j2");
want(h::rd16(m, RECS + 2), 4, "j2 the countdown decrements");
want(h::rd32(m, RECS + 8), SEQ, "j2 the pointer is untouched");
vectors += 1;
print("j2 ok");

// J3: a countdown reaching zero arms the record: +8 takes
// $21342 and +2 takes -1.
stage(m, RECS, SEQ, TAB, PTR764);
h::poke16(m, RECS + 2, 1);
call_1844a(m, "j3");
want(h::rd16(m, RECS + 2), 0xFFFF, "j3 reaching zero sets -1");
want(h::rd32(m, RECS + 8), 0x21342, "j3 and points +8 at $21342");
vectors += 1;
print("j3 ok");

// J4: in the -1 state the pointer advances by one long, and a
// non-terminator there ends it.
stage(m, RECS, SEQ, TAB, PTR764);
call_1844a(m, "j4");
want(h::rd32(m, RECS + 8), SEQ + 4, "j4 the pointer advances");
want(h::rd16(m, RECS + 2), 0xFFFF, "j4 and -1 is kept");
vectors += 1;
print("j4 ok");

// J5: the terminator with an id under $18, so +2 reloads from
// the ROM table at $242F6 indexed by the id.
stage(m, RECS, SEQ, TAB, PTR764);
h::poke8(m, RECS, 3);
h::poke32(m, SEQ + 4, 0xFFFFFFFF);
call_1844a(m, "j5");
let want5 = h::rd16(m, 0x242F6 + 3 * 2);
want(h::rd16(m, RECS + 2), want5, "j5 an id under $18 uses $242F6");
vectors += 1;
print("j5 ok");

// J6: an id of $18 or over uses the table $400764 names, biased
// by $18. Id $1A therefore reads entry 2 of that table.
stage(m, RECS, SEQ, TAB, PTR764);
h::poke8(m, RECS, 0x1A);
h::poke32(m, SEQ + 4, 0xFFFFFFFF);
call_1844a(m, "j6");
want(h::rd16(m, RECS + 2), 0x4402, "j6 an id over $18 biases by $18");
vectors += 1;
print("j6 ok");

// J7: the walk reaches the last of the thirty-six records, which
// a wrong count or stride would miss.
stage(m, RECS, SEQ, TAB, PTR764);
h::poke16(m, RECS + 35 * 0x10 + 2, 5);
call_1844a(m, "j7");
want(h::rd16(m, RECS + 35 * 0x10 + 2), 4, "j7 the last record is walked");
vectors += 1;
print("j7 ok");

print("diff_1844a: " + vectors + " vectors ok");
