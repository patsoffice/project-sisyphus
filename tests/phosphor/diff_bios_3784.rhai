// diff_bios_3784.rhai - ROM-vs-C differential for the BIOS video
// addressing at $37E4 and $3784. Wipes a window of video RAM,
// calls each entry with a column and row, then asserts the
// address $37E4 returns and the word $3784 stores there. Throws
// on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_bios_3784.rhai \
//     --machine marblemadness <roms>
//
// Like diff_bios_3874.rhai this pins BIOS code rather than
// cartridge code, and for the same reason: src/bios.c models
// these two, so the model has to agree with the board. They earn
// modeling where the $2572/$3520 blitters do not, because the
// whole of each one is an address computation and a store, with
// no BIOS logic behind it.
//
// The layout depends on the mode word at $401F42. Clear, the
// screen is row major at 64 words to the row and the column
// shift byte at $72A5 is 0. Set, the layout is rotated, counting
// rows down from $29, and the shift byte at $72A7 is 6. The
// shift table is one array indexed by the mode word doubled,
// which is why the ROM spells its base as $72A5 and not $72A4.
//
// Video RAM is backed from $A03000 to $A03FFF, so every case
// below stays inside 2048 words.

import "mach" as h;

const VID = 0xA03000;
const MODE = 0x401F42;
const SENT = 0x1111;

fn call_37e4(m, col, row) {
    h::plant(m, 0x401280, 0x37E4, "37e4", 30, [col, row])
}

// Assert the address $37E4 hands back, as a byte offset from the
// video base, then assert $3784 stores value|attr right there.
fn check(m, label, mode, col, row, want) {
    h::poke16(m, 0x401F42, mode);
    let got = call_37e4(m, col, row) - 0xA03000;
    if got != want {
        throw label + ": address want +" + want + " got +" + got;
    }

    for i in 0..2048 {
        h::poke16(m, 0xA03000 + i * 2, 0x1111);
    }
    h::plant(m, 0x401280, 0x3784, label, 30, [col, row, 0x005F, 0x1C00]);
    let w = h::rd16(m, 0xA03000 + want);
    if w != 0x1C5F {
        throw label + ": stored word want 7263 got " + w;
    }
    for i in 0..2048 {
        if i * 2 != want && h::rd16(m, 0xA03000 + i * 2) != 0x1111 {
            throw label + ": stored a second word at +" + (i * 2);
        }
    }
}

h::arm_trap(m);

// The shift bytes the table holds, which the cases below assume.
if m.read(0, 0x72A5) != 0 {
    throw "shift byte for mode 0 is not 0";
}
if m.read(0, 0x72A7) != 6 {
    throw "shift byte for mode 1 is not 6";
}

// V0-V3: row major. The offset is (row * 64 + col) * 2.
check(m, "37e4-m0-origin", 0, 0, 0, 0);
check(m, "37e4-m0-col", 0, 5, 0, 10);
check(m, "37e4-m0-row", 0, 0, 1, 128);
check(m, "37e4-m0-both", 0, 3, 29, 3718);

// V4-V6: rotated. The offset is ((col << 6) + ($29 - row)) * 2.
check(m, "37e4-m1-origin", 1, 0, 0, 82);
check(m, "37e4-m1-row", 1, 0, 0x29, 0);
check(m, "37e4-m1-col", 1, 5, 0x29, 640);

print("bios 3784 ok: both layouts, 7 positions");
