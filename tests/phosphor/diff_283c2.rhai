// diff_283c2.rhai - ROM-vs-C differential for the $283C2
// pen-table init. Wipes a window of video RAM with a sentinel,
// stages the BIOS mode word and the count word, runs the entry,
// then asserts every word it should have written and that it
// wrote nothing else in the window. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_283c2.rhai \
//     --machine marblemadness <roms>
//
// This script asserts video RAM at $A03000, which the blitter
// scripts deliberately do not. The difference is what stands
// behind the write: $2572 and $3520 are BIOS text engines with
// their own glyph tables and link walking, so src/bios.c stages
// those calls instead of modeling them, while $37E4 and $3784
// are an address computation and a single word store. Those are
// modeled, so the words are comparable.
//
// The address math, confirmed live: with the mode word at
// $401F42 clear the screen is row major at 64 words to the row,
// and the column shift byte at $72A5 is 0. With it set the
// layout is rotated, counting rows down from $29, and the shift
// byte at $72A7 is 6. The real machine boots mode 0.
//
// The three position tables are read live from ROM, so the
// expectations below are built from whatever the ROM holds
// rather than from copied values: this pins the C against the
// same table bytes the ROM walks.

import "mach" as h;

const VID = 0xA03000;
const MODE = 0x401F42;
const COUNT = 0x400396;
const COLS1 = 0x23C2C;
const COLS2 = 0x23CA4;
const ROWS = 0x23C44;
const VALS = 0x23C74;
const FILL = 0x3400;
const ATTR = 0x1C00;
const SENT = 0x1111;
// Video RAM is backed from $A03000 to $A03FFF only, so the
// window is 2048 words. That still covers every address the
// row-major layout reaches: the furthest blank is row 29 word
// $29, at offset $ED2.
const WINDOW = 2048;

// The BIOS word address for a column and row, as $37E4 computes
// it. Returns a byte offset from the video base.
fn vaddr(col, row, mode, sh) {
    let rterm = if mode != 0 { 0x29 - row } else { row * 64 };
    ((col << sh) + rterm) * 2
}

fn wipe(m) {
    for i in 0..2048 {
        h::poke16(m, 0xA03000 + i * 2, 0x1111);
    }
}

// Build the word map $283C2 should leave: the blanks first, then
// the paints over them, which is the order the ROM writes in.
fn expect(m, mode, sh, n, cols) {
    let want = #{};
    for row in 0..30 {
        let base = vaddr(0, row, mode, sh);
        for k in [0, 1, 2, 0x27, 0x28, 0x29] {
            want[(base + k * 2).to_string()] = 0x3400;
        }
    }
    for i in 0..n {
        let col = h::rd16(m, cols + i * 2);
        let row = h::rd16(m, 0x23C44 + i * 2);
        let val = h::rd16(m, 0x23C74 + i * 2);
        want[vaddr(col, row, mode, sh).to_string()] = val | 0x1C00;
    }
    want
}

fn check(m, label, mode, count) {
    let sh = if mode != 0 { m.read(0, 0x72A7) } else { m.read(0, 0x72A5) };
    let n = if count == 1 { 12 } else { 24 };
    let cols = if count == 1 { 0x23C2C } else { 0x23CA4 };

    wipe(m);
    h::poke16(m, 0x401F42, mode);
    h::poke16(m, 0x400396, count);
    h::plant(m, 0x401280, 0x283C2, label, 300, []);

    let want = expect(m, mode, sh, n, cols);
    let seen = 0;
    for i in 0..2048 {
        let at = 0xA03000 + i * 2;
        let got = h::rd16(m, at);
        let key = (i * 2).to_string();
        if want.contains(key) {
            if got != want[key] {
                throw label + ": word at +" + (i * 2) + " want " +
                    want[key] + " got " + got;
            }
            seen += 1;
        } else if got != 0x1111 {
            throw label + ": wrote +" + (i * 2) + " outside its map, got " +
                got;
        }
    }
    if seen != want.len() {
        throw label + ": only " + seen + " of " + want.len() +
            " expected words fell in the window";
    }
    print(label + " ok: " + seen + " words");
}

// OPEN THE PATCHED SET EXPLICITLY. $283C2 is substituted now, and
// the set --machine loads is Atari's own, so without this line every
// vector below plants into the ROM and reports a port check it never
// made. tools/audit.py keeps it true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// P0: the row-major layout the machine boots, one player.
check(m, "283c2-m0-1p", 0, 1);

// P1: the same layout with the longer run.
check(m, "283c2-m0-2p", 0, 2);

// P2: a count of 0 is not 1, so it takes the longer run too.
check(m, "283c2-m0-0p", 0, 0);

// P3: the rotated layout moves every word, and the shift byte
// changes with it.
check(m, "283c2-m1-1p", 1, 1);
