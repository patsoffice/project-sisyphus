// diff_19d94.rhai - ROM-vs-C differential for the $19D94 catch
// test, ported as sis_bird_catch. Stages the level word, the ten
// bird records and the marble position, calls the entry, then
// asserts every record and the slot. Throws on mismatch.
//
// THE RECORDS ARE BIRDS AND WERE CALLED HOLES HERE. $4019F8 is
// sis_birdrec in recmap.h, ten records of $38 taken from Atari's
// own type table, and the four fields this entry writes are the
// four a bird SPAWN writes: $19B3A, $19B36 and $19B3E set +$1B,
// +$24 and +$25, and $19B44 puts a frame in +$1C exactly as
// $19DF6 does here. Nothing in the ROM calls them holes; that
// name was this port's, as `foe` and `ghost` were, and the
// vectors below keep their h-prefix only because renaming them
// would change no check.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_19d94.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of five registers, so the slot pointer is
// at SP+$18.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: the record table is $4019F8 ($19DA8) at stride $38
// for exactly ten records, the level cell is $400394 and the
// marble position is the word pair at $400690 and $400692 -
// which are disp+$26 and disp+$28 off $40066A, so the port's
// offsets agree. The ten records run from $4019F8 to $401C28,
// ending exactly where the extent table diff_1c676.rhai stages
// begins.
//
// What the entry does. If the level is 4, walk ten records. Skip
// one whose +$18 is zero or whose +$1A is already non-zero.
// Otherwise test the marble position against the record's box -
// x from +$0C less 6 up to but not including +$0C plus 6, y from
// +$10 less 4 up to but not including +$10 plus 8, all signed
// word compares - and on a hit write +$1A of 2, +$1C of $22546,
// +$25 of 4 and +$24 of 0, set the slot's +$1A to $0B and +$57
// to $66, and call $158AC with sound $3E.
//
// TWO PORT BUGS THIS SCRIPT PINS. Both were found in the port
// this replaced, which lived in src/slots.c:
//
//   H1  $19D9E compares the $400394 WORD against 4. The port
//       read mem[lvl] as a byte. On the real layout that byte is
//       the HIGH half of a big-endian word, which is 0 for level
//       4, so the gate would have been shut on the board and the
//       the catch would never have triggered at all. The same
//       mistake was already found and fixed once in
//       sis_diesound, which carries a comment about it.
//
//   H2  The trigger does NOT end the scan. $19E2C falls through
//       to $19E2E, the loop advance, so every one of the ten
//       records is tested and ALL the ones containing the point
//       fire in a single call. The port returned after the
//       first. H4 stages three overlapping boxes and requires
//       all three to fire.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");
// THE LISTS THESE CASES NAME ARE CARRIED, so their addresses come
// from the ELF and not from Atari's ROM.
m.load_elf("build/rom3.elf");

const LVL = 0x400394;
const REC = 0x4019F8;
const PX = 0x400690;
const PY = 0x400692;
const SLOT = 0x400900;
const STRIDE = 0x38;

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

// recs is a list of [r18, r1a, x0, y0]; shorter than ten means
// the rest are staged dead.
fn stage(m, lvl, recs, px, py) {
    h::budget(m, 5);
    h::poke16(m, 0x400394, lvl);
    for i in 0..10 {
        let at = 0x4019F8 + i * 0x38;
        for j in 0..0x38 {
            h::poke8(m, at + j, 0);
        }
        if i < recs.len() {
            h::poke8(m, at + 0x18, recs[i][0]);
            h::poke8(m, at + 0x1A, recs[i][1]);
            h::poke16(m, at + 0x0C, recs[i][2]);
            h::poke16(m, at + 0x10, recs[i][3]);
        }
        // Sentinels on the four cells a trigger writes.
        h::poke32(m, at + 0x1C, 0x5A5A5A5A);
        h::poke8(m, at + 0x24, 0x5A);
        h::poke8(m, at + 0x25, 0x5A);
    }
    h::poke16(m, 0x400690, px);
    h::poke16(m, 0x400692, py);
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1A, 0x5A);
    h::poke8(m, 0x400900 + 0x57, 0x5A);
    h::arm_trap(m);
}

// Which records should fire. The level gate is a WORD compare
// and there is no early exit, so this is every record in the box.
fn model(m, lvl, recs, px, py) {
    let fire = [];
    if (lvl & 0xFFFF) != 4 {
        return fire;
    }
    for i in 0..10 {
        if i >= recs.len() { continue; }
        let r = recs[i];
        if (r[0] & 0xFF) == 0 || (r[1] & 0xFF) != 0 { continue; }
        let x0 = s16(r[2]);
        let y0 = s16(r[3]);
        if x0 - 6 <= s16(px) && s16(px) < x0 + 6 &&
            y0 - 4 <= s16(py) && s16(py) < y0 + 8 {
            fire.push(i);
        }
    }
    fire
}

fn check(m, label, lvl, recs, px, py) {
    let want = model(m, lvl, recs, px, py);
    stage(m, lvl, recs, px, py);
    h::plant(m, 0x401280, 0x19D94, label, 6, [0x400900]);

    for i in 0..10 {
        let at = 0x4019F8 + i * 0x38;
        let hit = want.contains(i);
        let r1a = m.read(0, at + 0x1A);
        if hit {
            if r1a != 2 {
                throw label + ": record " + i + " +$1A want 2 got " +
                    r1a;
            }
            if h::rd32(m, at + 0x1C) != m.address(0, "sis_bird_catch_anim") {
                throw label + ": record " + i + " +$1C want $22546 " +
                    "got " + h::rd32(m, at + 0x1C);
            }
            if m.read(0, at + 0x25) != 4 || m.read(0, at + 0x24) != 0 {
                throw label + ": record " + i + " +$24/+$25 came " +
                    "back " + m.read(0, at + 0x24) + "/" +
                    m.read(0, at + 0x25);
            }
        } else {
            if h::rd32(m, at + 0x1C) != 0x5A5A5A5A ||
                m.read(0, at + 0x24) != 0x5A ||
                m.read(0, at + 0x25) != 0x5A {
                throw label + ": record " + i + " fired and should " +
                    "not have";
            }
        }
    }
    let m1a = m.read(0, 0x400900 + 0x1A);
    let m57 = m.read(0, 0x400900 + 0x57);
    if want.is_empty() {
        if m1a != 0x5A || m57 != 0x5A {
            throw label + ": the slot was written with no trigger";
        }
    } else if m1a != 0x0B || m57 != 0x66 {
        throw label + ": slot +$1A/+$57 want $0B/$66 got " + m1a +
            "/" + m57;
    }
    want
}

h::arm_trap(m);

// H0: the level gate is a WORD compare against 4. A word of 4
// fires; a word of $0400 - which is the byte 4 sitting in the
// HIGH half, exactly what a byte read of $400394 would see - does
// not. That pair is the whole bug.
let live = [[1, 0, 0x100, 0x100]];
let r = check(m, "19d94-lvl4", 4, live, 0x100, 0x100);
if r.len() != 1 {
    throw "level 4 did not fire the record in the box";
}
r = check(m, "19d94-lvl0400", 0x0400, live, 0x100, 0x100);
if !r.is_empty() {
    throw "a level word of $0400 fired, so the gate is a byte";
}
r = check(m, "19d94-lvl0004hi", 0x0004, live, 0x100, 0x100);
if r.len() != 1 {
    throw "a level word of $0004 did not fire";
}
for lvl in [0, 1, 2, 3, 5, 0x104, 0xFFFF] {
    let s = check(m, "19d94-lvl" + lvl, lvl, live, 0x100, 0x100);
    if !s.is_empty() {
        throw "level word " + lvl + " passed the gate";
    }
}

// H1: the two skip reasons, one at a time.
let vectors = 10;
r = check(m, "19d94-dead", 4, [[0, 0, 0x100, 0x100]], 0x100, 0x100);
if !r.is_empty() { throw "a +$18 of 0 still fired"; }
r = check(m, "19d94-taken", 4, [[1, 2, 0x100, 0x100]], 0x100, 0x100);
if !r.is_empty() { throw "a +$1A of 2 still fired"; }
vectors += 2;

// H2: the box edges, which are asymmetric - 6 back and 6 on in
// x, 4 back and 8 on in y - and all four compares are signed.
for probe in [[0x100 - 6, 0x100, true], [0x100 - 7, 0x100, false],
              [0x100 + 5, 0x100, true], [0x100 + 6, 0x100, false],
              [0x100, 0x100 - 4, true], [0x100, 0x100 - 5, false],
              [0x100, 0x100 + 7, true], [0x100, 0x100 + 8, false]] {
    let s = check(m, "19d94-edge" + probe[0] + "x" + probe[1], 4,
                  live, probe[0], probe[1]);
    if probe[2] && s.is_empty() {
        throw "the point " + probe[0] + "," + probe[1] +
            " should be inside the box";
    }
    if !probe[2] && !s.is_empty() {
        throw "the point " + probe[0] + "," + probe[1] +
            " should be outside the box";
    }
    vectors += 1;
}

// H3: a negative box and a negative position, through the signed
// compares.
check(m, "19d94-negbox", 4, [[1, 0, 0xFF00, 0xFF00]], 0xFF00, 0xFF00);
check(m, "19d94-negmiss", 4, [[1, 0, 0xFF00, 0xFF00]], 0x100, 0x100);
check(m, "19d94-zero", 4, [[1, 0, 0, 0]], 0, 0);
vectors += 3;

// H4: THE SCAN DOES NOT STOP. Three overlapping boxes all
// containing the point must ALL fire in one call, which is the
// second bug.
r = check(m, "19d94-multi", 4,
          [[1, 0, 0x100, 0x100], [1, 0, 0x102, 0x101],
           [1, 0, 0x0FE, 0x0FF]],
          0x100, 0x100);
if r.len() != 3 {
    throw "only " + r.len() +
        " of three overlapping boxes fired, so the scan stops " +
        "early";
}
// The same three with the middle one already taken, so the walk
// has to step over it and still reach the third.
r = check(m, "19d94-multiskip", 4,
          [[1, 0, 0x100, 0x100], [1, 2, 0x102, 0x101],
           [1, 0, 0x0FE, 0x0FF]],
          0x100, 0x100);
if r.len() != 2 {
    throw "the walk did not step over a taken record, fired " +
        r.len();
}
vectors += 2;

// H5: all ten records live and overlapping, so the walk's length
// is pinned at exactly ten.
let ten = [];
for i in 0..10 {
    ten.push([1, 0, 0x100 + i - 5, 0x100]);
}
r = check(m, "19d94-ten", 4, ten, 0x100, 0x100);
if r.len() < 8 {
    throw "only " + r.len() + " of ten overlapping boxes fired";
}
vectors += 1;

// H6: A BIRD AT STATUS 2 STILL CATCHES. $19DAC is `tst.b`, not
// `cmpi.b #1` as $19A66 and $19AD6 are on the same field, so
// every status but zero is a bird that can act. Every record
// staged above is live at exactly 1, where the two readings
// agree, and a port testing for 1 passed all 26: MEASURED.
//
// Statuses 2 and $FF both fire here, and the dead record
// between them does not, which keeps the zero test honest too.
r = check(m, "19d94-status", 4,
          [[2, 0, 0x100, 0x100], [0, 0, 0x100, 0x100],
           [0xFF, 0, 0x100, 0x100]],
          0x100, 0x100);
if r.len() != 2 {
    throw "want records 0 and 2 to fire, got " + r.len();
}
if r[0] != 0 || r[1] != 2 {
    throw "want the dead record skipped, fired " + r[0] + " and " +
        r[1];
}
vectors += 1;

print("19d94 ok: " + vectors +
      " vectors, word level gate and the full ten-record scan");
