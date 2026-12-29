// diff_12186.rhai - board differential for $12186, the strided
// video clear the master machine's state 3 runs.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12186.rhai \
//     --machine marblemadness <roms>
//
// Eight instructions, two nested DBF loops, no arguments:
//
//   $12186  lea $A00006,a0
//   $1218C  move.w #$3F,d1      outer counter
//   $12190  move.w #$11,d0      inner counter - INSIDE the outer
//                               loop, because $121A0's dbf comes
//                               back here and not to $12194
//   $12194  clr.l (a0)+
//   $12196  dbf d0,$12194
//   $1219A  adda.l #$38,a0
//   $121A0  dbf d1,$12190
//
// A dbf runs until its counter passes -1, so $11 is EIGHTEEN longs
// and $3F is SIXTY-FOUR rows. Each row clears 18 longs - 72 bytes -
// then skips $38, which is 56, so the row stride is 128 and the
// whole span is 64 * 128 = 8192 bytes from $A00006.
//
// WHAT IS WORTH PINNING, since the shape is easy to get wrong three
// different ways:
//
//   1. 18 longs, not 17: a dbf with #$11 runs 18 times.
//   2. 64 rows, not 63: likewise for #$3F.
//   3. THE GAP IS REAL. 56 of every 128 bytes are skipped, so a
//      port that cleared 8192 contiguous bytes would pass any test
//      that only looked at what was cleared. Every vector here
//      checks the 14 untouched longs after each cleared row.
//   4. The reload of d0 inside the outer loop is what makes every
//      row clear 18 rather than only the first.
//
// The base is $A00006, which is video RAM rather than work RAM, so
// the port takes it from SIS_PLAYFIELD_ADDR exactly as
// sis_tiles_clear does for its own clear - that routine is $12174,
// named sis_12174 here while the old port stood. This script sentinels the rows it checks and the four
// longs past the end, rather than all 8192 bytes, which keeps it
// inside one frame's watchdog budget.

// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and every
// vector below passes with sis_tiles_clear_cols deleted.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

const BASE = 0xA00006;
const SENT = 0x5A5A5A5A;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Sentinel one 128-byte row: the 18 longs the clear should reach
// and the 14 it should not.
fn dirty_row(m, r) {
    let base = 0xA00006 + r * 128;
    for j in 0..32 {
        h::poke32(m, base + j * 4, 0x5A5A5A5A);
    }
}

// Check one row: 18 cleared longs, then 14 still sentinel.
fn check_row(m, r) {
    let base = 0xA00006 + r * 128;
    for j in 0..18 {
        let got = h::rd32(m, base + j * 4);
        if got != 0 {
            throw "12186 row " + r + " long " + j + " is " + got +
                " want 0";
        }
    }
    for j in 18..32 {
        let got = h::rd32(m, base + j * 4);
        if got != 0x5A5A5A5A {
            throw "12186 row " + r + " long " + j + " was cleared " +
                "but is in the 56-byte gap";
        }
    }
}

// The rows checked: the first three prove the d0 reload, the last
// two prove the row count, and 31 is a middle witness.
let rows = [0, 1, 2, 31, 62, 63];

h::budget(m, 1);
for r in rows {
    dirty_row(m, r);
}
// Four longs past the end of row 63, to prove the span stops.
for j in 0..4 {
    h::poke32(m, 0xA00006 + 64 * 128 + j * 4, 0x5A5A5A5A);
}
h::arm_trap(m);

h::plant(m, 0x401280, 0x12186, "12186", 30, []);

for r in rows {
    check_row(m, r);
    vectors += 2;
}

for j in 0..4 {
    want(h::rd32(m, 0xA00006 + 64 * 128 + j * 4), 0x5A5A5A5A,
         "12186 stops after 64 rows");
}
vectors += 4;

print("diff_12186 ok: " + vectors + " vectors");
