// diff_19460.rhai - ROM-vs-C differential for the $19460 wall
// test, ported as sis_mini_wall. Calls the entry across the grid
// and its edges and asserts the answer against the live ROM
// table. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_19460.rhai \
//     --machine marblemadness <roms>
//
// The entry turns a map point into a cell: the column is
// (x >> 3) + $A7 as a byte, the row is (y >> 3) - $5A as a byte,
// both read signed. A cell outside 0 to 15 on either axis counts
// as solid and answers 1. Inside, it answers bit `column` of the
// row's word in the table at $24496, as 1 or 0.
//
// The table is read live rather than copied, so the expectations
// below come from whatever the ROM holds and this pins the port
// against the same bytes.
//
// The in-range window is narrow and worth writing down: the
// column lands in 0 to 15 only for x in $2C8 to $347, and the
// row only for y in $2D0 to $34F.

import "mach" as h;


fn expect(m, x, y) {
    // The ROM's own cell arithmetic, in bytes.
    let col = (((x >> 3) & 0xFF) + 0xA7) & 0xFF;
    let row = (((y >> 3) & 0xFF) - 0x5A) & 0xFF;
    // Read signed, so a byte above 15 is either out of the grid
    // or negative; both count as solid.
    if col > 0x0F || row > 0x0F {
        return 1;
    }
    let w = h::rd16(m, m.address(0, "sis_maze") + row * 2);
    if (w & (1 << col)) != 0 {
        return 1;
    }
    0
}

fn check(m, label, x, y) {
    let want = expect(m, x, y);
    let got = h::plant(m, 0x401280, 0x19460, label, 30, [x, y]);
    if got != want {
        throw label + ": (" + x + "," + y + ") want " + want +
            " got " + got;
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $19460 is ours
// now, and the set --machine loads is Atari's own, so this script
// was answering for the ROM and calling it a port check: with the
// port deliberately broken it still reported every vector ok. The
// entry patch lives in build/romset-mod, which is what these open.
// Every other diff_*.rhai whose routine is substituted has the same
// hole; see beads project-sisyphus for the sweep.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// B0: every cell of the grid, against the live table.
let n = 0;
for cy in 0..16 {
    for cx in 0..16 {
        check(m, "19460-cell", 0x2C8 + cx * 8, 0x2D0 + cy * 8);
        n += 1;
    }
}

// B1: one step outside each edge counts as solid.
check(m, "19460-left", 0x2C0, 0x2D0);
check(m, "19460-right", 0x348, 0x2D0);
check(m, "19460-above", 0x2C8, 0x2C8);
check(m, "19460-below", 0x2C8, 0x350);

// B2: far outside, including negatives, is solid too.
check(m, "19460-zero", 0, 0);
check(m, "19460-negx", 0xFFFF, 0x2D0);
check(m, "19460-negy", 0x2C8, 0xFFFF);

// B3: the shift is arithmetic, so points within the same eight
// map units share a cell.
check(m, "19460-samecell", 0x2C8 + 7, 0x2D0 + 7);

print("19460 ok: " + n + " cells plus 8 edge vectors");
