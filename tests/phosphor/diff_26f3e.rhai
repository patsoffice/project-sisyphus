// diff_26f3e.rhai - ROM-vs-C differential for the $26F3E
// display-list builder, ported as sis_display_build. Stages the option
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
// This began as the STRUCTURAL half: everything $26F3E does around
// the per-entry switch, with the arms left for later. Most of them
// arrived since, and a teeth run over the port named the rest.
//
// WHAT IT STILL CANNOT SEE, measured rather than assumed. Breaking
// the port 51 ways, 48 of the breaks fail a vector here. Of the three
// that do not, one is not a bug and two have the same cause:
//
//   NOT A BUG. Widening dl_pos's mask from $3FE0 to $3FFF changes
//   nothing: the value is already shifted left five, so bits 0
//   through 4 are clear and the two masks agree on every input.
//   There is no vector to write for it.
//
//   THE THREE SORT CALLS, which is the other two. $26F9C's gate is
//   pinned and one resulting order is asserted, but DROPPING the
//   third pass or changing its argument is invisible, and the reason
//   is the fixture: every record is staged kind 0, $1B12A gives all
//   of them the same $7FFF box, and a sort of equal keys has the
//   same answer whatever passes run. Catching it needs records with
//   real boxes, which is a bigger fixture than this one. $1A7A8 has
//   its own row.
//
// Naming these here rather than leaving them for the next teeth run
// to rediscover: a window with a known hole is worth more than one
// trusted to have none.
//
// What it pins, $26F9C to $27056 and the loop head at $2705E:
//
//   $4003E2  the nosort byte - non-zero skips the three $1A7A8
//            sort passes
//   $4003AE  the option word. $26FCC XORs bit 3 and $26FD0
//            STORES the result to $4003B0, which $287B6 then
//            forwards to the $860000 video register - so that
//            word is what flips the DISPLAYED page, not just the
//            buffer the builder renders into. The port this file
//            was first written against dropped that write, which
//            is why the assertion is here rather than implied.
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

// THE SUBSTITUTED IMAGE, not the one --machine bound. Without this the
// script drives the stock set and compares Atari with Atari, which
// passes whatever the port does; tools/audit.py fails any differential
// for a substituted routine that lacks it.
//
// WHAT THIS FILE WAS BEFORE: a ROM characterization test. It ran green
// against the stock set for as long as $26F3E was unported, which means
// every expectation below was checked against Atari's own behavior
// before it was ever asked of ours. That is the best starting position
// a differential can have, and it is why the vectors here are asserted
// rather than recorded.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// THE KIND 6 FRAME LIST IS OURS, so staging $2227A would set a
// pointer sis_display_list never matches: it compares anim_a with
// SIS_OFF(sis_anim_2227a). Resolved from the ELF, because a literal
// would pass only until the next link moved the array.
let k6list = m.address(0, "sis_anim_2227a");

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
// neighboring ROM pointer table, so the records they name are
// ROM data rather than the staged type-0 ones - the assertion is
// that the call still completes and the structure is intact,
// which is what the port's removed guard used to prevent.
//
// WHY $80 AND $FE ARE NOT IN THE SWEEP, and the reason is a fact
// about the table rather than a workaround. The record pointer is
// $1F0E2 + id * 4, and two of those longs are ODD:
//
//   id $80  ->  $01001A21
//   id $FE  ->  $06003E4D
//
// A record at an odd address cannot be dispatched on a 68010 at
// all - the first word field read IS an address error - so "the
// call completes" is not a property any port can have for them.
// Asserting it asserted only that some arm happened not to reach
// a word field, and which arm runs there is decided by open-bus
// bytes and by whatever sits behind our own .rodata arrays. That
// came due when sis_lvltab landed behind sis_sightent: the sight
// lists end on SIS_SIGHT_END rather than carrying a count, and
// 195 longs of $00Bxxxxx hold no $FFFF, so an overrun walked on
// and faulted in sis_mob_box. The ids keep their coverage in S6,
// which stages a fixture that does not fault and asserts EMISSION
// instead of completion.
//
// AND $7F LEFT THE SWEEP THE SAME WAY, one array later. Carrying
// sis_extab_t1 and sis_extab_t2 put them at $41B54 and $41B5C, which
// moved sis_idmap's neighbors along: id $7F resolves to $419FC +
// $1FC = $41BF8, four bytes inside sis_sightshape, and the long there
// is $75007507. Odd, so the same argument retires it, and $22 takes
// its place - measured, not derived. Ids 31, 32 and 33 were not
// touched: they still land on $400A9C, $400AF2 and $400B48.
//
// The parity is re-read here rather than trusted, so putting an
// odd id back in the list fails loudly instead of intermittently.
for id in [31, 32, 33, 0x22] {
    let rec = h::rd32(m, 0x1F0E2 + id * 4);
    if (rec & 1) != 0 {
        throw "26f3e-wideid" + id + ": $1F0E2 resolves it to the " +
            "odd record $" + rec.to_hex() + ", which cannot be " +
            "dispatched without an address error";
    }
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
// reason. These four resolve to records that emit nothing, so a
// difference in the count can only mean the walk reached the
// second entry, and the `alone` assertion below re-checks that
// for each of them rather than trusting this paragraph.
//
// $80 AND $FE USED TO BE HERE AND CANNOT BE. $1F0E2 resolves them
// to $01001A21 and $06003E4D, both ODD, and a record at an odd
// address faults on its first word field. They were replaced by
// $3A, $4B and $62, measured to behave exactly as $7F does.
//
// PARITY IS NECESSARY AND NOT SUFFICIENT, which is why these are
// measured rather than derived: $56, $57 and $5B resolve to even
// unmapped addresses too ($0700382C, $07003830, $01003F30) and
// still fault, because what an unmapped byte reads back as
// decides which arm runs. An id that starts faulting here is
// reporting that something moved behind our .rodata arrays, the
// way sis_lvltab landing behind sis_sightent once did.
//
// $7F IS GONE FOR THAT REASON, and it is the second time this note
// has been earned. sis_extab_t1 and sis_extab_t2 became carried
// arrays and landed at $41B54 and $41B5C; $7F resolves to $41BF8,
// inside sis_sightshape, where the long is the odd $75007507, and
// the walk faulted in sis_mob_box writing through the entry pointer
// it was handed. $22 replaces it, measured the same way: it resolves
// to $400B9E here and $2298A on Atari's side, emits nothing alone
// and still lets the emitter behind it through.
for bad in [0x22, 0x3A, 0x4B, 0x62] {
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

// S5b: THE PER-ENTRY CAP, RETIRED WITH THE TABLE IT WATCHED. $27078
// tests the count once per queue entry, before dispatch, so a single
// arm can push it far past 60; this said so with ids 31 to 33, which
// reached 256 words from one entry.
//
// THOSE IDS ARE PAST THE END OF sis_idmap. The 31-entry table was read
// out of the cartridge and those ids reached whatever Atari linked
// behind it, which looked enough like a record to emit 256 words. Our
// own .rodata carries the table now and it has thirty-one entries, so
// id 31 is out of bounds rather than the long next door.
//
// AND AN IN-RANGE QUEUE CANNOT SAY IT, which is worth writing down so
// the next attempt is not the same one. A full queue of thirty-one kind
// $2C records writes 60 and not 62: each emits two words, the loop tests
// `sis_mobseq < 60` before each entry, so the thirtieth entry lands the
// count on exactly 60 and the thirty-first is refused - a per-append cap
// stops on the same number. Any emitter whose word count divides 60
// lands the same way, so telling the two apart needs one that does not,
// and $26F3E zeroes sis_mobseq itself, so the count cannot be seeded
// near the cap either. Finding such an arm, or an in-range record that
// emits many words from one entry, is what would bring this back.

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

// ---------------------------------------------------------------
// The type-$2A arm, $27114 to $27248.
//
// It reads a TWELVE-byte-stride table at $40098C, not the
// pointer tables the other arms use: $27120's "A0 = D1; D1 +=
// D1; D1 += A0" is idx*4 plus idx*8. Then two appends with the
// row advanced by 8 and the glyph code incremented, and no
// sprite record anywhere - which is why it is the first arm to
// pin.

fn s8v(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

fn s16v(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

fn stage2a(m, optae, idx, w6, w8, gate) {
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
    }
    h::poke8(m, 0x4001DC, 0x2A);
    h::poke8(m, 0x4001DC + 1, idx);
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    h::poke8(m, 0x4003BC, 0);
    // The record this arm reads, at a SIGNED multiple of 12.
    let rr = 0x40098C + s8v(idx) * 12;
    for j in 0..12 {
        h::poke8(m, rr + j, 0);
    }
    h::poke16(m, rr + 6, w6);
    h::poke16(m, rr + 8, w8);
    h::poke8(m, rr + 0x0A, gate);
    h::poke16(m, 0x4003AE, optae);
    h::poke8(m, 0x4003E2, 1);
    h::poke16(m, 0x400406, 0);
    for i in 0..0x400 {
        h::poke16(m, 0xA02000 + i * 2, 0x7777);
    }
    h::arm_trap(m);
    rr
}

// [count, fa0, fe0, f60, fa1, fe1, f61, ib0, ib1]
fn run2a(m, label, optae, idx, w6, w8, gate) {
    stage2a(m, optae, idx, w6, w8, gate);
    h::plant(m, 0x401280, 0x26F3E, label, 7, []);
    let off = pageoff(optae);
    [h::rd16(m, 0x400406),
     h::rd16(m, 0xA02080 + off), h::rd16(m, 0xA02100 + off),
     h::rd16(m, 0xA02000 + off),
     h::rd16(m, 0xA02080 + off + 2), h::rd16(m, 0xA02100 + off + 2),
     h::rd16(m, 0xA02000 + off + 2),
     h::rd16(m, 0xA02180 + off - 2), h::rd16(m, 0xA02180 + off)]
}

fn check2a(m, label, optae, idx, w6, w8, gate) {
    let got = run2a(m, label, optae, idx, w6, w8, gate);
    // The gate is on the PRE-adjustment row value.
    let ybound = s16v(w8) + 0x10;
    if ybound <= -64 || ybound >= 0x100 {
        if got[0] != 0 {
            throw label + ": a row of " + ybound +
                " is outside the window but emitted " + got[0];
        }
        return got;
    }
    let col = s16v(w8) + 0x0B;
    let row = if (gate & 0xFF) != 0 { s16v(w6) + 0x17 }
              else { s16v(w6) + 0x0C };
    let code = if (gate & 0xFF) != 0 { 0x102 } else { 0x100 };
    code = (code | ((s8v(idx) * 0x800) & 0xFFFF)) & 0xFFFF;
    let fe0 = ((row * 0x20) & 0x3FE0) & 0xFFFF;
    let fe1 = (((row + 8) * 0x20) & 0x3FE0) & 0xFFFF;
    let f6w = ((col * 0x20) & 0x3FE0) & 0xFFFF;

    if got[0] != 2 {
        throw label + ": want 2 entries got " + got[0];
    }
    let want = [2, code, fe0, f6w, (code + 1) & 0xFFFF, fe1, f6w,
                0, 1];
    let names = ["count", "fa0", "fe0", "f6_0", "fa1", "fe1",
                 "f6_1", "ib0", "ib1"];
    for i in 0..9 {
        if got[i] != want[i] {
            throw label + ": " + names[i] + " want " + want[i] +
                " got " + got[i] + " (idx " + idx + " w6 " + w6 +
                " w8 " + w8 + " gate " + gate + ")";
        }
    }
    got
}

// A0: the gate byte picks both the glyph code and the row
// offset, and nothing else changes between the two branches.
let zero = check2a(m, "26f3e-2a-g0", 8, 0, 0x0040, 0x0020, 0);
let one = check2a(m, "26f3e-2a-g1", 8, 0, 0x0040, 0x0020, 1);
if zero[1] != 0x100 || one[1] != 0x102 {
    throw "the gate did not pick the code: " + zero[1] + " and " +
        one[1];
}
if zero[2] == one[2] {
    throw "the gate did not move the row";
}
vectors += 2;

// A1: every non-zero gate byte takes the same branch - it is a
// tst.b, so $80 and $FF are not special.
for g in [1, 2, 0x7F, 0x80, 0xC0, 0xFF] {
    let r = check2a(m, "26f3e-2a-gb" + g, 8, 0, 0x0040, 0x0020, g);
    if r[1] != 0x102 {
        throw "a gate byte of " + g + " took the zero branch";
    }
    vectors += 1;
}

// A2: the row window. The test is on the column word plus $10,
// strictly inside -$40 to $100, and it is checked BEFORE the
// minus-five adjustment.
for w8 in [0x0000, 0x0010, 0x00EF, 0x00F0, 0xFFC1, 0xFFC0,
           0xFFBF, 0x7FFF, 0x8000] {
    check2a(m, "26f3e-2a-w" + w8, 8, 0, 0x0040, w8, 0);
    vectors += 1;
}

// A3: the index supplies the pen, shifted left 11 into the
// glyph code, and selects the record - both from the same byte.
for idx in [0, 1, 2, 7, 0x1F, 0x7F] {
    check2a(m, "26f3e-2a-i" + idx, 8, idx, 0x0040, 0x0020, 0);
    vectors += 1;
}

// A4: both pages, so the arm writes through whichever cursors
// the option word selected.
check2a(m, "26f3e-2a-p0", 8, 3, 0x0050, 0x0030, 1);
check2a(m, "26f3e-2a-p1", 0, 3, 0x0050, 0x0030, 1);
vectors += 2;

// A4b: A NEGATIVE INDEX. $27114 reads the index byte with
// move.b then ext.w and ext.l before scaling, so a byte of $FF
// is -1 and the record sits twelve bytes BELOW $40098C, not
// twelve above. This is the vector the signed-index fix in
// commit 01d5004 was about - the port read the byte unsigned at
// nine scaling sites, so it would have looked twelve bytes the
// wrong way. A decoy at the positive offset makes sure an
// unsigned read cannot agree by accident.
for idx in [0xFF, 0xFE, 0xFD] {
    let s = s8v(idx);
    stage2a(m, 8, idx, 0x0040, 0x0020, 0);
    // The decoy, where an unsigned read would have landed.
    let wrong = 0x40098C + (idx & 0xFF) * 12;
    for j in 0..12 {
        h::poke8(m, wrong + j, 0);
    }
    h::poke16(m, wrong + 6, 0x0005);
    h::poke16(m, wrong + 8, 0x0007);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-2a-neg" + idx, 7, []);
    let row = s16v(0x0040) + 0x0C;
    let col = s16v(0x0020) + 0x0B;
    let code = (0x100 | ((s * 0x800) & 0xFFFF)) & 0xFFFF;
    let fa0 = h::rd16(m, 0xA02080);
    let fe0 = h::rd16(m, 0xA02100);
    let f60 = h::rd16(m, 0xA02000);
    if fa0 != code {
        throw "26f3e-2a-neg" + idx + ": fa want " + code +
            " got " + fa0;
    }
    if fe0 != (((row * 0x20) & 0x3FE0) & 0xFFFF) {
        throw "26f3e-2a-neg" + idx +
            ": the row came from the decoy, got " + fe0;
    }
    if f60 != (((col * 0x20) & 0x3FE0) & 0xFFFF) {
        throw "26f3e-2a-neg" + idx +
            ": the column came from the decoy, got " + f60;
    }
    vectors += 1;
}

// A5: a sweep over both coordinate words.
let seed = 0x26F3E;
for v in 0..40 {
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let w6 = (seed >> 11) & 0xFFFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let w8 = (seed >> 11) & 0xFFFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let g = (seed >> 13) & 1;
    check2a(m, "26f3e-2a-lcg" + v, 8, 1, w6, w8, g);
    vectors += 1;
}

// ---------------------------------------------------------------
// The type-$29 arm, $27E7C to $27ED0.
//
// Record table $401650 at a SIXTEEN-byte stride ($27E84's
// asl.l #4), coordinates at +$0C and +$0E, and one emit through
// $1A8D2 with flags $2000.
//
// THE SPRITE IS REACHED THROUGH TWO LOADS. $27EC4 is
// "movea.l $8(A1),A0" and $27EC8 is "move.l (A0),-(A7)", so the
// argument is the long AT the long the cell holds. The port
// passed one load's worth until commit 819ae74.
//
// That is pinned by EQUIVALENCE rather than by modelling the
// emitter: stage the chain, run $26F3E, then call $1A8D2
// directly with each candidate address and require $26F3E's
// output to match the doubly-dereferenced one and differ from
// the singly-dereferenced one. No model of $1A8D2 is needed,
// and diff_19460-style sprite decoding stays out of this
// script.

const P29 = 0x400500;
const Q29 = 0x400520;
const SPR29 = 0x400560;

fn stage29(m, idx, w6, w8, cnt) {
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
    }
    h::poke8(m, 0x4001DC, 0x29);
    h::poke8(m, 0x4001DC + 1, idx);
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    h::poke8(m, 0x4003BC, 0);
    // The record, at a signed multiple of 16.
    let rec = 0x401650 + s8v(idx) * 16;
    for j in 0..0x10 {
        h::poke8(m, rec + j, 0);
    }
    h::poke32(m, rec + 8, 0x400500);
    h::poke16(m, rec + 0x0C, w6);
    h::poke16(m, rec + 0x0E, w8);
    // P -> Q -> a sprite record -> sprite data.
    for j in 0..0x80 {
        h::poke8(m, 0x400500 + j, 0);
    }
    h::poke32(m, 0x400500, 0x400520);
    h::poke8(m, 0x400520, 2);
    h::poke8(m, 0x400520 + 1, 3);
    h::poke32(m, 0x400520 + 8, 0x400560);
    for j in 0..0x20 {
        h::poke8(m, 0x400560 + j, 0);
    }
    h::poke8(m, 0x400560, cnt);
    h::poke8(m, 0x400560 + 1, 1);
    h::poke8(m, 0x400560 + 2, 2);
    h::poke8(m, 0x400560 + 3, 3);
    h::poke8(m, 0x400560 + 4, 0x02);
    h::poke8(m, 0x400560 + 5, 0x01);
    h::poke16(m, 0x4003AE, 8);
    h::poke8(m, 0x4003E2, 1);
    h::poke16(m, 0x400406, 0);
    for i in 0..0x200 {
        h::poke16(m, 0xA02000 + i * 2, 0x7777);
    }
    h::arm_trap(m);
    rec
}

fn snap29(m, n) {
    let o = [h::rd16(m, 0x400406)];
    for k in 0..n {
        o.push(h::rd16(m, 0xA02080 + k * 2));
        o.push(h::rd16(m, 0xA02100 + k * 2));
        o.push(h::rd16(m, 0xA02000 + k * 2));
    }
    o
}

fn same29(a, b) {
    if a.len() != b.len() { return false; }
    for i in 0..a.len() {
        if a[i] != b[i] { return false; }
    }
    true
}

// B0: the two loads, by equivalence, across several counts.
for cnt in [1, 2, 3] {
    stage29(m, 0, 0x0040, 0x0020, cnt);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-29-eq" + cnt, 7, []);
    let via = snap29(m, 4);

    // $1A8D2 takes (spr, dx, dy, flags); the ROM pushes flags,
    // dy, dx, spr, so spr is the top argument. dx is the
    // +$0C word plus $18 and dy the +$0E word plus $10.
    let both = [];
    for cand in [0x400520, 0x400500] {
        stage29(m, 0, 0x0040, 0x0020, cnt);
        h::poke32(m, 0x4003FA, 0xA02080);
        h::poke32(m, 0x4003FE, 0xA02100);
        h::poke32(m, 0x4003F6, 0xA02000);
        h::poke32(m, 0x400402, 0xA02180 - 2);
        h::poke16(m, 0x400406, 0);
        h::arm_trap(m);
        h::plant(m, 0x401280, 0x1A8D2, "26f3e-29-emit", 7,
                 [cand, 0x58, 0x30, 0x2000]);
        both.push(snap29(m, 4));
    }
    if !same29(via, both[0]) {
        throw "26f3e-29-eq" + cnt + ": $26F3E gave " + via +
            " but the double dereference gives " + both[0];
    }
    if same29(via, both[1]) {
        throw "26f3e-29-eq" + cnt + ": the single dereference " +
            "agrees, so this vector cannot tell them apart";
    }
    vectors += 3;
}

// B1: the row window, tested on the +$0E word plus $10.
for w8 in [0x0000, 0x00EF, 0x00F0, 0xFFC1, 0xFFC0, 0x7FFF] {
    stage29(m, 0, 0x0040, w8, 1);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-29-w" + w8, 7, []);
    let n = h::rd16(m, 0x400406);
    let y = s16v(w8) + 0x10;
    let inside = y > -64 && y < 0x100;
    if inside && n == 0 {
        throw "a row of " + y + " is inside the window but " +
            "emitted nothing";
    }
    if !inside && n != 0 {
        throw "a row of " + y + " is outside the window but " +
            "emitted " + n;
    }
    vectors += 1;
}

// B2: the index scales by SIXTEEN ($27E84's asl.l #4) and is
// signed, so $FF puts the record sixteen bytes BELOW the table.
//
// This arm needs no decoy, and cannot have one: the stride is
// sixteen, so an unsigned read of index $FF would address
// $401650 plus $FF0, which is $402640 - PAST THE TOP OF THE 8 KB
// work RAM and unmapped. Phosphor refuses the write, which is
// the point: the unsigned reading is not merely wrong here, it
// is unaddressable, so a call that completes and emits
// correctly can only have used the signed address.
//
// The $2A arm does take a decoy, because its twelve-byte stride
// keeps the unsigned address inside RAM.
for idx in [0, 1, 0xFF, 0xFE] {
    stage29(m, idx, 0x0040, 0x0020, 1);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-29-i" + idx, 7, []);
    if h::rd16(m, 0x400406) != 1 {
        throw "26f3e-29-i" + idx + ": want 1 entry got " +
            h::rd16(m, 0x400406);
    }
    vectors += 1;
}

// ---------------------------------------------------------------
// The type-3 arm, $27A16 to $27AC0.
//
// THIS SCRIPT IS THE ONLY POSSIBLE COVERAGE FOR THIS ARM.
// src/extents.c's default case chases a value out of the record
// as a raw host pointer for types 3, 5, $0A and 6 - its own
// comment says those "need live ROM and stay out of host tests"
// - so the pre-pass cannot run in a host fixture and
// tests/test_build.c's list deliberately contains no type 3.
//
// Four emits: three at $3800 through the cells $40044A, $40044E
// and $400452, then one at $3000 through rr+$42. Every one of
// them is TWO loads - $27A64 is "movea.l $0040044A.l,A0" and
// $27A6A is "move.l (A0),-(A7)" - and the fourth is at rr+$42,
// NOT rr+$108. The port had b_rec scale that $42 by four, which
// is right where b_rec's third argument is a table index and
// wrong here where it is a byte offset. Both fixed in the same
// commit as this block.
//
// The window is wider than the other arms': $27A4C tests the
// column against $160, not $100.

const RR3 = 0x400A9C;

fn chain3(m, cell, p, q, data, word) {
    h::poke32(m, cell, p);
    h::poke32(m, p, q);
    h::poke32(m, q + 8, data);
    h::poke8(m, data, 1);
    h::poke8(m, data + 1, 0);
    h::poke8(m, data + 2, 0);
    h::poke8(m, data + 3, 0);
    h::poke16(m, data + 4, word);
}

fn stage3(m, ty, w4e, w50, decoy) {
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
    }
    h::poke8(m, 0x4001DC, ty);
    h::poke8(m, 0x4001DC + 1, 0);
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    h::poke8(m, 0x4003BC, 0);
    for j in 0..0x120 {
        h::poke8(m, 0x400A9C + j, 0);
    }
    h::poke16(m, 0x400A9C + 0x4E, w4e);
    h::poke16(m, 0x400A9C + 0x50, w50);
    for j in 0..0x200 {
        h::poke8(m, 0x400700 + j, 0);
    }
    chain3(m, 0x40044A, 0x400700, 0x400720, 0x400740, 0x0011);
    chain3(m, 0x40044E, 0x400760, 0x400780, 0x4007A0, 0x0022);
    chain3(m, 0x400452, 0x4007C0, 0x4007E0, 0x400800, 0x0033);
    chain3(m, 0x400A9C + 0x42, 0x400820, 0x400840, 0x400860,
           0x0044);
    if decoy {
        // A different chain where b_rec's scale-by-four would
        // have looked, emitting three entries instead of one.
        h::poke32(m, 0x400A9C + 0x108, 0x400880);
        h::poke32(m, 0x400880, 0x4008A0);
        h::poke32(m, 0x4008A0 + 8, 0x4008C0);
        h::poke8(m, 0x4008C0, 3);
        h::poke16(m, 0x4008C0 + 4, 0x0099);
    }
    h::poke16(m, 0x4003AE, 8);
    h::poke8(m, 0x4003E2, 1);
    h::poke16(m, 0x400406, 0);
    for i in 0..0x200 {
        h::poke16(m, 0xA02000 + i * 2, 0x7777);
    }
    h::arm_trap(m);
}

// C0: the four emits, by equivalence against four direct
// $1A8D2 calls in the ROM's own order and with its own flags.
// A mismatch anywhere - an address, a flag, or the order -
// shows up as a different triplet stream.
stage3(m, 3, 0x0040, 0x0020, true);
h::plant(m, 0x401280, 0x26F3E, "26f3e-t3", 7, []);
let via3 = snap29(m, 6);

stage3(m, 3, 0x0040, 0x0020, true);
h::poke32(m, 0x4003FA, 0xA02080);
h::poke32(m, 0x4003FE, 0xA02100);
h::poke32(m, 0x4003F6, 0xA02000);
h::poke32(m, 0x400402, 0xA02180 - 2);
h::poke16(m, 0x400406, 0);
h::arm_trap(m);
let dx3 = 0x40 + 0x18;
let dy3 = 0x20 + 0x10;
for one in [[0x400720, 0x3800], [0x400780, 0x3800],
            [0x4007E0, 0x3800], [0x400840, 0x3000]] {
    h::plant(m, 0x401280, 0x1A8D2, "26f3e-t3-emit", 7,
             [one[0], dx3, dy3, one[1]]);
}
let want3 = snap29(m, 6);
if !same29(via3, want3) {
    throw "26f3e-t3: $26F3E gave " + via3 +
        " but the four direct emits give " + want3;
}
if via3[0] != 4 {
    throw "26f3e-t3: want 4 entries got " + via3[0];
}
vectors += 5;

// C1: the fourth emit is at rr+$42. The decoy at rr+$108 emits
// three instead of one, so a scale-by-four would show as six
// entries rather than four.
stage3(m, 3, 0x0040, 0x0020, true);
h::plant(m, 0x401280, 0x26F3E, "26f3e-t3-off", 7, []);
if h::rd16(m, 0x400406) != 4 {
    throw "26f3e-t3-off: want 4 entries got " +
        h::rd16(m, 0x400406) + " - six would mean the fourth " +
        "emit read rr+$108";
}
vectors += 1;

// C2: the window, which for this arm runs to $160 rather than
// the $100 the others use.
for w50 in [0x0000, 0x014F, 0x0150, 0x00F0, 0xFFC1, 0xFFC0,
            0x7FFF] {
    stage3(m, 3, 0x0040, w50, true);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-t3-w" + w50, 7, []);
    let n = h::rd16(m, 0x400406);
    let x = s16v(w50) + 0x10;
    let inside = x > -64 && x < 0x160;
    if inside && n != 4 {
        throw "a column of " + x + " is inside the window but " +
            "emitted " + n;
    }
    if !inside && n != 0 {
        throw "a column of " + x + " is outside the window but " +
            "emitted " + n;
    }
    vectors += 1;
}

// ---------------------------------------------------------------
// Types 5 ($27DD0), $0A ($27E26) and $0C ($27D7A).
//
// Type 3's three siblings in the same port case label. All three
// resolve rr the same way, read the same two coordinate words,
// and emit ONCE through rr+$42 with two loads - the same bug
// type 3's fourth emit had, and fixed with it.
//
// They differ in three constants each, and one of those was
// wrong in the port:
//
//   type   row offset   flags   window
//   5      +$17         $1800   -$40 .. $100
//   $0A    +$18         $3000   -$40 .. $120
//   $0C    +$18         $3800   -$20 .. $100   <- not -$40
//
// $27DA0 is "moveq #-$20,D0" where the siblings use -$40, so
// type $0C's window starts $20 higher. The port had -$40 for
// all three.
//
// Like type 3, these arms cannot be host-tested: extents.c
// chases a raw host pointer for types 5 and $0A. ($0C's
// pre-pass arm is the flat one, but it shares this staging.)

fn arm_consts(ty) {
    if ty == 5 { return [0x17, 0x1800, -64, 0x100]; }
    if ty == 0x0A { return [0x18, 0x3000, -64, 0x120]; }
    [0x18, 0x3800, -32, 0x100]
}

// D0: each arm's single emit, by equivalence against one direct
// $1A8D2 call with that arm's own flags and row offset.
for ty in [5, 0x0A, 0x0C] {
    let k = arm_consts(ty);
    stage3(m, ty, 0x0040, 0x0020, true);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-s" + ty, 7, []);
    let got = snap29(m, 4);
    if got[0] != 1 {
        throw "26f3e-s" + ty + ": want 1 entry got " + got[0] +
            " - three would mean the emit read rr+$108";
    }

    stage3(m, ty, 0x0040, 0x0020, true);
    h::poke32(m, 0x4003FA, 0xA02080);
    h::poke32(m, 0x4003FE, 0xA02100);
    h::poke32(m, 0x4003F6, 0xA02000);
    h::poke32(m, 0x400402, 0xA02180 - 2);
    h::poke16(m, 0x400406, 0);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x1A8D2, "26f3e-s" + ty + "-emit", 7,
             [0x400840, 0x40 + k[0], 0x20 + 0x10, k[1]]);
    let want = snap29(m, 4);
    if !same29(got, want) {
        throw "26f3e-s" + ty + ": $26F3E gave " + got +
            " but a direct emit with offset " + k[0] +
            " and flags " + k[1] + " gives " + want;
    }
    vectors += 2;
}

// D1: THE WINDOWS, including type $0C's higher lower edge. A
// column of -$30 sits inside the -$40 windows and outside the
// -$20 one, so the same staging must emit for 5 and $0A and
// emit nothing for $0C. That one value is what separates the
// port's -$40 from the ROM's -$20.
for ty in [5, 0x0A, 0x0C] {
    let k = arm_consts(ty);
    for w50 in [0x0000, 0xFFC0, 0xFFD0, 0xFFE1, 0xFFE0, 0x00EF,
                0x00F0, 0x010F, 0x0110, 0x7FFF] {
        stage3(m, ty, 0x0040, w50, true);
        h::plant(m, 0x401280, 0x26F3E,
                 "26f3e-s" + ty + "w" + w50, 7, []);
        let n = h::rd16(m, 0x400406);
        let col = s16v(w50) + 0x10;
        let inside = col > k[2] && col < k[3];
        if inside && n != 1 {
            throw "type " + ty + " column " + col +
                " is inside (" + k[2] + ", " + k[3] +
                ") but emitted " + n;
        }
        if !inside && n != 0 {
            throw "type " + ty + " column " + col +
                " is outside (" + k[2] + ", " + k[3] +
                ") but emitted " + n;
        }
        vectors += 1;
    }
}

// ---------------------------------------------------------------
// Type 2 ($277B6).
//
// Two findings live here. The first is that this arm has NO
// coordinate window. Every sibling culls on y with a
// "moveq #-$40,D0 / cmp.w / bge" pair; $277B6 has no comparison
// on either coordinate at all - $277EC falls straight into the
// $277F2 dispatch, and the arm's only two exits are the byte
// gates at $277D2 (rr+$1C) and $278E0 (rr+$67). The port culled
// on -$40..$100 and so dropped sprites the ROM emits.
//
// The second is the sprite argument. $277F2 tests rr+$18
// against 2: equal takes $2781A, whose sprite is rr+$5A two
// loads deep ($2782C then $27830); not equal takes $2780C,
// which pushes the bare ROM address $21F36 with "pea". Both
// emit with flags $2800.
//
// $1EFFE[0] is $4009A4, and the next entry is $400A20, so the
// record has $7C bytes - enough for the rr+$67 gate this arm
// reads past its own first $60.

const T2REC = 0x4009A4;

fn stage2(m, sel, w1e, w20) {
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
    }
    h::poke8(m, 0x4001DC, 2);
    h::poke8(m, 0x4001DC + 1, 0);
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    h::poke8(m, 0x4003BC, 0);
    for j in 0..0x7C {
        h::poke8(m, 0x4009A4 + j, 0);
    }
    // The rr+$1C gate has to be non-zero or $277D2 leaves.
    h::poke8(m, 0x4009A4 + 0x1C, 1);
    h::poke8(m, 0x4009A4 + 0x18, sel);
    h::poke16(m, 0x4009A4 + 0x1E, w1e);
    h::poke16(m, 0x4009A4 + 0x20, w20);
    // rr+$38 stays zero so the triple loop appends nothing, and
    // rr+$67 stays zero so $278E0 leaves before the third emit.
    for j in 0..0x100 {
        h::poke8(m, 0x400700 + j, 0);
    }
    chain3(m, 0x4009A4 + 0x5A, 0x400700, 0x400720, 0x400740,
           0x0055);
    h::poke16(m, 0x4003AE, 8);
    h::poke8(m, 0x4003E2, 1);
    h::poke16(m, 0x400406, 0);
    for i in 0..0x200 {
        h::poke16(m, 0xA02000 + i * 2, 0x7777);
    }
    h::arm_trap(m);
}

// E0: NO WINDOW. The same staging at coordinates far outside
// -$40..$100 must still emit exactly one entry. A port that
// culls here answers 0 for most of this sweep.
for w1e in [0x0000, 0x0020, 0xFF00, 0xFFC0, 0xFFD0, 0x00F0,
            0x0100, 0x0200, 0x7F00, 0x7FFF] {
    for w20 in [0x0020, 0xFF00, 0x0400] {
        stage2(m, 2, w1e, w20);
        h::plant(m, 0x401280, 0x26F3E,
                 "26f3e-t2w" + w1e + "-" + w20, 7, []);
        let n = h::rd16(m, 0x400406);
        if n != 1 {
            throw "type 2 at y " + (s16v(w1e) + 0x18) + " x " +
                (s16v(w20) + 0x10) + " emitted " + n +
                " - this arm has no coordinate window";
        }
        vectors += 1;
    }
}

// E1: the rr+$5A sprite, two loads deep, by equivalence. The
// singly-dereferenced reading would pass $400700.
for w1e in [0x0020, 0xFFC0, 0x0400] {
    stage2(m, 2, w1e, 0x0020);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-t2eq" + w1e, 7, []);
    let got = snap29(m, 3);

    stage2(m, 2, w1e, 0x0020);
    h::poke32(m, 0x4003FA, 0xA02080);
    h::poke32(m, 0x4003FE, 0xA02100);
    h::poke32(m, 0x4003F6, 0xA02000);
    h::poke32(m, 0x400402, 0xA02180 - 2);
    h::poke16(m, 0x400406, 0);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x1A8D2, "26f3e-t2emit", 7,
             [0x400720, s16v(w1e) + 0x18, 0x20 + 0x10, 0x2800]);
    let want = snap29(m, 3);
    if !same29(got, want) {
        throw "26f3e-t2eq" + w1e + ": $26F3E gave " + got +
            " but a direct emit of $400720 gives " + want;
    }
    vectors += 2;
}

// E2: with rr+$18 not 2, the sprite is the ROM address $21F36
// itself - no indirection at all. Nothing in work RAM can be
// staged to fake that, so matching a direct call on $21F36
// pins both the constant and the branch sense at $277FA.
for sel in [0, 1, 3, 0xFF] {
    stage2(m, sel, 0x0020, 0x0020);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-t2c" + sel, 7, []);
    let got = snap29(m, 3);

    stage2(m, sel, 0x0020, 0x0020);
    h::poke32(m, 0x4003FA, 0xA02080);
    h::poke32(m, 0x4003FE, 0xA02100);
    h::poke32(m, 0x4003F6, 0xA02000);
    h::poke32(m, 0x400402, 0xA02180 - 2);
    h::poke16(m, 0x400406, 0);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x1A8D2, "26f3e-t2const", 7,
             [m.address(0, "sis_frame_21f36"), 0x20 + 0x18,
              0x20 + 0x10, 0x2800]);
    let want = snap29(m, 3);
    if !same29(got, want) {
        throw "26f3e-t2c" + sel + ": $26F3E gave " + got +
            " but a direct emit of $21F36 gives " + want;
    }
    vectors += 2;
}

// ---------------------------------------------------------------
// Types 4, 6, $0E, 7, 8, 9 and $0F.
//
// The seven arms that emit exactly one sprite from a cleared
// record, so one staging covers them all. Each reads a
// coordinate pair at a base of its own and a sprite through two
// loads, and each carries its own flags word and window:
//
//   type  record    coords  sprite  flags   window
//   4     $401302   +$28    +$58    $2000   -$20 .. $100
//   6     $400A9C   +$4E    +$42    $3800   -$40 .. $140
//   $0E   $401482   +$28    +$3A    $3000   -$30 .. $120
//   7     $401890   +$20    +$1C    $2800   -$10 .. $100
//   8     $401890   +$20    +$1C    $3000   -$10 .. $100
//   9     $401890   +$20    +$1C    $2000   -$10 .. $100
//   $0F   $4019F8   +$20    +$1C    $3800   -$10 .. $100
//
// Types 7, 8 and 9 are three separate ROM arms at $28018,
// $2806E and $280C4 that are identical instruction for
// instruction except that one "pea" - so they share a body in
// the port, and these vectors are what justify that.
//
// Type 6's flags are computed: $27F30 compares $220EE against
// the long the sprite cell points at, and takes $3800 when that
// is the larger. Every sprite record a work-RAM chain can name
// is above $220EE, so this staging always lands on $3800; the
// $2800 side would need a sprite record in ROM.
//
// The records are each table's entry 0, read out of the ROM
// tables at $1F006, $1F016, $1F07A, $1F096 and $1F0BA.

fn armspec(ty) {
    if ty == 4 { return [0x401302, 0x28, 0x58, 0x2000, -32, 0x100]; }
    if ty == 6 { return [0x400A9C, 0x4E, 0x42, 0x3800, -64, 0x140]; }
    if ty == 0x0E { return [0x401482, 0x28, 0x3A, 0x3000, -48, 0x120]; }
    if ty == 7 { return [0x401890, 0x20, 0x1C, 0x2800, -16, 0x100]; }
    if ty == 8 { return [0x401890, 0x20, 0x1C, 0x3000, -16, 0x100]; }
    if ty == 9 { return [0x401890, 0x20, 0x1C, 0x2000, -16, 0x100]; }
    [0x4019F8, 0x20, 0x1C, 0x3800, -16, 0x100]
}

fn stagearm(m, ty, w0, w1) {
    let k = armspec(ty);
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
    }
    h::poke8(m, 0x4001DC, ty);
    h::poke8(m, 0x4001DC + 1, 0);
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    h::poke8(m, 0x4003BC, 0);
    for j in 0..0x120 {
        h::poke8(m, k[0] + j, 0);
    }
    h::poke16(m, k[0] + k[1], w0);
    h::poke16(m, k[0] + k[1] + 2, w1);
    for j in 0..0x80 {
        h::poke8(m, 0x400700 + j, 0);
    }
    chain3(m, k[0] + k[2], 0x400700, 0x400720, 0x400740, 0x0066);
    h::poke16(m, 0x4003AE, 8);
    h::poke8(m, 0x4003E2, 1);
    h::poke16(m, 0x400406, 0);
    for i in 0..0x200 {
        h::poke16(m, 0xA02000 + i * 2, 0x7777);
    }
    h::arm_trap(m);
}

// F0: each arm's single emit, by equivalence against a direct
// $1A8D2 call with that arm's own sprite offset and flags. The
// singly-dereferenced reading would pass $400700, whose bytes
// make a count-0 sprite and append 256 times.
for ty in [4, 6, 0x0E, 7, 8, 9, 0x0F] {
    let k = armspec(ty);
    stagearm(m, ty, 0x0040, 0x0020);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-a" + ty, 7, []);
    let got = snap29(m, 4);
    if got[0] != 1 {
        throw "26f3e-a" + ty + ": want 1 entry got " + got[0];
    }

    stagearm(m, ty, 0x0040, 0x0020);
    h::poke32(m, 0x4003FA, 0xA02080);
    h::poke32(m, 0x4003FE, 0xA02100);
    h::poke32(m, 0x4003F6, 0xA02000);
    h::poke32(m, 0x400402, 0xA02180 - 2);
    h::poke16(m, 0x400406, 0);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x1A8D2, "26f3e-a" + ty + "-emit", 7,
             [0x400720, 0x40 + 0x18, 0x20 + 0x10, k[3]]);
    let want = snap29(m, 4);
    if !same29(got, want) {
        throw "26f3e-a" + ty + ": $26F3E gave " + got +
            " but a direct emit with flags " + k[3] + " gives " +
            want;
    }
    vectors += 2;
}

// F1: each arm's own window, both edges. The seven use four
// different lower bounds and three different upper ones, so a
// bound copied from a sibling shows up here.
for ty in [4, 6, 0x0E, 7, 8, 9, 0x0F] {
    let k = armspec(ty);
    for w1 in [0x0000, 0xFFC0, 0xFFD0, 0xFFE0, 0xFFF0, 0xFFF1,
               0x00EF, 0x00F0, 0x010F, 0x0110, 0x012F, 0x0130,
               0x7FFF] {
        stagearm(m, ty, 0x0040, w1);
        h::plant(m, 0x401280, 0x26F3E, "26f3e-a" + ty + "w" + w1,
                 7, []);
        let n = h::rd16(m, 0x400406);
        let col = s16v(w1) + 0x10;
        let inside = col > k[4] && col < k[5];
        if inside && n != 1 {
            throw "type " + ty + " column " + col +
                " is inside (" + k[4] + ", " + k[5] +
                ") but emitted " + n;
        }
        if !inside && n != 0 {
            throw "type " + ty + " column " + col +
                " is outside (" + k[4] + ", " + k[5] +
                ") but emitted " + n;
        }
        vectors += 1;
    }
}

// ---------------------------------------------------------------
// THE ARMS THE STRUCTURAL FIXTURE CANNOT SEE. Every record above is
// staged type 0 so the walk runs its length and emits nothing, which
// is what isolates the shell - and it is also why a teeth run over
// the port found sixteen breaks this file passed. The blocks below
// are what it condemned: the shared sprite-part walk, kind 1, kind
// 6's table tail and kind $2C.
//
// WHAT EACH ONE NEEDS is a frame pointer that draws nothing, so the
// only objects in the list are the ones being asserted. A long of
// -1 is $1A8D2's own "no frame", and slot 1 of the record array is
// never read when the queue names only slot 0, so it is where that
// long is parked.

fn stage_entry(m, ty, idx) {
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
    }
    h::poke8(m, 0x4001DC, ty);
    h::poke8(m, 0x4001DC + 1, idx);
    for i in 0..0x1F {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
    h::poke8(m, 0x4003BC, 0);
    h::poke32(m, 0x4001EA, 0xFFFFFFFF);
    h::poke8(m, 0x4003E2, 1);
    h::poke16(m, 0x400406, 0);
    // EIGHT, SO THE PAGE OFFSET IS ZERO. The routine stages
    // `$4003AE ^ 8` and takes bit 3 of the result, so a live word of
    // 8 selects bank 0 and obj() below can read the streams at their
    // bases. Staging a 0 here puts every object $200 further on and
    // reads back the $7777 fill, which is how this was first wrong.
    h::poke16(m, 0x4003AE, 8);
    for i in 0..0x400 {
        h::poke16(m, 0xA02000 + i * 2, 0x7777);
    }
}

// One emitted object, read back out of the four streams.
fn obj(m, n) {
    [h::rd16(m, 0xA02080 + n * 2),
     h::rd16(m, 0xA02100 + n * 2),
     h::rd16(m, 0xA02000 + n * 2),
     h::rd16(m, 0xA02180 - 2 + n * 2)]
}

fn pos5(v) { ((v * 32) & 0x3FE0) }

// ---- the shared sprite-part walk, through kind 4 ----------------
//
// $27E0A: the attribute takes the code's low eleven bits, the column
// word takes the offset plus $18 scaled by 32 WITH BIT 15 SET, and
// the row word takes the offset plus $10 scaled by 32 with the
// code's bit 15 and its bits 11 through 13 laid in. Four arms share
// it; kind 4 is the one staged here because its own sprite can be
// silenced with a -1 frame.
let parts_checked = 0;
for probe in [
    // [code, off_x, off_y]
    [0x0001, 0, 0], [0x07FF, 4, 7], [0x8001, -3, 2],
    [0x3801, 9, -5], [0x1234, 0x20, 0x30], [0xFFFF, 1, 1],
] {
    let code = probe[0];
    let ox = probe[1];
    let oy = probe[2];

    stage_entry(m, 4, 0);
    let rr = h::rd32(m, 0x1F006);
    for j in 0..0x60 { h::poke8(m, rr + j, 0); }
    h::poke16(m, rr + 0x28, 0);        // column
    h::poke16(m, rr + 0x2A, 0);        // row, inside the window
    h::poke32(m, rr + 0x58, 0x4001EA);  // the silent sprite
    h::poke16(m, rr + 0x2C, code);
    h::poke16(m, rr + 0x2E, ox & 0xFFFF);
    h::poke16(m, rr + 0x30, oy & 0xFFFF);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-part" + code, 7, []);

    let n = h::rd16(m, 0x400406);
    if n != 1 {
        throw "part " + code + ": want one object, got " + n;
    }
    let got = obj(m, 0);
    let want_attr = code & 0x7FF;
    let want_x = pos5(ox + 0x18) | 0x8000;
    let want_y = pos5(oy + 0x10) | ((code >> 11) & 7) | (code & 0x8000);
    if got[0] != want_attr {
        throw "part " + code + ": attr want " + want_attr + " got " + got[0];
    }
    if got[1] != want_x {
        throw "part " + code + ": column want " + want_x + " got " + got[1];
    }
    if got[2] != want_y {
        throw "part " + code + ": row want " + want_y + " got " + got[2];
    }
    parts_checked += 1;
    vectors += 1;
}

// THE PART COUNT, which is the array's own length and differs by arm:
// five for kinds 1, 2 and 4, three for kind $0F. A walk that runs one
// entry short or one long is what this catches.
for probe in [[4, 5], [0x0F, 3]] {
    let ty = probe[0];
    let want = probe[1];
    stage_entry(m, ty, 0);
    let rr = if ty == 4 { h::rd32(m, 0x1F006) } else { h::rd32(m, 0x1F0BA) };
    let pbase = if ty == 4 { 0x2C } else { 0x26 };
    let abase = if ty == 4 { 0x58 } else { 0x1C };
    let rowat = if ty == 4 { 0x2A } else { 0x22 };
    let colat = if ty == 4 { 0x28 } else { 0x20 };
    for j in 0..0x60 { h::poke8(m, rr + j, 0); }
    h::poke16(m, rr + colat, 0);
    h::poke16(m, rr + rowat, 0);
    h::poke32(m, rr + abase, 0x4001EA);
    // Six non-zero triples, so only the bound can stop the walk.
    for k in 0..6 {
        h::poke16(m, rr + pbase + k * 6, 0x11 + k);
        h::poke16(m, rr + pbase + k * 6 + 2, k);
        h::poke16(m, rr + pbase + k * 6 + 4, k);
    }
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-pn" + ty, 7, []);
    let n = h::rd16(m, 0x400406);
    if n != want {
        throw "type " + ty + ": want " + want + " parts, got " + n;
    }
    vectors += 1;
}

// A ZERO CODE ENDS THE WALK, which is the one word $264F6 clears.
{
    stage_entry(m, 4, 0);
    let rr = h::rd32(m, 0x1F006);
    for j in 0..0x60 { h::poke8(m, rr + j, 0); }
    h::poke32(m, rr + 0x58, 0x4001EA);
    h::poke16(m, rr + 0x2C, 0x21);
    h::poke16(m, rr + 0x2C + 6, 0);     // the terminator
    h::poke16(m, rr + 0x2C + 12, 0x23);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-pzero", 7, []);
    let n = h::rd16(m, 0x400406);
    if n != 1 {
        throw "a zero code should end the walk at one, got " + n;
    }
    vectors += 1;
}

// ---- kind $2C, the drifting marbles -----------------------------
//
// TEN BYTES AND TWELVE-POINT-FOUR. $27906 is `mulu.w #$a` on the
// index and $2791C and $27922 are both `asr.w #4`, so a position
// here carries four fractional bits where every other arm carries
// sixteen. Two objects, two codes apart, and NO BOUND TEST AT ALL.
let drift_checked = 0;
for probe in [
    // [col, row, code]
    [0, 0, 0], [0x40, 0x80, 0x12], [-48, 0x200, 0x7F],
    [0x1FF, -64, 0x40], [0x100, 0x100, 0x2A],
] {
    let dcol = probe[0];
    let drow = probe[1];
    let dcode = probe[2];

    stage_entry(m, 0x2C, 0);
    for j in 0..10 { h::poke8(m, 0x400A9C + j, 0); }
    h::poke16(m, 0x400A9C, dcol & 0xFFFF);
    h::poke16(m, 0x400A9C + 2, drow & 0xFFFF);
    h::poke16(m, 0x400A9C + 8, dcode);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-drift" + dcode, 7, []);

    let n = h::rd16(m, 0x400406);
    if n != 2 {
        throw "drift " + dcode + ": want two objects, got " + n;
    }
    // asr.w #4 on the staged words, then the row takes a further $10.
    let c4 = s16v(dcol) / 16;
    let r4 = s16v(drow) / 16 + 0x10;
    let a = obj(m, 0);
    let b = obj(m, 1);
    if a[0] != ((dcode | 1) & 0xFFFF) {
        throw "drift " + dcode + ": first attr want " + ((dcode | 1) & 0xFFFF) +
            " got " + a[0];
    }
    if b[0] != ((dcode | 3) & 0xFFFF) {
        throw "drift " + dcode + ": second attr want " + ((dcode | 3) & 0xFFFF) +
            " got " + b[0];
    }
    if a[1] != pos5(c4 - 8) {
        throw "drift " + dcode + ": first column want " + pos5(c4 - 8) +
            " got " + a[1];
    }
    if b[1] != pos5(c4) {
        throw "drift " + dcode + ": second column want " + pos5(c4) +
            " got " + b[1];
    }
    // The $10001 the code is or'd with puts a 1 in the row word's low bit.
    if a[2] != (pos5(r4) | 1) {
        throw "drift " + dcode + ": first row want " + (pos5(r4) | 1) +
            " got " + a[2];
    }
    if b[2] != (pos5(r4) | 1) {
        throw "drift " + dcode + ": second row want " + (pos5(r4) | 1) +
            " got " + b[2];
    }
    drift_checked += 1;
    vectors += 1;
}

// ---- kind 1, the player slot ------------------------------------
//
// EIGHT BLOCKS AND TWO MODE SETS. $27356 skips the ball-and-shadow
// pair and the lone code 7 for modes 4, $A, $B, 9, 2, 1 and 5;
// $273D0 skips the four orientation segments for 9, 2, 1 and 5, and
// $274FC draws through $1A8D2 instead for exactly those four. The
// counts below are what tells the two sets apart, and a mode moved
// from one to the other changes them.
fn stage_slot(m, mode, shadow) {
    stage_entry(m, 1, 0);
    let rr = h::rd32(m, 0x1EFF6);
    for j in 0..0xE2 { h::poke8(m, rr + j, 0); }
    h::poke8(m, rr + 0x19, 0);          // the palette index
    h::poke8(m, rr + 0x1A, mode);
    h::poke8(m, rr + 0x1C, shadow);
    h::poke32(m, rr + 0x1E, 0);         // the trail's first entry
    h::poke32(m, rr + 0x5A, 0x4001EA);   // the marble modes' frame
    h::poke32(m, rr + 0x62, 0x4001EA);
    h::poke32(m, rr + 0xCC, 0x4001EA);
    h::poke32(m, rr + 0xD4, 0xFFFFFFFF);
    h::arm_trap(m);
    rr
}

// A CLEAR SHADOW BYTE DRAWS NOTHING AT ALL, whatever the mode.
for mode in [0, 1, 4, 6, 8, 0x0B] {
    stage_slot(m, mode, 0);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-k1off" + mode, 7, []);
    let n = h::rd16(m, 0x400406);
    if n != 0 {
        throw "kind 1 mode " + mode +
            " with a clear shadow emitted " + n;
    }
    vectors += 1;
}

// The two mode sets, by how many objects each draws with every
// sprite list empty: three for a plain mode (the pair plus the lone
// code 7) and none for the marble modes, which draw through a frame
// that is -1 here.
for probe in [
    [0, 3], [3, 3], [6, 3], [7, 3], [8, 3],
    [1, 0], [2, 0], [5, 0], [9, 0],
    [4, 0], [0x0A, 0], [0x0B, 0],
] {
    let mode = probe[0];
    let want = probe[1];
    stage_slot(m, mode, 1);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-k1m" + mode, 7, []);
    let n = h::rd16(m, 0x400406);
    if n != want {
        throw "kind 1 mode " + mode + ": want " + want +
            " objects, got " + n;
    }
    vectors += 1;
}

// THE FOUR ORIENTATION SEGMENTS, and the walk that is NOT dl_parts:
// no bit 15 on the column word and the palette IS or'd into the
// attribute. Mode 0 runs it; mode 1 does not.
{
    let rr = stage_slot(m, 0, 1);
    for k in 0..5 {
        h::poke16(m, rr + 0xA4 + k * 6, 0x31 + k);
        h::poke16(m, rr + 0xA4 + k * 6 + 2, k);
        h::poke16(m, rr + 0xA4 + k * 6 + 4, k);
    }
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-k1ori", 7, []);
    // Two for the pair, FOUR segments and not five, one for the code 7.
    let n = h::rd16(m, 0x400406);
    if n != 7 {
        throw "kind 1 ori: want 2 + 4 + 1 objects, got " + n;
    }
    // The segments are objects 2 through 5.
    let seg = obj(m, 2);
    if seg[0] != 0x31 {
        throw "kind 1 ori: attr want $31 got " + seg[0];
    }
    if seg[1] != pos5(0x18) {
        throw "kind 1 ori: column want " + pos5(0x18) +
            " with NO bit 15, got " + seg[1];
    }
    vectors += 1;
}

// BIT 14 OF A PART'S CODE SPLITS THE WALK, and kind 1's sight list
// is the only place it is read: clear puts the part in the record's
// own palette with no flip on the column, set takes the flip and
// leaves the palette alone.
for probe in [[0x0051, 0], [0x4051, 1]] {
    let code = probe[0];
    let flipped = probe[1];
    let rr = stage_slot(m, 0, 1);
    h::poke8(m, rr + 0x19, 1);          // a palette to tell apart
    h::poke16(m, rr + 0x38, code);
    h::poke16(m, rr + 0x3A, 0);
    h::poke16(m, rr + 0x3C, 0);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-k1b14-" + code, 7, []);
    let n = h::rd16(m, 0x400406);
    if n != 4 {
        throw "kind 1 bit 14 " + code + ": want 4 objects, got " + n;
    }
    // OBJECT 3, NOT 2: the blocks run in order and the sight list is
    // emitted after the ball pair and the lone code 7, so indices 0
    // and 1 are the pair and 2 is the code 7.
    let p = obj(m, 3);
    let want_attr = if flipped == 1 { code & 0x7FF }
                    else { (code & 0x7FF) | 0x800 };
    let want_col = if flipped == 1 { pos5(0x18) | 0x8000 } else { pos5(0x18) };
    if p[0] != want_attr {
        throw "kind 1 bit 14 " + code + ": attr want " + want_attr +
            " got " + p[0];
    }
    if p[1] != want_col {
        throw "kind 1 bit 14 " + code + ": column want " + want_col +
            " got " + p[1];
    }
    vectors += 1;
}

// ---- kind 6's table tail ----------------------------------------
//
// FOUR MORE OBJECTS, AND ONLY FOR ONE SCRIPT. $27B0A compares the
// record's +$46 against sis_anim_2227a EXACTLY, $27B2C turns the
// distance from +$42 to it into a frame index, and sis_kind6_code
// supplies a code per frame with $FFFF meaning draw nothing. The four
// step 8 across and 4 down from the record's own column.
//
// MEASURED AS A DELTA, because +$42 is dereferenced for the record's
// OWN sprite and points into Atari's animation data, which this
// fixture cannot stage. Holding +$42 still and moving +$46 off the
// gate by two leaves that sprite drawing exactly what it drew before,
// so the difference between the two runs is the tail and nothing
// else. Asserting an absolute count here would be asserting whatever
// frame $2227A happens to hold.
fn stage_k6(m, anim_a, anim_shown) {
    stage_entry(m, 6, 0);
    let rr = h::rd32(m, 0x1F016);
    for j in 0..0x56 { h::poke8(m, rr + j, 0); }
    h::poke16(m, rr + 0x4E, 0);          // column
    h::poke16(m, rr + 0x50, 0);          // row, inside the window
    h::poke32(m, rr + 0x42, anim_shown);
    h::poke32(m, rr + 0x46, anim_a);
    h::arm_trap(m);
    rr
}

fn k6_count(m, label, anim_a, anim_shown) {
    stage_k6(m, anim_a, anim_shown);
    h::plant(m, 0x401280, 0x26F3E, label, 7, []);
    h::rd16(m, 0x400406)
}

// THE FIRST THREE FRAMES HOLD $FFFF and draw nothing; frame 3 on
// draws four. The index is a distance in LONGS, so the shift is two
// and frame F sits at $2227A plus 4F.
for frame in [0, 1, 2, 3, 4, 7, 11, 22] {
    let shown = k6list + frame * 4;
    let on = k6_count(m, "26f3e-k6on" + frame, k6list, shown);
    let off = k6_count(m, "26f3e-k6off" + frame, k6list + 2, shown);
    let want = if frame < 3 { 0 } else { 4 };
    if on - off != want {
        throw "kind 6 frame " + frame + ": the tail should add " + want +
            " objects, added " + (on - off) + " (gate on " + on +
            ", gate off " + off + ")";
    }
    if want == 4 {
        // The tail is emitted last, so it is the final four entries.
        stage_k6(m, k6list, shown);
        h::plant(m, 0x401280, 0x26F3E, "26f3e-k6w" + frame, 7, []);
        let n = h::rd16(m, 0x400406);
        let first = obj(m, n - 4);
        for k in 1..4 {
            let o = obj(m, n - 4 + k);
            if o[0] != first[0] {
                throw "kind 6 frame " + frame + " tail object " + k +
                    ": code want " + first[0] + " got " + o[0];
            }
            let dx = (o[1] & 0x3FE0) - (first[1] & 0x3FE0);
            let dy = (o[2] & 0x3FE0) - (first[2] & 0x3FE0);
            if dx != k * 8 * 32 {
                throw "kind 6 frame " + frame + " tail object " + k +
                    ": column step want " + (k * 8 * 32) + " got " + dx;
            }
            if dy != k * 4 * 32 {
                throw "kind 6 frame " + frame + " tail object " + k +
                    ": row step want " + (k * 4 * 32) + " got " + dy;
            }
        }
        // A $FFFF code draws nothing, so a code that got through is
        // never the terminator value.
        if first[0] == 0x7FF {
            throw "kind 6 frame " + frame +
                ": a code of $FFFF should have drawn no tail";
        }
    }
    vectors += 1;
}

// ---- kind 2's shadow gate ----------------------------------------
//
// THE BYTE AT +$1C DECIDES WHETHER THE RECORD IS DRAWN AT ALL, and a
// teeth run found it untested: a port that tested the wrong value
// passed every vector above, because none of them staged a clear one.
// Kind 1's gate is covered by its own block; this is the twin.
for probe in [[0, 0], [1, 1], [0x80, 1], [0xFF, 1]] {
    let shadow = probe[0];
    let draws = probe[1];
    stage_entry(m, 2, 0);
    let rr = h::rd32(m, 0x1EFFE);
    for j in 0..0x7C { h::poke8(m, rr + j, 0); }
    h::poke8(m, rr + 0x18, 2);           // status 2: the record's own frame
    h::poke8(m, rr + 0x1C, shadow);
    h::poke32(m, rr + 0x1E, 0);          // the trail's first entry
    h::poke32(m, rr + 0x5A, 0x4001EA);   // a frame of -1 draws nothing
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-k2sh" + shadow, 7, []);

    // With a -1 frame the sprite draws nothing either way, so the
    // parts are what separates the two: one triple, drawn only when
    // the gate lets the arm run.
    let n = h::rd16(m, 0x400406);
    if n != 0 {
        throw "kind 2 shadow " + shadow +
            ": a -1 frame and no parts should draw nothing, got " + n;
    }
    // Now with a part, so the gate has something to let through.
    stage_entry(m, 2, 0);
    for j in 0..0x7C { h::poke8(m, rr + j, 0); }
    h::poke8(m, rr + 0x18, 2);
    h::poke8(m, rr + 0x1C, shadow);
    h::poke32(m, rr + 0x1E, 0);
    h::poke32(m, rr + 0x5A, 0x4001EA);
    h::poke16(m, rr + 0x38, 0x61);
    h::poke16(m, rr + 0x3A, 0);
    h::poke16(m, rr + 0x3C, 0);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-k2sp" + shadow, 7, []);
    let got = h::rd16(m, 0x400406);
    if got != draws {
        throw "kind 2 shadow " + shadow + ": want " + draws +
            " objects, got " + got;
    }
    vectors += 1;
}

// ---- the bounds that only a full list can reach -----------------
//
// THREE NUMBERS THE STRUCTURAL FIXTURE CANNOT TEST, because its queue
// terminates after a handful of entries and its records emit nothing:
// the 31-byte scan, the 60-object cap, and the 56 words of index
// fill. A teeth run found all three invisible. Each needs a list that
// actually reaches the limit, which is what these three build.
//
// Slot 0 is staged as a kind $2C record, worth two objects and no
// bound test of its own, so the object count is exactly twice the
// number of queue entries the walk honors. Slot 1 stays kind 0, worth
// none, which is how the scan bound is separated from the cap.
fn stage_full(m, queue) {
    h::budget(m, 1);
    for i in 0..31 {
        let at = 0x4001DC + i * 0x0E;
        for j in 0..0x0E {
            h::poke8(m, at + j, 0);
        }
    }
    h::poke8(m, 0x4001DC, 0x2C);            // slot 0: two objects
    h::poke8(m, 0x4001DC + 1, 0);
    h::poke8(m, 0x4001DC + 0x0E, 0);        // slot 1: kind 0, silent
    for i in 0..0x20 {
        h::poke8(m, 0x4003BC + i, queue[i]);
    }
    for j in 0..10 { h::poke8(m, 0x400A9C + j, 0); }
    h::poke16(m, 0x400A9C + 8, 0x55);
    h::poke8(m, 0x4003E2, 1);
    h::poke16(m, 0x400406, 0);
    h::poke16(m, 0x4003AE, 8);
    for i in 0..0x400 {
        h::poke16(m, 0xA02000 + i * 2, 0x7777);
    }
    h::arm_trap(m);
}

// THE CAP. Thirty-one entries of two objects is sixty-two, and the
// test at $2705E is made BEFORE each entry, so the walk gives up
// having emitted exactly sixty. A cap of 64 lets all thirty-one
// through and reports 62.
{
    let q = [];
    for i in 0..0x20 { q.push(0); }
    stage_full(m, q);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-cap", 7, []);
    let n = h::rd16(m, 0x400406);
    if n != 60 {
        throw "a queue of 31 two-object entries should stop at 60, got " + n;
    }
    vectors += 1;
}

// THE SCAN BOUND. Thirty-one silent entries and the thirty-second
// byte naming the only record that draws: a walk that honors 31
// never reads it, and one that reads 32 bytes emits two objects. The
// cap is nowhere near, so this isolates the bound.
{
    let q = [];
    for i in 0..0x1F { q.push(1); }
    q.push(0);
    stage_full(m, q);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-scan", 7, []);
    let n = h::rd16(m, 0x400406);
    if n != 0 {
        throw "the 32nd queue byte must not be read, but it emitted " + n;
    }
    vectors += 1;
}

// THE FILL'S LENGTH, from the far end. $26FF8 lays down $38 words
// and stops, so the eight after them are whatever was there - and a
// fill that runs to 64 overwrites them. Reading the garbage back is
// the only way to see the difference, because every index the list
// can reach is below 56 either way.
{
    let q = [];
    for i in 0..0x20 { q.push(0xFF); }
    stage_full(m, q);
    h::plant(m, 0x401280, 0x26F3E, "26f3e-fillend", 7, []);
    for k in 0..0x38 {
        let want = k;
        let got = h::rd16(m, 0xA02180 + k * 2);
        if got != want {
            throw "index fill word " + k + ": want " + want + " got " + got;
        }
    }
    for k in 0x38..0x40 {
        let got = h::rd16(m, 0xA02180 + k * 2);
        if got != 0x7777 {
            throw "the fill stops at $38 words, but word " + k +
                " was written: " + got;
        }
    }
    vectors += 1;
}

print("26f3e ok: " + vectors + " structural vectors, page word " +
      "and both pages, index fill, count clear, the three loop " +
      "bounds and the sort gate (sorted " + sorted +
      "), plus the type-$2A, type-$29, type-3, 5, $0A and $0C " +
      "arms, type 2's absent window, and types 4, 6, " +
      "$0E, 7, 8, 9 and $0F; and the four the structural fixture " +
      "could not see - the shared part walk (" + parts_checked +
      " codes), kind 1's two mode sets and its bit-14 split, kind " +
      "6's table tail, and kind $2C (" + drift_checked + " records); " +
      "kind 2's shadow gate, and the full-list bounds: the " +
      "60-object cap, the 31-byte " +
      "scan and the 56-word fill read back from both ends");
