// diff_1937c.rhai - ROM-vs-C differential for the $1937C blocked
// test, ported as sis_mini_blocked. Stages a scratch record and
// the nine mini records, calls the entry, then asserts D0. Throws
// on mismatch.
//
// THE NINE ARE TYPES 7, 8 AND 9, level 5's creatures, at $401890
// on a $28 stride. This file called them acid records, which was a
// misreading: the acid pools are a different array and $193D8
// never touches them.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1937c.rhai \
//     --machine marblemadness <roms>
//
// The entry is an OR of two tests over the same point, which it
// takes from the slot's +0x0C and +0x10 as WORDS, not from the
// position longs: $193D8 looks for a nearby creature, and if
// that answers 0 it falls through to $19460's wall test.
// Either answering non-zero gives 1.
//
// Both halves have their own differentials, diff_193d8.rhai and
// diff_19460.rhai, so this pins the combination: the
// short-circuit, the fall-through, and that both must answer 0
// for the result to be 0.
//
// The in-grid window for the map test is narrow, so the
// fall-through cases below use points inside it: x in $2C8 to
// $347 and y in $2D0 to $34F. Outside it the map counts the
// point as solid, which C4 uses.

import "mach" as h;

const SLOT = 0x400900;
const MINIRECS = 0x401890;

// Clear the nine stride-$28 mini records, then optionally make
// record `k` a live non-mode-2 record sitting on the point.
fn stage(m, k, px, py) {
    for i in 0..9 {
        let rec = 0x401890 + i * 0x28;
        for j in 0..0x28 {
            h::poke8(m, rec + j, 0);
        }
        if i == k {
            h::poke8(m, rec + 0x18, 1);
            h::poke8(m, rec + 0x1A, 0);
            h::poke16(m, rec + 0x0C, px);
            h::poke16(m, rec + 0x10, py);
        }
    }
    for i in 0..0x40 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke16(m, 0x400900 + 0x0C, px);
    h::poke16(m, 0x400900 + 0x10, py);
}

// The solid-map answer for a point, from the live table.
fn solid(m, x, y) {
    let col = (((x >> 3) & 0xFF) + 0xA7) & 0xFF;
    let row = (((y >> 3) & 0xFF) - 0x5A) & 0xFF;
    if col > 0x0F || row > 0x0F {
        return 1;
    }
    if (h::rd16(m, m.address(0, "sis_maze") + row * 2) & (1 << col)) != 0 {
        return 1;
    }
    0
}

fn check(m, label, k, x, y, want) {
    stage(m, k, x, y);
    let got = h::plant(m, 0x401280, 0x1937C, label, 60, [0x400900]);
    if got != want {
        throw label + ": want " + want + " got " + got;
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. See the note in
// diff_19460.rhai for why: the set --machine loads is Atari's own,
// so without this the whole file answers for the ROM.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// C0: a live record on the point short-circuits to 1, whatever
// the map says.
check(m, "1937c-record", 0, 0x2C8, 0x2D0, 1);
check(m, "1937c-record8", 8, 0x2C8, 0x2D0, 1);

// C1 and C2: no record, so the map decides. Sweep the grid and
// take the answer from the live table either way.
let open = 0;
let shut = 0;
for cy in 0..16 {
    for cx in 0..16 {
        let x = 0x2C8 + cx * 8;
        let y = 0x2D0 + cy * 8;
        let w = solid(m, x, y);
        check(m, "1937c-map", -1, x, y, w);
        if w == 0 { open += 1; } else { shut += 1; }
    }
}

// C3: with no record and an open cell the answer is 0, which is
// the only way to get 0 at all.
if open == 0 {
    throw "the fixture never reached an open cell, so 0 is unproven";
}

// C4: a point outside the grid is solid, so 1 even with no
// record.
check(m, "1937c-offgrid", -1, 0, 0, 1);
check(m, "1937c-offgrid2", -1, 0x2C0, 0x2D0, 1);

print("1937c ok: short-circuit, 256 map cells (" + open +
      " open), off-grid");
