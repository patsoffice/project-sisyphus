// diff_bios_2abc.rhai - ROM-vs-C differential for the BIOS glyph
// eraser at $2ABC and the deregistration at $2678. Stages a
// descriptor chain and a window of video RAM, calls each entry,
// then asserts exactly which video words were cleared and which
// table slots were released. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_bios_2abc.rhai \
//     --machine marblemadness <roms>
//
// Like diff_bios_3784.rhai this pins BIOS code rather than
// cartridge code, because src/bios.c models these two. $2ABC earns
// modelling for the same reason $3784 does: its whole body is the
// address computation $37E4 already models plus a clr.w, with no
// font table and no BIOS logic behind it. The $2572 and $3520
// blitters stay staged.
//
// The two tables it indexes by the mode word doubled:
//   $72A0 advance words - mode 0 is $0001, mode 1 is $0040
//   $72A5 shift bytes   - mode 0 is $00,   mode 1 is $06
// so a glyph step is 2 bytes row-major and $80 bytes rotated, and
// the start address is ((row << 6) + col) * 2 row-major against
// (($29 - row) + (col << 6)) * 2 rotated.
//
// Video RAM is backed from $A03000 to $A03FFF, so every case here
// stays inside 2048 words.

import "mach" as h;

const VID = 0xA03000;
const MODE = 0x401F42;
const LIMIT = 0x401F00;
const D0 = 0x401E00;
const D1 = 0x401E20;
const STR0 = 0x401E40;
const STR1 = 0x401E50;
const TAB = 0x401F04;
const FLAGS = 0x401F1C;
const SENT = 0x3333;

let vectors = 0;

// Fill the video window with a sentinel so a cleared word is
// unmistakable, and park two descriptors with their strings.
fn stage(m, mode, col, row, nchar, tail, limit) {
    h::budget(m, 1);
    for i in 0..0x400 {
        h::poke16(m, 0xA03000 + i * 2, 0x3333);
    }
    h::poke16(m, 0x401F42, mode);
    h::poke16(m, 0x401F00, limit);
    for j in 0..0x40 {
        h::poke8(m, 0x401E00 + j, 0);
    }
    for j in 0..0x20 {
        h::poke8(m, 0x401E40 + j, 0);
    }
    // The first descriptor: column, row, string, the tail byte
    // that decides whether the chain continues, and the link.
    h::poke8(m, 0x401E00, col);
    h::poke8(m, 0x401E00 + 1, row);
    h::poke32(m, 0x401E00 + 2, 0x401E40);
    h::poke8(m, 0x401E00 + 6, tail);
    h::poke32(m, 0x401E00 + 8, 0x401E20);
    for k in 0..nchar {
        h::poke8(m, 0x401E40 + k, 0x41 + k);
    }
    // The second, three rows down. The limit word is GLOBAL, so
    // it applies to this link too: give it a tail of 1 - limit so
    // the sum is exactly 1 and the walk always stops here, however
    // the first link's own tail was staged.
    h::poke8(m, 0x401E20, col);
    h::poke8(m, 0x401E20 + 1, row + 3);
    h::poke32(m, 0x401E20 + 2, 0x401E50);
    h::poke8(m, 0x401E20 + 6, (1 - limit) & 0xFF);
    h::poke32(m, 0x401E20 + 8, 0x401E20);
    h::poke8(m, 0x401E50, 0x5A);
    h::arm_trap(m);
}

// The word address the ROM's own arithmetic gives, and the step.
fn start(mode, col, row) {
    if mode != 0 {
        0xA03000 + ((0x29 - row) + (col * 64)) * 2
    } else {
        0xA03000 + ((row * 64) + col) * 2
    }
}

fn step(mode) {
    if mode != 0 { 0x80 } else { 2 }
}

// Assert exactly `n` words are clear from `at`, and that the word
// just past the run still holds the sentinel.
fn run_clear(m, label, at, st, n) {
    for k in 0..n {
        let w = h::rd16(m, at + k * st);
        if w != 0 {
            throw label + ": word " + k + " at " + (at + k * st) +
                " is " + w + ", not cleared";
        }
    }
    let past = h::rd16(m, at + n * st);
    if past != 0x3333 {
        throw label + ": the word one step past the string was " +
            "cleared too - the loop clears per NON-NUL character";
    }
}

// A0: one descriptor, both layouts, several string lengths. The
// tail byte and limit are 0 so the walk stops after it.
for mode in [0, 1] {
    for n in [1, 2, 3, 5] {
        stage(m, mode, 4, 2, n, 0, 0);
        h::plant(m, 0x401280, 0x2ABC, "2abc", 30, [0x401E00]);
        let at = start(mode, 4, 2);
        run_clear(m, "2abc mode " + mode + " n " + n, at,
                  step(mode), n);
        // The second descriptor must NOT have been erased.
        let other = start(mode, 4, 5);
        if h::rd16(m, other) != 0x3333 {
            throw "2abc mode " + mode + ": the chain was followed " +
                "even though the tail byte and limit are 0";
        }
        vectors += 2;
    }
}

// A1: the chain condition. $2B40 compares 1 against the SIGNED
// +$6 byte plus the limit word and continues only when the sum
// exceeds 1, so 1 itself stops the walk and a negative byte can
// cancel a positive limit.
for c in [[0, 0, false], [1, 0, false], [2, 0, true],
          [0, 1, false], [0, 2, true], [0xFF, 3, true],
          [0xFF, 2, false], [0xFE, 3, false]] {
    stage(m, 0, 4, 2, 2, c[0], c[1]);
    h::plant(m, 0x401280, 0x2ABC, "2abc-chain", 30, [0x401E00]);
    let other = start(0, 4, 5);
    let walked = h::rd16(m, other) == 0;
    if walked != c[2] {
        throw "2abc tail " + c[0] + " limit " + c[1] +
            ": chain walked = " + walked + " want " + c[2];
    }
    vectors += 1;
}

// A2: $2678 releases the table slots, then erases. The scan runs
// all four slots with no early exit, so a descriptor sitting in
// two of them is cleared from both.
for slots in [[2], [1, 3], [0, 1, 2, 3], []] {
    stage(m, 0, 4, 2, 3, 0, 0);
    for i in 0..4 {
        h::poke32(m, 0x401F04 + i * 4, 0x401E80 + i);
        h::poke8(m, 0x401F1C + i, 0x77);
    }
    for i in slots {
        h::poke32(m, 0x401F04 + i * 4, 0x401E00);
    }
    h::arm_trap(m);
    let got = h::plant(m, 0x401280, 0x2678, "2678", 30, [0x401E00]);
    if got != 1 {
        throw "2678: answered " + got + " want 1";
    }
    for i in 0..4 {
        let hit = slots.contains(i);
        let slot = h::rd32(m, 0x401F04 + i * 4);
        let flag = m.read(0, 0x401F1C + i);
        if hit && (slot != 0 || flag != 0) {
            throw "2678 slot " + i + ": held the descriptor but " +
                "was left as " + slot + "/" + flag +
                " - the scan has no early exit";
        }
        if !hit && (slot != 0x401E80 + i || flag != 0x77) {
            throw "2678 slot " + i + ": did not hold the " +
                "descriptor but was cleared anyway";
        }
    }
    // The erase ran whether or not the table held it.
    run_clear(m, "2678 erase", start(0, 4, 2), 2, 3);
    vectors += 6;
}

h::check_clean(m, "bios_2abc");
print("bios 2abc ok: " + vectors + " vectors - both layouts, the " +
      "per-mode glyph step, the clear-per-non-NUL loop, the signed " +
      "chain condition, and $2678's no-early-exit slot scan");
