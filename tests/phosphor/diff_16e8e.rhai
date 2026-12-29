// diff_16e8e.rhai - ROM-vs-C differential for the $16E8E
// row-table zeroer. Fills a window of video RAM with a sentinel,
// stages the BIOS mode word, calls the entry with a start row,
// then asserts the 36 words zeroed on every visited row and that
// nothing else in the window moved. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_16e8e.rhai \
//     --machine marblemadness <roms>
//
// The entry walks rows from its argument up to but not including
// $1E and zeroes 36 words from column 3 of each, resolving every
// row through the BIOS address helper $37E4 (see
// diff_bios_3784.rhai for that helper on its own). $10504 calls
// it with 4.
//
// The row counter is a byte and the loop exits on equality, so
// Z3 pins the boundary: a start of $1E visits no rows at all.
//
// Video RAM is backed from $A03000 to $A03FFF, so the row-major
// layout's furthest write, row 29 column 3 plus 36 words, lands
// at offset $F16 and fits.

import "mach" as h;

// OUR CHIPS AND NOT ATARI'S. Without this the script runs the implicit
// --machine set, which is the genuine ROM with no entry patches, so
// the plant below would land on Atari's own $16E8E and this file would
// compare Atari with Atari. It read that way for as long as the entry
// was unported, which is harmless until the moment it is not.
let m = open_lenient("marblemadness", "build/romset-mod");

const VID = 0xA03000;
const MODE = 0x401F42;
const SENT = 0x1111;
const WINDOW = 2048;
const ROWS = 0x1E;
const COL = 3;
const NWORDS = 36;

fn vaddr(col, row, mode, sh) {
    let rterm = if mode != 0 { 0x29 - row } else { row * 64 };
    ((col << sh) + rterm) * 2
}

fn check(m, label, mode, start) {
    let sh = if mode != 0 { m.read(0, 0x72A7) } else { m.read(0, 0x72A5) };

    for i in 0..2048 {
        h::poke16(m, 0xA03000 + i * 2, 0x1111);
    }
    h::poke16(m, 0x401F42, mode);
    h::plant(m, 0x401280, 0x16E8E, label, 300, [start]);

    // Every word the walk should have cleared.
    let zeroed = #{};
    for row in start..0x1E {
        let base = vaddr(3, row, mode, sh);
        for k in 0..36 {
            zeroed[(base + k * 2).to_string()] = true;
        }
    }

    let seen = 0;
    for i in 0..2048 {
        let got = h::rd16(m, 0xA03000 + i * 2);
        if zeroed.contains((i * 2).to_string()) {
            if got != 0 {
                throw label + ": word at +" + (i * 2) + " not cleared, got " +
                    got;
            }
            seen += 1;
        } else if got != 0x1111 {
            throw label + ": cleared +" + (i * 2) + " outside its rows";
        }
    }
    if seen != zeroed.len() {
        throw label + ": only " + seen + " of " + zeroed.len() +
            " expected words fell in the window";
    }
    print(label + " ok: " + seen + " words");
}

h::arm_trap(m);

// Z0: the start $10504 uses, in the layout the machine boots.
check(m, "16e8e-m0-4", 0, 4);

// Z1: from the top, so every row is visited.
check(m, "16e8e-m0-0", 0, 0);

// Z2: one row short of the end.
check(m, "16e8e-m0-29", 0, 29);

// Z3: the boundary. A start of $1E matches at once and clears
// nothing, which is what says the test is before the body.
check(m, "16e8e-m0-30", 0, 30);

// Z4: the rotated layout, where the rows run the other way and
// the column shift moves every address.
check(m, "16e8e-m1-4", 1, 4);

print("16e8e ok: four starts, both layouts");
