// diff_1924e.rhai - ROM-vs-C differential for the $1924E snatch
// scan, ported as sis_snatch. Stages the level word, the marble
// position and the nine t789 records - NOT acid records, which is
// what this line used to call them; they share a diff script with
// diff_1937c.rhai, not a type - calls the entry, then
// asserts the snatched record and the slot. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1924e.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of five registers, so the slot pointer is
// at SP+$18.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: the level cell is $400394, the record table is
// $401890 ($1926C) at stride $28 for nine records - the same
// acid table diff_1937c.rhai stages - and the marble position
// is the word pair at $400690 and $400692, which are disp+$26
// and disp+$28 off $40066A, so the port's offsets agree.
//
// PORT BUG THIS SCRIPT PINS, fixed in src/slots.c: $19258
// compares the $400394 WORD against 4. The port read
// mem[t->lvl] as a byte, which on the real layout is the word's
// high half and so 0 at level 4 - the gate would have been
// permanently shut on the board. Fourth sighting of this bug;
// see diff_19d94.rhai and diff_14e92.rhai.
//
// What the entry does. On level 4 with a slot whose +$1B is 1,
// walk nine records, skipping any whose +$18 is 0 or whose +$1A
// is already 2. The catch radius is 5 when the record's +$25 is
// 7 and 4 otherwise, and the test is |px - rec+$0C| < radius and
// |py - rec+$10| < radius. A hit parks the record, sets its +$1A
// to 2, plants a sequence pointer and sound by +$25, adds 3 to
// the slot's +$6A, awards and accumulates 500 into +$BC - and
// then CARRIES ON. This comment used to say "RETURNS - one snatch
// per call" and that was wrong: $19364's stack adjust falls
// through to the loop advance at $19368, so every record in reach
// is taken in one call, each adding its own 3 and 500. ($14E92
// does stop at its first catch, which is where the belief came
// from; the two scans genuinely differ.)
//
// Scope. +$1C is asserted only for a +$25 of 9 or 7, where the
// $192F8 branch writes it. $194BA, called just before at
// $192F2, writes that cell too, so the third case is
// diff_194ba.rhai's subject. The award push and the facing
// update likewise have their own differentials; this script
// asserts the record's +$1A and velocity pair, the sequence
// pointer where the branch owns it, and the slot's +$6A and
// +$BC.
//
// Verified faithful, not a bug: $192A2 takes the absolute value
// with a 32-bit neg.l on a ZERO-EXTENDED word, where the port
// negates in 16 bits. $192AE then keeps only the low word, so
// the high half the two spellings disagree about is discarded
// and they are the same number. And $192D4 is bls, an UNSIGNED
// branch, which matches the port's uint16_t compare - a signed
// compare here would have differed at an absolute value of
// exactly $8000.

import "mach" as h;

const LVL = 0x400394;
const REC = 0x401890;
const PX = 0x400690;
const PY = 0x400692;
const SLOT = 0x400900;
const ACC = 0x40039C;
const STRIDE = 0x28;

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

fn wabs(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return (0x10000 - w) & 0xFFFF; }
    w
}

// recs: entries of [r18, r1a, rx, ry, r25].
fn stage(m, lvl, s1b, recs, px, py) {
    h::budget(m, 5);
    h::poke16(m, 0x400394, lvl);
    h::poke16(m, 0x400690, px);
    h::poke16(m, 0x400692, py);
    h::poke8(m, 0x40039C, 0);
    for i in 0..9 {
        let at = 0x401890 + i * 0x28;
        for j in 0..0x28 {
            h::poke8(m, at + j, 0);
        }
        if i < recs.len() {
            h::poke8(m, at + 0x18, recs[i][0]);
            h::poke8(m, at + 0x1A, recs[i][1]);
            h::poke16(m, at + 0x0C, recs[i][2]);
            h::poke16(m, at + 0x10, recs[i][3]);
            h::poke8(m, at + 0x25, recs[i][4]);
        }
        h::poke32(m, at, 0x5A5A5A5A);
        h::poke32(m, at + 4, 0x5A5A5A5A);
        h::poke32(m, at + 0x1C, 0x5A5A5A5A);
    }
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1B, s1b);
    h::poke16(m, 0x400900 + 0x6A, 0x20);
    h::poke32(m, 0x400900 + 0xBC, 0);
    h::arm_trap(m);
}

// Every record that snatches, in walk order.
fn model(lvl, s1b, recs, px, py) {
    let out = [];
    if (lvl & 0xFFFF) != 4 || (s1b & 0xFF) != 1 {
        return out;
    }
    for i in 0..9 {
        if i >= recs.len() { continue; }
        let r = recs[i];
        if (r[0] & 0xFF) == 0 || (r[1] & 0xFF) == 2 { continue; }
        let c = if (r[4] & 0xFF) == 7 { 5 } else { 4 };
        let ux = wabs(s16(px) - s16(r[2]));
        let uy = wabs(s16(py) - s16(r[3]));
        if ux >= c || uy >= c { continue; }
        out.push(i);
    }
    out
}

fn check(m, label, lvl, s1b, recs, px, py) {
    let want = model(lvl, s1b, recs, px, py);
    stage(m, lvl, s1b, recs, px, py);
    h::plant(m, 0x401280, 0x1924E, label, 6, [0x400900]);

    for i in 0..9 {
        let at = 0x401890 + i * 0x28;
        if want.contains(i) {
            if m.read(0, at + 0x1A) != 2 {
                throw label + ": record " + i + " +$1A want 2 got " +
                    m.read(0, at + 0x1A);
            }
            if h::rd32(m, at) != 0 || h::rd32(m, at + 4) != 0 {
                throw label + ": record " + i + " was not parked";
            }
            // +$1C is asserted only where the $192F8 branch
            // writes it. The $194BA call at $192F2 runs first
            // and writes that cell too, so the "neither 9 nor 7"
            // case belongs to diff_194ba.rhai, not here - the
            // board shows it leaving $21EFE there, which is the
            // same value the 9 branch would have written.
            let k = recs[i][4] & 0xFF;
            if k == 9 && h::rd32(m, at + 0x1C) != m.address(0, "sis_mini_anim9") {
                throw label + ": record " + i + " +$1C want $21EFE " +
                    "got " + h::rd32(m, at + 0x1C);
            }
            if k == 7 && h::rd32(m, at + 0x1C) != m.address(0, "sis_squash_anim7") {
                throw label + ": record " + i + " +$1C want $21F7A " +
                    "got " + h::rd32(m, at + 0x1C);
            }
        } else if h::rd32(m, at) != 0x5A5A5A5A ||
            h::rd32(m, at + 4) != 0x5A5A5A5A {
            throw label + ": record " + i + " was parked and " +
                "should not have been";
        }
    }
    // Each snatch adds its own 3 and its own 500, so the totals
    // count the hits and would be wrong if the scan stopped.
    let g6a = h::rd16(m, 0x400900 + 0x6A);
    let w6a = (0x20 + 3 * want.len()) & 0xFFFF;
    if g6a != w6a {
        throw label + ": slot +$6A want " + w6a + " got " + g6a +
            " after " + want.len() + " snatches";
    }
    let wbc = 500 * want.len();
    if h::rd32(m, 0x400900 + 0xBC) != wbc {
        throw label + ": +$BC want " + wbc + " got " +
            h::rd32(m, 0x400900 + 0xBC);
    }
    want
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1924E is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE LISTS THESE CASES NAME ARE CARRIED, so their addresses come
// from the ELF and not from Atari's ROM.
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// S0: THE LEVEL GATE. Only a word of 4 opens it; a word of
// $0400 - the byte 4 in the HIGH half, which is what a byte read
// of $400394 would have seen - must not.
let live = [[1, 0, 0x100, 0x100, 0]];
let r = check(m, "1924e-lvl4", 4, 1, live, 0x100, 0x100);
if r.len() != 1 || r[0] != 0 {
    throw "level 4 did not snatch the record on the marble";
}
let vectors = 1;
for lvl in [0, 1, 2, 3, 5, 0x0400, 0x0104, 0xFFFF] {
    if !check(m, "1924e-lvl" + lvl, lvl, 1, live, 0x100, 0x100).is_empty() {
        throw "level word " + lvl + " opened the gate";
    }
    vectors += 1;
}

// S1: the slot's +$1B must be exactly 1.
for b in [0, 2, 3, 0xFF] {
    if !check(m, "1924e-cls" + b, 4, b, live, 0x100, 0x100).is_empty() {
        throw "a +$1B of " + b + " opened the gate";
    }
    vectors += 1;
}

// S2: the two skip reasons. Note a +$1A of 1 does NOT skip -
// only 2 does.
if !check(m, "1924e-dead", 4, 1, [[0, 0, 0x100, 0x100, 0]],
          0x100, 0x100).is_empty() {
    throw "a +$18 of 0 was snatched";
}
if !check(m, "1924e-taken", 4, 1, [[1, 2, 0x100, 0x100, 0]],
          0x100, 0x100).is_empty() {
    throw "a +$1A of 2 was snatched";
}
if check(m, "1924e-mode1", 4, 1, [[1, 1, 0x100, 0x100, 0]],
          0x100, 0x100).len() != 1 {
    throw "a +$1A of 1 was skipped, but only 2 should skip";
}
vectors += 3;

// S3: the radius is 4 normally and 5 when +$25 is 7, and the
// compare is strict, so a gap equal to the radius misses.
for probe in [[0, 3, true], [0, 4, false], [0, 5, false],
              [7, 4, true], [7, 5, false], [7, 3, true],
              [9, 3, true], [9, 4, false]] {
    let rec = [[1, 0, 0x100, 0x100, probe[0]]];
    let hit = !check(m, "1924e-r" + probe[0] + "d" + probe[1], 4, 1,
                     rec, 0x100 + probe[1], 0x100).is_empty();
    if hit != probe[2] {
        throw "+$25 " + probe[0] + " at gap " + probe[1] +
            " answered " + hit;
    }
    vectors += 1;
}
// The same on the y axis and on the negative side.
for probe in [[0, -3, true], [0, -4, false], [7, -4, true],
              [7, -5, false]] {
    let rec = [[1, 0, 0x100, 0x100, probe[0]]];
    check(m, "1924e-y" + probe[0] + "d" + probe[1], 4, 1, rec,
          0x100, 0x100 + probe[1]);
    vectors += 1;
}

// S4: the sequence pointer and sound branch by +$25 - 9 plants
// $21EFE, 7 plants $21F7A, anything else plants nothing.
for k in [0, 1, 7, 8, 9, 0x0A, 0xFF] {
    if check(m, "1924e-seq" + k, 4, 1, [[1, 0, 0x100, 0x100, k]],
              0x100, 0x100).len() != 1 {
        throw "+$25 of " + k + " did not snatch";
    }
    vectors += 1;
}

// S5: ALL NINE SNATCH. Nine records on the marble must all be
// parked in one call, with +$6A up by 27 and +$BC at 4500. This
// is the second bug.
let nine = [];
for i in 0..9 {
    nine.push([1, 0, 0x100, 0x100, 0]);
}
let all = check(m, "1924e-all", 4, 1, nine, 0x100, 0x100);
if all.len() != 9 {
    throw "only " + all.len() +
        " of nine records on the marble snatched, so the scan " +
        "stops early";
}
// Dead, taken and out-of-range records are stepped over and the
// walk still reaches the last one.
let mixed = [[0, 0, 0x100, 0x100, 0], [1, 2, 0x100, 0x100, 0],
             [1, 0, 0x900, 0x900, 0], [1, 0, 0x100, 0x100, 7]];
let mr = check(m, "1924e-mixed", 4, 1, mixed, 0x100, 0x100);
if mr.len() != 1 || mr[0] != 3 {
    throw "the walk did not reach record 3 alone, got " + mr;
}
vectors += 2;

// S6: negative positions, through the signed subtract and the
// word absolute.
check(m, "1924e-neg", 4, 1, [[1, 0, 0xFF00, 0xFF00, 0]],
      0xFF00, 0xFF00);
check(m, "1924e-negmiss", 4, 1, [[1, 0, 0xFF00, 0xFF00, 0]],
      0x100, 0x100);
check(m, "1924e-zero", 4, 1, [[1, 0, 0, 0, 0]], 0, 0);
vectors += 3;

print("1924e ok: " + vectors +
      " vectors, word level gate and all nine records scanned");
