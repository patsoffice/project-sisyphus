// diff_26f3e.rhai - ROM-vs-C differential for the $26F3E
// display-list builder, ported as sis_build. Stages the option
// and nosort cells, the queue and the record table, calls the
// entry, then asserts the published page word, the four page
// cursors, the index fill, the count and the queue order.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26f3e.rhai \
//     --machine marblemadness <roms>
//
// Call shape: link.w then movem.l of ten registers, and NO
// arguments - every address is a literal.
//
// This is the STRUCTURAL half: everything $26F3E does around the
// per-entry switch. The eighteen switch arms are not asserted
// here; they want their own vectors on top of this fixture.
//
// What it pins, $26F9C to $27056 and the loop head at $2705E:
//
//   $4003E2  the nosort byte - non-zero skips the three $1A7A8
//            sort passes
//   $4003AE  the option word. $26FCC XORs bit 3 and $26FD0
//            STORES the result to $4003B0, which $287B6 then
//            forwards to the $860000 video register - so that
//            word is what flips the DISPLAYED page, not just the
//            buffer the builder renders into. sis_build dropped
//            this write until commit 0588d7a.
//   $26FD6   re-reads $4003B0, not the register it just wrote,
//            and takes bit 3 shifted left 5, so the page offset
//            is 0 or $200.
//   the four cursors, each base + that offset:
//            $4003F6 = $A02000   $4003FA = $A02080
//            $4003FE = $A02100   $400402 = $A02180 LESS TWO
//   $26FF8   fills $38 index words, 0 to 55, at $A02180 + off.
//   $27054   clears the count at $400406 BEFORE the loop, so a
//            staged count never survives.
//   $2705E   the loop head tests exactly three things: the -1
//            terminator, the queue-pointer bound at $4003DB, and
//            the 60-entry cap. There is NO id range check.
//   $2821E   on the way out, a count still zero clears the word
//            at the $4003F6 cursor - the empty-list terminator.
//
// Fixture notes. Every record is staged type 0, which $1B12A
// answers with its $7FFF box (no pointer chase) and the display
// switch ignores, so the walk runs its full length and emits
// nothing - which is what isolates the structure from the arms.
//
// The game is LIVE and calls $26F3E itself every frame, so
// staging has to immediately precede each plant; anything left
// while frames advance is not what the call sees.

import "mach" as h;

const OPTAE = 0x4003AE;
const PAGEW = 0x4003B0;
const NOSORT = 0x4003E2;
const QUEUE = 0x4003BC;
const QEND = 0x4003DB;
const RECS = 0x4001DC;
const COUNT = 0x400406;
const CF6 = 0x4003F6;
const CFA = 0x4003FA;
const CFE = 0x4003FE;
const CIB = 0x400402;

// 31 records, all type 0 so nothing dispatches, and a queue.
fn stage(m, optae, nosort, q) {
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
    }
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    for i in 0..q.len() {
        h::poke8(m, 0x4003BC + i, q[i]);
    }
    h::poke16(m, 0x4003AE, optae);
    h::poke16(m, 0x4003B0, 0x5A5A);
    h::poke8(m, 0x4003E2, nosort);
    h::poke16(m, 0x400406, 0x1234);
    for a in [0x4003F6, 0x4003FA, 0x4003FE, 0x400402] {
        h::poke32(m, a, 0x5A5A5A5A);
    }
    // Garbage over both pages, so every write is visible.
    for i in 0..0x400 {
        h::poke16(m, 0xA02000 + i * 2, 0x7777);
    }
    h::arm_trap(m);
}

fn pageoff(optae) {
    if (((optae ^ 8) & 8) != 0) { 0x200 } else { 0 }
}

fn check(m, label, optae, nosort, q) {
    stage(m, optae, nosort, q);
    h::plant(m, 0x401280, 0x26F3E, label, 7, []);

    let off = pageoff(optae);
    let n = h::rd16(m, 0x400406);

    // The published page word, always.
    let want_b0 = (optae ^ 8) & 0xFFFF;
    if h::rd16(m, 0x4003B0) != want_b0 {
        throw label + ": $4003B0 want " + want_b0 + " got " +
            h::rd16(m, 0x4003B0);
    }

    // The four cursors. Each is seeded at its page base plus the
    // option offset and ADVANCES BY TWO PER APPEND, so the
    // invariant is base + off + 2 * count - not the seed value.
    // ib is seeded two bytes low and advances the same way.
    let cur = [[0x4003F6, 0xA02000], [0x4003FA, 0xA02080],
               [0x4003FE, 0xA02100], [0x400402, 0xA02180 - 2]];
    for c in cur {
        let want = c[1] + off + 2 * n;
        if h::rd32(m, c[0]) != want {
            throw label + ": cursor " + c[0] + " want " + want +
                " after " + n + " entries, got " +
                h::rd32(m, c[0]);
        }
    }

    // The index fill and the empty-list terminator are only
    // readable when NOTHING emitted: the ib cursor starts two
    // bytes below $A02180 + off, so appends overwrite the index
    // words from there upward, and the terminator write at
    // $2821E only happens on a zero count.
    if n == 0 {
        for k in 0..56 {
            let got = h::rd16(m, 0xA02180 + off + k * 2);
            if got != k {
                throw label + ": index word " + k + " want " + k +
                    " got " + got;
            }
        }
        if h::rd16(m, 0xA02000 + off) != 0 {
            throw label + ": a zero count did not clear the f6 " +
                "word, got " + h::rd16(m, 0xA02000 + off);
        }
        // The unselected page must be untouched.
        let other = if off == 0 { 0x200 } else { 0 };
        if h::rd16(m, 0xA02180 + other) != 0x7777 {
            throw label + ": the unselected page's index area moved";
        }
    }

    [n, h::rd16(m, 0xA02000 + off)]
}

h::arm_trap(m);

// S0: an empty queue. Everything structural still happens - the
// page word, the cursors, the index fill - the count stays 0,
// and $2821E clears the word at the f6 cursor.
let vectors = 0;
for optae in [0x0000, 0x0008, 0x0001, 0x0009, 0xFFF7, 0xFFFF,
              0x8000, 0x8008] {
    let r = check(m, "26f3e-empty" + optae, optae, 1, []);
    if r[0] != 0 {
        throw "an empty queue left a count of " + r[0];
    }
    vectors += 1;
}

// S1: the staged count never survives - $27054 clears it before
// the loop, so a staged $1234 cannot come back.
let r = check(m, "26f3e-countclear", 8, 1, []);
if r[0] != 0 {
    throw "the staged count survived as " + r[0];
}
vectors += 1;

// S2: a full walk that emits nothing. All 31 ids, every record
// type 0, so the loop runs its whole length and the count stays
// 0 - which also means the f6 terminator write still happens.
let all = [];
for i in 0..31 {
    all.push(i);
}
let a = check(m, "26f3e-walk31", 8, 1, all);
if a[0] != 0 {
    throw "a type-0 walk emitted " + a[0] + " entries";
}
vectors += 1;

// S3: the queue-pointer bound. A queue with NO terminator at all
// must still stop - $2706E bounds the pointer at $4003DB, which
// is 31 bytes past $4003BC - and must not run past the table.
let nofff = [];
for i in 0..31 {
    nofff.push(i);
}
check(m, "26f3e-nobound", 8, 1, nofff);
vectors += 1;

// S4: the terminator at every position. The walk must stop
// there, and the structure must be identical whatever the
// position, since nothing emits.
for cut in [0, 1, 2, 15, 30] {
    let q = [];
    for i in 0..cut {
        q.push(i);
    }
    q.push(0xFF);
    let s = check(m, "26f3e-term" + cut, 8, 1, q);
    if s[0] != 0 {
        throw "a terminator at " + cut + " emitted " + s[0];
    }
    vectors += 1;
}

// S5: THE ID RANGE. $2705E has no id check, so an id past the
// table's 31 entries is dispatched on whatever long follows
// $1F0E2 and the walk CARRIES ON. These ids resolve into a
// neighbouring ROM pointer table, so the records they name are
// ROM data rather than the staged type-0 ones - the assertion is
// that the call still completes and the structure is intact,
// which is what the port's removed guard used to prevent.
for id in [31, 32, 33, 0x7F, 0x80, 0xFE] {
    check(m, "26f3e-wideid" + id, 8, 1, [id, 0xFF]);
    vectors += 1;
}
// And the sharp part: an out-of-range id must not ABANDON the
// rest of the queue. The port used to break here, which dropped
// every later entry.
//
// Type-0 records cannot show this - neither entry emits, so a
// walk that stopped and one that continued look identical. The
// second entry has to be a record that emits, and the test is
// the difference between {bad, emitter} and {bad} alone.
fn emit_at(m, q, which) {
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
    }
    h::poke8(m, 0x4001DC + which * 0x0E, 0x2C);
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    for i in 0..q.len() {
        h::poke8(m, 0x4003BC + i, q[i]);
    }
    h::poke16(m, 0x4003AE, 8);
    h::poke8(m, 0x4003E2, 1);
    h::poke16(m, 0x400406, 0);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-cont", 7, []);
    h::rd16(m, 0x400406)
}

// The ids used here have to be ones whose resolved record does
// NOT emit, or the comparison is confounded: ids 31 to 33 land
// on ROM data that dispatches an arm appending 256 entries,
// which trips the cap and stops the walk for a legitimate
// reason. $7F, $80 and $FE resolve to records that emit
// nothing, so a difference in the count can only mean the walk
// reached the second entry.
for bad in [0x7F, 0x80, 0xFE] {
    let alone = emit_at(m, [bad, 0xFF], 1);
    let both = emit_at(m, [bad, 1, 0xFF], 1);
    if alone != 0 {
        throw "the id " + bad + " emitted " + alone +
            " on its own, so it cannot isolate the walk";
    }
    if both == 0 {
        throw "an id of " + bad + " abandoned the queue: the " +
            "emitter behind it produced nothing";
    }
    vectors += 2;
}

// S5b: THE CAP IS PER ENTRY, NOT PER APPEND. $27078 tests the
// count once per queue entry, before dispatch, so a single arm
// can push it far past 60 - ids 31 to 33 reach 256 from one
// entry. What the cap bounds is how many entries are processed,
// not how many words are written, and a port that checked it
// per append would stop much earlier.
for bad in [31, 32, 33] {
    let n = emit_at(m, [bad, 1, 0xFF], 1);
    if n <= 60 {
        throw "the id " + bad + " produced " + n +
            " entries, so the cap is not per-entry after all";
    }
    vectors += 1;
}

// S6: the nosort gate.
//
// Proving the passes RAN needs records whose boxes differ, and
// all-type-0 records do not give that: $1B12A answers type 0
// with a box of six $7FFF words, and $1A80A answers 0 against
// an all-$7FFF second box for every first box - "strictly
// before" is vacuously true there - so every comparison holds
// and the queue never moves. My first version asserted the
// opposite and the board corrected it.
//
// Alternating type 0 against type $2C does give differing
// boxes, since $1B12A answers $2C with an all-zero box. Those
// entries also emit, so the count is non-zero and check()'s
// index-fill assertions relax accordingly.
fn mixed(m, nosort, q) {
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
        // Odd records get type $2C, even ones stay type 0.
        if i % 2 == 1 {
            h::poke8(m, at, 0x2C);
        }
    }
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    for i in 0..q.len() {
        h::poke8(m, 0x4003BC + i, q[i]);
    }
    h::poke16(m, 0x4003AE, 8);
    h::poke8(m, 0x4003E2, nosort);
    h::poke16(m, 0x400406, 0);
    for i in 0..0x400 {
        h::poke16(m, 0xA02000 + i * 2, 0);
    }
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-sort" + nosort, 7, []);
    let out = [];
    for i in 0..q.len() {
        out.push(m.read(0, 0x4003BC + i));
    }
    out
}

let base = [0, 1, 2, 3, 4, 0xFF];
let held = mixed(m, 1, base);
let sorted = mixed(m, 0, base);
for i in 0..base.len() {
    if held[i] != base[i] {
        throw "nosort = 1 moved the queue to " + held +
            " from " + base;
    }
}
// The order the board produces, pinned rather than merely
// asserted to differ - the same way diff_1a7a8.rhai pins its
// measured orders. Three bubble passes at strides 1, 2 and 3
// over this alternating set swap each adjacent pair and leave
// the terminator alone.
let want_order = [1, 0, 3, 2, 4, 0xFF];
for i in 0..base.len() {
    if sorted[i] != want_order[i] {
        throw "the sort left " + sorted + ", want " + want_order;
    }
}
vectors += 2;

print("26f3e ok: " + vectors + " structural vectors, page word " +
      "and both pages, index fill, count clear, the three loop " +
      "bounds and the sort gate (sorted " + sorted + ")");
