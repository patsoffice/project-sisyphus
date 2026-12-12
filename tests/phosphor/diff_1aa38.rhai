// diff_1aa38.rhai - ROM-vs-C differential for $1AA38, the terrain
// tile classifier.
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

print("diff_1aa38 ok: " + vectors + " vectors");
