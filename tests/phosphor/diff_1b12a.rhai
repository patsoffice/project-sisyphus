// diff_1b12a.rhai - ROM-vs-C differential for the $1B12A extent
// writer, ported as sis_extents. Stages a record's type and
// index, calls the entry, then asserts the six extent words it
// writes back. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1b12a.rhai \
//     --machine marblemadness <roms>
//
// The record is type at +0, index at +1, then six words: the
// three minima at +2, +4, +6 and the three maxima at +8, +10,
// +$0C, each maximum being its minimum plus a per-type size.
//
// Scope: the four arms that need no record chain. The entry is a
// fifteen-arm type dispatch, and most arms walk a pointer out of
// a type table into a record and then through its +$1C, +$3A,
// +$3E or +$58 link to a box. Those stay covered by
// test_olist.c, test_extents.c and diff_caba.rhai, which drive
// them through the callers that build those chains.
//
// What is here is the part a fixture can state exactly:
//
// - type 0 is the empty box, all six words $7FFF, with no table
//   read at all
// - type $2C zeroes all six
// - types 1 and 2 read a record pointer from the live tables at
//   $1EFF6 and $1EFFE, then take its +$0C, +$10 and +$14 words
//   with the offsets -3, -3 and +1 and a size of 6 on each axis
//
// The two tables are read live, and the records they name sit in
// work RAM, so the fixture stages those records rather than
// inventing addresses.

import "mach" as h;

const REC = 0x400900;
const EFF6 = 0x1EFF6;
const EFFE = 0x1EFFE;

fn stage(m, ty, idx) {
    for i in 0..16 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900, ty);
    h::poke8(m, 0x400900 + 1, idx);
    // A sentinel in every word, so an arm that writes nothing is
    // not mistaken for one that writes zeros.
    for i in 0..6 {
        h::poke16(m, 0x400900 + 2 + i * 2, 0x5A5A);
    }
}

fn want6(m, label, w) {
    for i in 0..6 {
        let got = h::rd16(m, 0x400900 + 2 + i * 2);
        if got != w[i] {
            throw label + ": word " + i + " want " + w[i] + " got " + got;
        }
    }
}

fn check(m, label, ty, idx, w) {
    stage(m, ty, idx);
    h::plant(m, 0x401280, 0x1B12A, label, 60, [0x400900]);
    want6(m, label, w);
    if m.read(0, 0x400900) != ty || m.read(0, 0x400900 + 1) != idx {
        throw label + ": the entry rewrote its own type or index";
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1B12A is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// E0: the empty box. No table is touched.
check(m, "1b12a-type0", 0, 0, [0x7FFF, 0x7FFF, 0x7FFF, 0x7FFF, 0x7FFF, 0x7FFF]);
check(m, "1b12a-type0-idx", 0, 5, [0x7FFF, 0x7FFF, 0x7FFF, 0x7FFF, 0x7FFF, 0x7FFF]);

// E1: type $2C zeroes everything.
check(m, "1b12a-type2c", 0x2C, 0, [0, 0, 0, 0, 0, 0]);
check(m, "1b12a-type2c-idx", 0x2C, 3, [0, 0, 0, 0, 0, 0]);

// E2 and E3: the marble and player tables. Stage the record the
// live table names, then assert the offsets and the size of 6.
fn slot_case(m, label, ty, tab, idx, x, y, z) {
    let rec = h::rd32(m, tab + idx * 4);
    h::poke16(m, rec + 0x0C, x);
    h::poke16(m, rec + 0x10, y);
    h::poke16(m, rec + 0x14, z);
    stage(m, ty, idx);
    h::plant(m, 0x401280, 0x1B12A, label, 60, [0x400900]);
    let mn = [(x - 3) & 0xFFFF, (y - 3) & 0xFFFF, (z + 1) & 0xFFFF];
    want6(m, label, [mn[0], mn[1], mn[2],
                     (mn[0] + 6) & 0xFFFF, (mn[1] + 6) & 0xFFFF,
                     (mn[2] + 6) & 0xFFFF]);
}

slot_case(m, "1b12a-type1", 1, 0x1EFF6, 0, 0x100, 0x200, 0x300);
slot_case(m, "1b12a-type1-idx", 1, 0x1EFF6, 1, 0x40, 0x50, 0x60);
slot_case(m, "1b12a-type2", 2, 0x1EFFE, 0, 0x100, 0x200, 0x300);
slot_case(m, "1b12a-type2-idx", 2, 0x1EFFE, 1, 0x40, 0x50, 0x60);

// E4: the offsets wrap in a word, so a minimum near zero goes
// negative rather than clamping.
slot_case(m, "1b12a-wrap", 1, 0x1EFF6, 0, 0, 1, 0xFFFF);

// E5: and near the top of the word.
slot_case(m, "1b12a-high", 1, 0x1EFF6, 0, 0x7FFF, 0x8000, 0x7FFE);

print("1b12a ok: the four chainless arms, 11 vectors");
