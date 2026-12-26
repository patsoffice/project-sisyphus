// diff_18e6c.rhai - ROM-vs-C differential for the $18E6C motion
// object insert, ported as sis_mob_add. Stages the byte list and
// the record table, calls the entry, then asserts the chosen list
// slot, the new record and the shifted list. Throws on mismatch.
//
// THE NAMES BELOW ARE THE OLD PORT'S and are left as written: this
// file describes a transcription that now lives in old-ports/, and
// its sis_boxover and "spawn table" are that port's words, not this
// one's. The rewrite's own coverage is group I of
// tests/test_setup.c and the row in oracle_effects.rhai.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_18e6c.rhai \
//     --machine marblemadness <roms>
//
// Call shape: link.w then movem.l of five registers. Two LONG
// arguments, read as their low bytes at A6+$0B and A6+$0F.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes:
//   q       $4003BC, qend $4003DB (q + $1F)
//   spawn   $4001DC, send $40038E (spawn + $1B2), stride $0E,
//           so 31 records
//   btab    $1F0E2
//
// FINDING that shapes the whole fixture: btab[k] is
// $4001DC + k * $0E - the box pointer table points INTO THE
// SPAWN TABLE ITSELF. A queue byte is a spawn-record index, and
// that record's 12-byte box lives at its +2, with the flavour
// and index bytes at +0 and +1. So staging a record's box is
// staging the btab target; there is no separate box store.
//
// What the entry does. Build the box for (a, b) through $1B12A
// into a frame local, then walk the queue from $4003BC, stopping
// at a -1 byte, at qend, or at the first entry whose record
// OVERLAPS the new box ($1A80A answering non-zero). If the walk
// ran off the end, do nothing. Otherwise find the first spawn
// record whose +0 byte is 0, counting the index; if the table is
// full, do nothing. Write the flavour and index into that
// record, shift the queue up by one from the chosen slot to make
// room, and store the new record's index there.
//
// PORT BUG this script's reading found, fixed in src/slots.c:
// $1A80A reads the box of BOTH its arguments at +2 - A1 at +2
// through +$C and A0 at the same offsets - so both are RECORD
// bases, not box bases. diff_1a80a.rhai stages its shorts at
// rec+2 and confirms it. The port's sis_boxover reads a+0
// through a+10, so it wants BOX bases, and sis_spawnrec passed
// the scratch correctly as scratch+2 but passed the btab entry
// RAW. Every box the scan compared against was therefore read
// two bytes early, with the record's flavour and index bytes
// landing where x belongs and every field shifted.
//
// How the overlap answers are obtained without modelling them.
// The script builds the subject box itself by calling $1B12A on
// its own scratch at $400A00, then calls $1A80A directly for
// each queued record - record base and scratch base, the ROM's
// own convention - and models the walk from those answers. It
// also calibrates: it measures which of three staged box
// patterns actually answer 0 and which answer 1 against the
// subject, and throws if it cannot find one of each, so no
// vector can pass by never reaching a branch.
//
// Scope. $1B12A (box build) and $1A80A (overlap) have their own
// differentials. This script asserts the queue bytes, the chosen
// slot and the new record's +0 and +1.

import "mach" as h;

const Q = 0x4003BC;
const QEND = 0x4003DB;
const SPAWN = 0x4001DC;
const SEND = 0x40038E;
const BTAB = 0x1F0E2;
const SCRATCH = 0x400A00;
const STRIDE = 0x0E;

fn s8(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

// Build the box for (a, b) into our own scratch and hand back
// the six words, so the records can be staged to match it.
fn subject(m, a, b) {
    for i in 0..0x40 {
        h::poke8(m, 0x400A00 + i, 0);
    }
    h::poke8(m, 0x400A00, a);
    h::poke8(m, 0x400A00 + 1, b);
    h::plant(m, 0x401280, 0x1B12A, "18e6c-box", 6, [0x400A00]);
    let w = [];
    for i in 0..6 {
        w.push(h::rd16(m, 0x400A00 + 2 + i * 2));
    }
    w
}

// occ is a list of 31 [occupied, boxwords]; qbytes is the queue.
fn stage(m, occ, qbytes) {
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        h::poke8(m, at, occ[i][0]);
        h::poke8(m, at + 1, 0);
        for k in 0..6 {
            h::poke16(m, at + 2 + k * 2, occ[i][1][k]);
        }
    }
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, qbytes[i]);
    }
    h::arm_trap(m);
}

// Ask the board whether the record at index e overlaps the box
// now sitting in our scratch. Both arguments are RECORD bases;
// $1A80A adds the +2 itself.
fn overlaps(m, e) {
    let rec = h::rd32(m, 0x1F0E2 + ((e & 0xFF) * 4));
    h::plant(m, 0x401280, 0x1A80A, "18e6c-over", 6,
             [rec, 0x400A00]) != 0
}

fn check(m, label, a, b, occ, qbytes) {
    h::budget(m, 4);
    let sub = subject(m, a, b);
    stage(m, occ, qbytes);

    // The walk, using the board's own overlap answers.
    let qi = 0;
    while qi < 0x1F && s8(qbytes[qi]) != -1 {
        if overlaps(m, qbytes[qi]) { break; }
        qi += 1;
    }
    // Re-stage: the probing plants ran the board, and reset may
    // have cleared the fixture under us.
    stage(m, occ, qbytes);
    for i in 0..6 {
        h::poke16(m, 0x400A00 + 2 + i * 2, sub[i]);
    }

    let want = [];
    for i in 0..0x1F { want.push(qbytes[i]); }
    let newrec = -1;
    if qi < 0x1F {
        let n = 0;
        while n < 31 && (occ[n][0] & 0xFF) != 0 {
            n += 1;
        }
        if n < 31 {
            newrec = n;
            // The shift: only when the chosen slot is not already
            // a -1 terminator.
            if s8(qbytes[qi]) != -1 {
                let p = qi;
                while p < 0x1F && s8(want[p]) != -1 { p += 1; }
                p -= 1;
                while p >= qi {
                    if p < 0x1E { want[p + 1] = want[p]; }
                    if p == qi { break; }
                    p -= 1;
                }
            }
            want[qi] = n;
        }
    }

    h::plant(m, 0x401280, 0x18E6C, label, 6, [a, b]);

    for i in 0..0x1F {
        if m.read(0, 0x4003BC + i) != (want[i] & 0xFF) {
            throw label + ": queue byte " + i + " want " +
                (want[i] & 0xFF) + " got " +
                m.read(0, 0x4003BC + i) + " (slot " + qi +
                ", record " + newrec + ")";
        }
    }
    if newrec >= 0 {
        let at = 0x4001DC + newrec * 0x0E;
        if m.read(0, at) != (a & 0xFF) || m.read(0, at + 1) != (b & 0xFF) {
            throw label + ": record " + newrec + " want " +
                (a & 0xFF) + "/" + (b & 0xFF) + " got " +
                m.read(0, at) + "/" + m.read(0, at + 1);
        }
    }
    [qi, newrec]
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $18E6C is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// Three box patterns, one of which has to overlap the subject
// and one of which has to miss it. Which is which is MEASURED,
// not assumed.
fn patterns() {
    [[0, 0, 0, 0, 0, 0],
     [0x40, 0x40, 0x40, 0x10, 0x10, 0x10],
     [0x7FFF, 0x7FFF, 0x7FFF, 0x7FFF, 0x7FFF, 0x7FFF]]
}

// Calibrate against flavour 4, index 0. Flavour 0 is no use
// here: $1B12A gives it a box of six $7FFF words, against which
// $1A80A answers 0 for everything, so only one branch would ever
// run. Flavour 4's box of [0,0,0,0,0,$10] separates them - a
// record box of all zeros answers 0 and every other pattern
// tried answers 1.
h::budget(m, 4);
let sub = subject(m, 4, 0);
let pats = patterns();
let hitpat = -1;
let misspat = -1;
for k in 0..3 {
    let occ = [];
    for i in 0..31 { occ.push([1, pats[k]]); }
    let q0 = [];
    for i in 0..0x1F { q0.push(0); }
    stage(m, occ, q0);
    for i in 0..6 {
        h::poke16(m, 0x400A00 + 2 + i * 2, sub[i]);
    }
    if overlaps(m, 0) {
        if hitpat < 0 { hitpat = k; }
    } else if misspat < 0 {
        misspat = k;
    }
}
if hitpat < 0 || misspat < 0 {
    throw "calibration found hit " + hitpat + " and miss " +
        misspat + ", so one of the branches is unreachable";
}
let HIT = pats[hitpat];
let MISS = pats[misspat];

// Helpers for whole-table staging.
fn allocc(free_from, boxw) {
    let o = [];
    for i in 0..31 {
        o.push([if i < free_from { 1 } else { 0 }, boxw]);
    }
    o
}

fn queue(bytes) {
    let q = [];
    for i in 0..0x1F {
        q.push(if i < bytes.len() { bytes[i] } else { 0xFF });
    }
    q
}

// I0: an empty queue - the first byte is -1 - so the walk stops
// at slot 0 with no overlap call and no shift.
let vectors = 0;
let r = check(m, "18e6c-empty", 4, 0, allocc(0, MISS), queue([]));
if r[0] != 0 || r[1] != 0 {
    throw "an empty queue did not take slot 0 and record 0: " + r;
}
vectors += 1;

// I1: the first free record is found by index, not by position
// in the queue.
for free in [0, 1, 5, 30] {
    let s = check(m, "18e6c-free" + free, 4, 0,
                  allocc(free, MISS), queue([]));
    if s[1] != free {
        throw "the free search picked " + s[1] + ", not " + free;
    }
    vectors += 1;
}

// I2: a full spawn table does nothing at all.
let s = check(m, "18e6c-fulltab", 4, 0, allocc(31, MISS), queue([]));
if s[1] >= 0 {
    throw "a full spawn table still inserted";
}
vectors += 1;

// I3: non-overlapping queued records are walked past. Every
// record carries the MISS box, so the walk runs to the -1.
for n in [1, 2, 5, 0x1E] {
    let bytes = [];
    for i in 0..n { bytes.push(0); }
    let t = check(m, "18e6c-walk" + n, 4, 0,
                  allocc(1, MISS), queue(bytes));
    if t[0] != n {
        throw "the walk stopped at " + t[0] + ", not " + n;
    }
    vectors += 1;
}

// I4: a full queue - no -1 anywhere, nothing overlapping - runs
// off the end and does nothing.
let fullq = [];
for i in 0..0x1F { fullq.push(0); }
let u = check(m, "18e6c-fullq", 4, 0, allocc(1, MISS), fullq);
if u[1] >= 0 {
    throw "a full queue still inserted";
}
vectors += 1;

// I5: an OVERLAPPING record stops the walk there and the queue
// shifts up to make room. Record 0 carries the HIT box and the
// rest MISS, so the stop is at the first queue entry naming 0.
let occh = allocc(2, MISS);
occh[0] = [1, HIT];
for at in [0, 1, 3] {
    let bytes = [];
    for i in 0..4 { bytes.push(if i == at { 0 } else { 1 }); }
    let v = check(m, "18e6c-hit" + at, 4, 0, occh, queue(bytes));
    if v[0] != at {
        throw "the overlap at " + at + " stopped the walk at " +
            v[0];
    }
    vectors += 1;
}

// I6: the shift at the very top of the queue, where the entry
// that would move past qend-1 is dropped instead.
let topq = [];
for i in 0..0x1E { topq.push(0); }
topq.push(0xFF);
check(m, "18e6c-topshift", 4, 0, allocc(1, MISS), topq);
vectors += 1;

// I7: the arguments are LOW BYTES of longs, so the high bytes
// are ignored. Both flavours here stay inside the set $1B12A
// handles - 0, 1, 2, 4 and $0E - because a flavour it does not
// know sends it off a table and faults the board at $1B558,
// which is the builder's business and not this entry's.
let w = check(m, "18e6c-lowbyte", 0x11223304, 0x55667700,
              allocc(0, MISS), queue([]));
if w[1] != 0 {
    throw "the low-byte vector did not insert";
}
let at0 = 0x4001DC;
if m.read(0, at0) != 4 || m.read(0, at0 + 1) != 0 {
    throw "the record took the high bytes, got " +
        m.read(0, at0) + "/" + m.read(0, at0 + 1);
}
vectors += 1;

// I8: the other flavours the builder knows, so the box the walk
// compares against is a different one each time and the model
// has to follow it.
for fl in [0, 1, 2, 0x0E] {
    check(m, "18e6c-fl" + fl, fl, 0, allocc(0, MISS), queue([]));
    vectors += 1;
}
// An index byte that is not zero, through the builder's tables.
check(m, "18e6c-idx", 4, 1, allocc(0, MISS), queue([]));
check(m, "18e6c-idx2", 4, 2, allocc(0, MISS), queue([]));
vectors += 2;

print("18e6c ok: " + vectors + " vectors, hit pattern " + hitpat +
      " and miss pattern " + misspat + " measured on the board");
