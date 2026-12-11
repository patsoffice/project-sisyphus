// diff_bios_3874.rhai - ROM-vs-C differential for the BIOS
// decimal formatter at $3874. Stages a sentinel field, calls the
// entry with (value, buf, 'd', flags, width), then asserts the
// whole field byte for byte including the NUL. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_bios_3874.rhai \
//     --machine marblemadness <roms>
//
// This one pins BIOS code rather than cartridge code, which is
// deliberate: src/bios.c models this routine's decimal path
// because $3874 writes a buffer that cartridge code reads back
// ($28F28 scans it), so the model has to agree with the board
// byte for byte. The b/o/x/X/s formats are not modeled and not
// asserted: all three cartridge call sites ($286EE, $28E3C,
// $28EB2) pass 'd'.
//
// The field is wider than the digit count whenever separators can
// appear: the routine adds (width - 1) / 3 columns unless flags
// is 1. Width picks the first divisor out of the $3850 table
// (1e9 down to 10, units after the loop), so widths under 2 walk
// off the front of that table and stay out of domain here.
//
// Flags, as the three cartridge-reachable values: 0 pads with
// space, holds the leading-zero columns, and inserts commas; 1
// pads with '0' and drops the commas; 2 pads with space and
// closes the leading-zero columns up, left-aligning the number.

import "mach" as h;

const BUF = 0x400800;
const SENTINEL = 0x7E;

// Call $3874 and assert the field. `want` lists the bytes from
// buf[0], and the NUL is asserted one past them; every byte after
// that must still hold the sentinel, which proves the routine
// wrote no further than its field.
fn check(m, label, value, flags, width, want) {
    for i in 0..24 {
        h::poke8(m, 0x400800 + i, 0x7E);
    }
    h::plant(m, 0x401280, 0x3874, label, 30,
             [value, 0x400800, 0x64, flags, width]);
    for i in 0..want.len() {
        let got = m.read(0, 0x400800 + i);
        if got != want[i] {
            throw label + ": byte " + i + " want " + want[i] +
                " got " + got;
        }
    }
    if m.read(0, 0x400800 + want.len()) != 0 {
        throw label + ": want NUL at " + want.len();
    }
    for i in (want.len() + 1)..24 {
        if m.read(0, 0x400800 + i) != 0x7E {
            throw label + ": wrote past the field at " + i;
        }
    }
}

h::arm_trap(m);

// Zero pad, no separators, field exactly `width` wide.
check(m, "z5w2", 5, 1, 2, [0x30, 0x35]);
check(m, "z99w2", 99, 1, 2, [0x39, 0x39]);
check(m, "z0w4", 0, 1, 4, [0x30, 0x30, 0x30, 0x30]);
check(m, "z1234567w10", 1234567, 1, 10,
      [0x30, 0x30, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37]);

// Space pad, right-aligned, separator columns held open.
check(m, "b7w2", 7, 0, 2, [0x20, 0x37]);
check(m, "b0w4", 0, 0, 4, [0x20, 0x20, 0x20, 0x20, 0x30]);
check(m, "b12w4", 12, 0, 4, [0x20, 0x20, 0x20, 0x31, 0x32]);
check(m, "b7w10", 7, 0, 10,
      [0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
       0x20, 0x20, 0x37]);

// Commas land after the 1e9, 1e6 and 1e3 digits ($39F0 spells
// those as the table addresses $3850, $385C and $3868).
check(m, "b1234567w10", 1234567, 0, 10,
      [0x20, 0x20, 0x20, 0x20, 0x31, 0x2C, 0x32, 0x33, 0x34, 0x2C,
       0x35, 0x36, 0x37]);
check(m, "b1234567890w10", 1234567890, 0, 10,
      [0x31, 0x2C, 0x32, 0x33, 0x34, 0x2C, 0x35, 0x36, 0x37, 0x2C,
       0x38, 0x39, 0x30]);

// Space pad, left-aligned: the leading-zero columns close up, so
// the number starts at buf[0] and the pad trails it.
check(m, "l7w2", 7, 2, 2, [0x37, 0x20]);
check(m, "l0w4", 0, 2, 4, [0x30, 0x20, 0x20, 0x20, 0x20]);
check(m, "l12w4", 12, 2, 4, [0x31, 0x32, 0x20, 0x20, 0x20]);
check(m, "l7w10", 7, 2, 10,
      [0x37, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20,
       0x20, 0x20, 0x20]);

print("bios 3874 ok: 14 fields");
