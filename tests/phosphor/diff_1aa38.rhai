// diff_1aa38.rhai - ROM-vs-C differential for $1AA38, the terrain
// tile classifier, ported as sis_tclassify in src/tsearch.c.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1aa38.rhai \
//     --machine marblemadness <roms>
//
// Twenty-two passes over four-word groups. Each pass reads four
// corner values, classifies them into a code, hands that to
// $1ABD4, and writes the answer back over the FIRST word of the
// group it just read.
//
// HOW THE EXPECTATION IS CHECKED, which is the whole trick here.
// $1ABD4 does not terminate when its key is absent, so a wrong
// code would hang rather than fail. Each vector therefore stages
// $1ABD4's table as exactly two entries - the expected code minus
// two, and the expected code - so:
//
//   right code -> found at index 1 -> a 1 is written back
//   wrong code -> never found -> the plant times out and throws
//
// which turns a hang into an ordinary failure, and distinguishes a
// real match from a zero written by accident.
//
// The table's first entry is 0, because the OTHER twenty groups in
// the block are all zeros and classify to a code of 0 - without it
// they hang the search before the group under test is reached.
//
// The classifier's paths, in the order it tries them:
//
//   corner 0 non-zero and below 4096      -> the code IS corner 0
//   any non-zero corner outside the band
//     [ref - 64, ref + 64)                -> the general path
//   all four corners equal                -> corner 0 - ref - 4032,
//                                            or 0 when they are 0
//   exactly two distinct values           -> a band code built from
//                                            the larger value, the
//                                            difference through the
//                                            $1EC28 table, and one
//                                            bit per corner that
//                                            holds the larger
//   anything else                         -> the general path
//
// The band test is "ref - 64 > v or ref + 64 <= v", so the window
// is half open: ref + 64 itself is OUT and ref - 64 is in.

import "mach" as h;

// WHAT THIS FILE WAS BEFORE: a ROM characterization test. It ran green
// against the stock set for as long as $1AA38 was unported, so every
// expectation below was checked against Atari's own behavior before it
// was ever asked of ours. That is the best starting position a
// differential can have, and it is why the vectors here are asserted
// rather than recorded.
let m = open_lenient("marblemadness", "build/romset-mod");

const GROUPS = 0x401000;
const KEYTAB = 0x400474;
const SRCH_BASE = 0x40065A;
const SRCH_END = 0x40065E;
const SRCH_TAB = 0x400C00;
const DIFFTAB = 0x1EC28;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Stage one group of four corners, a reference value, and the
// search table holding the expected code at index 1.
fn stage(m, v0, v1, v2, v3, expected) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x100 {
        h::poke8(m, 0x401000 + j, 0);
    }
    h::poke16(m, 0x401000 + 0, v0);
    h::poke16(m, 0x401000 + 2, v1);
    h::poke16(m, 0x401000 + 4, v2);
    h::poke16(m, 0x401000 + 6, v3);
    // The key table for the general path is TWO loads deep:
    // $1AA44 reads $400474 into a0, $1AA4A reads (a0) into d6, and
    // d6 is the base. Terminated at its first entry.
    h::poke32(m, 0x400474, 0x400D00);
    h::poke32(m, 0x400D00, 0x400D10);
    h::poke32(m, 0x400D10, 0xFFFFFFFF);
    // $1ABD4's table, sorted: 0 for the all-zero groups, then the
    // code under test. A correct classification lands on index 1.
    h::poke16(m, 0x400C00, 0);
    h::poke16(m, 0x400C02, expected & 0xFFFF);
    h::poke32(m, 0x40065A, 0x400C00);
    h::poke32(m, 0x40065E, 0x400C02);
}

// flag, ref, pointer - the three longs the ROM reads at sp+48,
// sp+52 and sp+56.
fn run(m, flag, ref) {
    h::plant(m, 0x401280, 0x1AA38, "1aa38", 60, [flag, ref, 0x401000]);
}

// ---------------- the quick exit ----------------

// A non-zero first corner below 4096 IS the code, whatever the
// other three hold and whatever the reference is.
stage(m, 100, 7000, 8000, 9000, 100);
run(m, 0, 1000);
want(h::rd16(m, 0x401000), 1, "1aa38 a first corner under 4096 is the code");
vectors += 1;

stage(m, 4095, 0, 0, 0, 4095);
run(m, 0, 1000);
want(h::rd16(m, 0x401000), 1, "1aa38 4095 still takes the quick exit");
vectors += 1;

// ---------------- all four equal ----------------

// The code is corner 0 less the reference less 4032. Corner 0 has
// to be at or above 4096 or the quick exit takes it first.
stage(m, 5000, 5000, 5000, 5000, (5000 - 5000 - 4032) & 0xFFFF);
run(m, 0, 5000);
want(h::rd16(m, 0x401000), 1, "1aa38 four equal corners give v - ref - 4032");
vectors += 1;

// All four zero is a code of 0 instead - the subtraction is
// skipped entirely.
stage(m, 0, 0, 0, 0, 1);
run(m, 0, 1000);
want(h::rd16(m, 0x401000), 0, "1aa38 four zero corners give a code of 0");
vectors += 1;

// ---------------- the band ----------------

// ref + 64 is OUTSIDE the window, so it takes the general path.
// The general path's code is a byte offset into the key table,
// which is terminated at its first entry, so the offset is 4.
stage(m, 5000, 5000, 5000, 5064, 4);
run(m, 0, 5000);
want(h::rd16(m, 0x401000), 1, "1aa38 ref + 64 is outside the band");
vectors += 1;

// ref - 64 is inside it, so four equal corners there still take
// the equal path.
stage(m, 4936, 4936, 4936, 4936, (4936 - 5000 - 4032) & 0xFFFF);
run(m, 0, 5000);
want(h::rd16(m, 0x401000), 1, "1aa38 ref - 64 is inside the band");
vectors += 1;

// A zero corner is exempt from the band test: zeros never send it
// to the general path.
// Two distinct values, 5000 and 0: the zero makes the difference
// the special 4096, which maps to a band index of 31 without a
// table lookup.
// the fourth bit is +$8000, which wraps in the word
let code = ((5000 - 5000 + 64) + (31 * 128) + 8192 + 16384 + 32768) & 0xFFFF;
stage(m, 5000, 0, 5000, 5000, code & 0xFFFF);
run(m, 0, 5000);
want(h::rd16(m, 0x401000), 1, "1aa38 a zero corner is exempt from the band");
vectors += 1;

// ---------------- two distinct values ----------------

// Corners 5000,5000,5010,5010 with a reference of 5000 - above
// 4096 so the quick exit does not take them. The larger is 5010,
// the difference 10, and the $1EC28 table supplies the band index,
// read from ROM rather than assumed.
h::budget(m, 1);
let t10 = h::rd16(m, 0x1EC28 + 10 * 2);
print("1EC28[10] = " + t10);
let c2 = ((5010 - 5000 + 64) + (t10 * 128) + 8192 + 16384) & 0xFFFF;
stage(m, 5000, 5000, 5010, 5010, c2);
run(m, 0, 5000);
want(h::rd16(m, 0x401000), 1, "1aa38 two values build a band code");
vectors += 1;

// The same two values the other way round move which bits are set:
// now corners 0 and 1 hold the larger, so the $1000 and $8000 bits
// replace the $2000 and $4000 ones.
let c3 = ((5010 - 5000 + 64) + (t10 * 128) + 4096 + 32768) & 0xFFFF;
stage(m, 5010, 5010, 5000, 5000, c3);
run(m, 0, 5000);
want(h::rd16(m, 0x401000), 1, "1aa38 the bits follow which corners are larger");
vectors += 1;

// ---------------- the loop ----------------

// Twenty-one groups are always processed. Group 20 starts 160
// bytes in; its first word is overwritten, group 21's is not
// unless the flag says so.
fn stage_all(m) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x100 {
        h::poke8(m, 0x401000 + j, 0);
    }
    // every group's corner 0 is 50, so every group takes the quick
    // exit with a code of 50
    for g in 0..22 {
        h::poke16(m, 0x401000 + g * 8, 50);
    }
    h::poke32(m, 0x400474, 0x400D00);
    h::poke32(m, 0x400D00, 0x400D10);
    h::poke32(m, 0x400D10, 0xFFFFFFFF);
    h::poke16(m, 0x400C00, 0);
    h::poke16(m, 0x400C02, 50);
    h::poke32(m, 0x40065A, 0x400C00);
    h::poke32(m, 0x40065E, 0x400C02);
}

stage_all(m);
h::plant(m, 0x401280, 0x1AA38, "1aa38 loop", 60, [0, 1000, 0x401000]);
want(h::rd16(m, 0x401000 + 0), 1, "1aa38 group 0 is written");
want(h::rd16(m, 0x401000 + 20 * 8), 1, "1aa38 group 20 is written");
want(h::rd16(m, 0x401000 + 21 * 8), 1,
     "1aa38 a clear flag classifies the twenty-second group too");
vectors += 3;

// With the flag non-zero the twenty-second group is not
// classified: its first word is zeroed instead.
stage_all(m);
h::plant(m, 0x401280, 0x1AA38, "1aa38 flag", 60, [1, 1000, 0x401000]);
want(h::rd16(m, 0x401000 + 21 * 8), 0,
     "1aa38 the flag zeroes the twenty-second group instead");
vectors += 1;

// ---------------- the general path's KEY ----------------
//
// THE ONE GENERAL-PATH VECTOR ABOVE PROVES ONLY THE OFFSET. It
// terminates the table at entry 0, so the search stops on its first
// test and the key is never compared against anything - which means
// the bias, the pack and the byte order were all unasserted. Breaking
// the port found seven ways to get them wrong that it passed.
//
// These stage a table of four entries with the key at index 2, so a
// correct search answers 8: $1ABAA tests entry i for the terminator
// while $1ABB2 tests entry i+1 for the key, and both exits report four
// bytes past the entry that stopped the walk.

fn stage_key(m, v0, v1, v2, v3, key) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x100 {
        h::poke8(m, 0x401000 + j, 0);
    }
    h::poke16(m, 0x401000 + 0, v0);
    h::poke16(m, 0x401000 + 2, v1);
    h::poke16(m, 0x401000 + 4, v2);
    h::poke16(m, 0x401000 + 6, v3);
    h::poke32(m, 0x400474, 0x400D00);
    h::poke32(m, 0x400D00, 0x400D10);
    // Four entries: two that are neither the terminator nor the key,
    // the key, then the terminator.
    h::poke32(m, 0x400D10 + 0, 0x11111111);
    h::poke32(m, 0x400D10 + 4, 0x22222222);
    h::poke32(m, 0x400D10 + 8, key);
    h::poke32(m, 0x400D10 + 12, 0xFFFFFFFF);
    // $1ABD4's table: 0 for the all-zero groups, 8 for this one.
    h::poke16(m, 0x400C00, 0);
    h::poke16(m, 0x400C02, 8);
    h::poke32(m, 0x40065A, 0x400C00);
    h::poke32(m, 0x40065E, 0x400C02);
}

// The bias is $80 - ref applied to every NON-ZERO corner, and the pack
// is `(c1 << 8) + c2` over `(c3 << 8) + c0` with both halves computed
// in sixteen bits.
fn keyof(ref, v0, v1, v2, v3) {
    let bias = 0x80 - ref;
    let b0 = if v0 != 0 { v0 + bias } else { 0 };
    let b1 = if v1 != 0 { v1 + bias } else { 0 };
    let b2 = if v2 != 0 { v2 + bias } else { 0 };
    let b3 = if v3 != 0 { v3 + bias } else { 0 };
    let hw = (((b1 * 256) & 0xFFFF) + b2) & 0xFFFF;
    let lw = (((b3 * 256) & 0xFFFF) + b0) & 0xFFFF;
    (hw * 0x10000) + lw
}

// A CORNER ABOVE THE BAND, which is the shortest road to the general
// path, and corner 0 biased to $100 so the low half's add CARRIES into
// the byte above it. An `or` in place of that add answers $8100 where
// the ROM answers $8200, and nothing else here can tell them apart.
for probe in [
    // [c0, c1, c2, c3] with a reference of 5000
    [5128, 5002, 5003, 5001],
    // A ZERO CORNER stays unbiased, which is the other half of $1AB82.
    [5128, 0, 5003, 5001],
    [5128, 5002, 0, 5001],
    [5128, 5002, 5003, 0],
    // Three distinct values inside the band: the pair test refuses and
    // the general path is reached from there instead.
    [5000, 5001, 5002, 5003],
    // A ZERO FIRST CORNER WITH LIVE NEIGHBORS, which is the one input
    // that separates $1AA7A's `beq` from the bound beneath it: the
    // classification runs, where a port testing only the bound would
    // take the quick exit and answer 0. Every other vector here either
    // has all four zero, where both answer 0, or a first corner the
    // bound admits on its own.
    [0, 5002, 5003, 5001],
] {
    let key = keyof(5000, probe[0], probe[1], probe[2], probe[3]);
    stage_key(m, probe[0], probe[1], probe[2], probe[3], key);
    run(m, 0, 5000);
    want(h::rd16(m, 0x401000), 1,
         "1aa38 the general key " + probe[0] + "," + probe[1] + "," +
         probe[2] + "," + probe[3]);
    vectors += 1;
}

// ---------------- which corners make the pair ----------------
//
// THE TEST AT $1AAF8 IS TWO CLAUSES AND THE SEARCH AT $1AAE0 PREFERS
// CORNER 1, and the vectors above agree with a port that drops either
// clause or prefers corner 2. Each row here puts a THIRD value in one
// place, so the pair test must refuse and fall to the general path: a
// port missing that clause classifies it as a pair instead and lands a
// different code.
for probe in [
    // [c0, c1, c2, c3]: corner 2 is the odd one out
    [5000, 5010, 5020, 5010],
    // corner 3 is
    [5000, 5010, 5000, 5020],
    // corner 1 is, which is what tells the SEARCH order apart: taking
    // corner 2 first makes c2 the pair and c3 agrees with c0, so a
    // port that prefers it reads this as two values and not three.
    [5000, 5010, 5020, 5000],
] {
    let key = keyof(5000, probe[0], probe[1], probe[2], probe[3]);
    stage_key(m, probe[0], probe[1], probe[2], probe[3], key);
    run(m, 0, 5000);
    want(h::rd16(m, 0x401000), 1,
         "1aa38 three values at " + probe[0] + "," + probe[1] + "," +
         probe[2] + "," + probe[3] + " take the general path");
    vectors += 1;
}

// CORNER 0 EQUAL TO 1 AND 2 BUT NOT 3 is a PAIR and not four equal.
// An equality test that stops after corner 2 reads it as all four.
h::budget(m, 1);
let t10b = h::rd16(m, 0x1EC28 + 10 * 2);
let cpair = ((5010 - 5000 + 64) + (t10b * 128) + 16384) & 0xFFFF;
stage(m, 5000, 5000, 5000, 5010, cpair);
run(m, 0, 5000);
want(h::rd16(m, 0x401000), 1,
     "1aa38 corner 3 alone differing is a pair, not four equal");
vectors += 1;

// THE CORNER BITS ARE INDEPENDENT, not a chain: the larger here is
// both corner 1 and corner 2, so $1AB5E and $1AB66 both fire and the
// code carries $1000 AND $2000.
let cboth = ((5010 - 5000 + 64) + (t10b * 128) + 4096 + 8192) & 0xFFFF;
stage(m, 5000, 5010, 5010, 5000, cboth);
run(m, 0, 5000);
want(h::rd16(m, 0x401000), 1,
     "1aa38 a larger in two corners sets both bits");
vectors += 1;

// ---------------- the difference's two refusals ----------------
//
// $1AB3A REFUSES ABOVE $60 and $1AB4C refuses a negative table entry,
// and both land on the general path. The band is 64 either side, so a
// pair inside it can differ by as much as 127 and reach the first
// refusal with both corners legal.
{
    let probe = [4936, 5033, 4936, 4936];
    let key = keyof(5000, probe[0], probe[1], probe[2], probe[3]);
    stage_key(m, probe[0], probe[1], probe[2], probe[3], key);
    run(m, 0, 5000);
    want(h::rd16(m, 0x401000), 1,
         "1aa38 a difference of 97 is past the table and takes the general path");
    vectors += 1;
}

// A DIFFERENCE THE TABLE ITSELF REFUSES, found by reading it rather
// than assumed: the first index in [1, $60] whose word is negative.
h::budget(m, 1);
let neg = -1;
for d in 1..0x61 {
    if neg < 0 {
        let w = h::rd16(m, 0x1EC28 + d * 2);
        if w >= 0x8000 {
            neg = d;
        }
    }
}
if neg < 0 {
    throw "1aa38: sis_difftab has no negative entry in [1, $60], so the " +
        "refusal at $1AB4C cannot be reached - check the table";
}
print("1EC28 first negative entry is at a difference of " + neg);
{
    let probe = [4936, 4936 + neg, 4936, 4936];
    let key = keyof(5000, probe[0], probe[1], probe[2], probe[3]);
    stage_key(m, probe[0], probe[1], probe[2], probe[3], key);
    run(m, 0, 5000);
    want(h::rd16(m, 0x401000), 1,
         "1aa38 a difference the table refuses takes the general path");
    vectors += 1;
}

// ---------------- the flag is a WORD ----------------
//
// $1AA58 is `tst.w (0x32,SP)`, the long's LOW HALF. A long of $10000
// is non-zero and its low word is not, so a port testing the whole
// long drops the twenty-second group where the ROM keeps it.
stage_all(m);
h::plant(m, 0x401280, 0x1AA38, "1aa38 flag high half", 60,
         [0x10000, 1000, 0x401000]);
want(h::rd16(m, 0x401000 + 21 * 8), 1,
     "1aa38 only the flag's low word is tested");
vectors += 1;

// AND IT RETURNS, rather than zeroing and carrying on. The other three
// corners are non-zero here, so a port that falls through classifies a
// group whose first corner it has just cleared and writes something
// else over the zero; with them zero the fall-through reaches the
// all-zero path and writes a zero of its own, which is why the vector
// above this one could not see it.
{
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x100 {
        h::poke8(m, 0x401000 + j, 0);
    }
    for g in 0..22 {
        h::poke16(m, 0x401000 + g * 8, 50);
    }
    h::poke16(m, 0x401000 + 21 * 8 + 2, 7);
    h::poke16(m, 0x401000 + 21 * 8 + 4, 7);
    h::poke16(m, 0x401000 + 21 * 8 + 6, 7);
    h::poke32(m, 0x400474, 0x400D00);
    h::poke32(m, 0x400D00, 0x400D10);
    h::poke32(m, 0x400D10, 0xFFFFFFFF);
    h::poke16(m, 0x400C00, 0);
    h::poke16(m, 0x400C02, 50);
    h::poke32(m, 0x40065A, 0x400C00);
    h::poke32(m, 0x40065E, 0x400C02);
    h::plant(m, 0x401280, 0x1AA38, "1aa38 flag returns", 60,
             [1, 1000, 0x401000]);
    want(h::rd16(m, 0x401000 + 21 * 8), 0,
         "1aa38 the flag zeroes the group and RETURNS");
    vectors += 1;
}

print("diff_1aa38 ok: " + vectors + " vectors");
