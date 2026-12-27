// diff_28c7e.rhai - ROM-vs-C differential for the $28C7E alpha
// clear, ported as sis_alpha_clear. Stains all 2048 cells of the
// alpha layer, plants the call with a row, then checks that
// exactly the cells from that row to row 30 were cleared and
// every other cell still holds its stain. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28c7e.rhai \
//     --machine marblemadness <roms>
//
// THE ROM NEVER PASSES ANYTHING BUT ZERO. All five call sites
// are a `clr.l -(SP)` and the `jsr`, so the shift at $28C84 and
// the start index it computes are not exercised by the game at
// all; an A/B row sees one argument and one swept range however
// many calls it pairs. Planting the rows IS this script's
// reason to exist, and the rows are chosen for the two edges
// that the game's own argument hides:
//
//   0   what the game asks for, the whole layer
//   1   the smallest shift that is not a no-op
//   15  the middle, where a wrong shift lands elsewhere
//   29  the last row that clears anything, 64 cells
//   30  CLEARS NOTHING. $28C88 branches to the test before the
//       body, so an index that starts at the bound writes no
//       cells; a port with the loop turned into a do-while
//       clears 64 of them and fails here.
//
// ROW 31 IS DELIBERATELY ABSENT. $28C9C compares for inequality,
// so an index starting above the bound misses it and writes 64K
// words through the BIOS before wrapping. That is the ROM's
// behavior and the port keeps it, but it is not something to
// run: it would take minutes and scribble over the machine. The
// comment in src/display_alpha.c carries the finding instead.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $28C7E is substituted, so the
// entry patch has to be in the image under test.
let m = open_lenient("marblemadness", "build/romset-mod");

const ALPHA = 0xA03000;
const CELLS = 2048;
const BOUND = 0x780;

h::arm_trap(m);

let rows = [0, 1, 15, 29, 30];
let checked = 0;

for row in rows {
    m.reset();

    // A distinct stain per cell, so a cleared cell and a cell
    // that merely held zero cannot be confused, and so a clear
    // that copied the wrong cell names the one it took.
    for i in 0..CELLS {
        h::poke16(m, ALPHA + i * 2, 0xA000 + i);
    }
    h::arm_trap(m);

    h::plant(m, 0x401280, 0x28C7E, "28c7e", 200000, [row]);

    let start = row * 64;
    for i in 0..CELLS {
        let got = h::rd16(m, ALPHA + i * 2);
        if i >= start && i < BOUND {
            if got != 0 {
                throw "row " + row + ": cell " + i + " should have " +
                    "been cleared and reads " + got;
            }
        } else if got != 0xA000 + i {
            throw "row " + row + ": cell " + i + " is outside the " +
                "range and reads " + got + ", not " + (0xA000 + i);
        }
    }

    h::check_clean(m, "28c7e");
    checked += 1;
}

print("28c7e ok: " + checked + " rows - every one of 2048 cells " +
      "checked per row, cleared from the row to 30 and stained " +
      "everywhere else");
