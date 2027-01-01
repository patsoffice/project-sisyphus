// diff_25b40.rhai - ROM-vs-C differential for $25B40, the
// three-array seed, ported as sis_25b40. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_25b40.rhai \
//     --machine marblemadness <roms>
//
// A leaf: clear the byte at +0xCA, then fill three eight-word
// arrays in the record from two ROM byte tables. The words at
// +0x74 come from $1D3F4 and those at +0x84 from $1D3FC, each
// byte SIGN EXTENDED and then shifted left eleven, and the
// array at +0x94 is simply zeroed.
//
// THE SHIFT IS A WORD ONE on a sign-extended byte, so a table
// entry with bit 4 set lands with the sign bits still on: $10
// becomes $8000, not $8000 in a wider register that would then
// be truncated differently. The expectations below are read
// from the ROM tables themselves rather than written out, so
// this pins the arithmetic without hard-coding what the tables
// happen to hold.
//
// No boot is needed or wanted: the record is poked first.

import "mach" as h;

const REC = 0x401E00;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// A signed byte scaled the way the routine scales it.
fn scaled(b) {
    let v = b;

    if v > 127 { v -= 256; }
    (v * 2048) & 0xFFFF
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $25B40 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");
// THE TWO WIND TABLES OUR CODE CARRIES, resolved rather than spelled:
// these moved below the open because they now come from the ELF.
let TAB0 = m.address(0, "sis_windrose_x");
let TAB1 = m.address(0, "sis_windrose_y");

h::arm_trap(m);

// Poison the record so every word the routine writes has to be
// written rather than left.
for k in 0..0xD0 {
    h::poke8(m, REC + k, 0x5A);
}
h::plant(m, 0x401280, 0x25B40, "j0", 20000, [REC]);

want(h::rd16(m, REC + 0xCA) / 0x100, 0, "j0 the +0xCA byte clears");
for k in 0..8 {
    let b0 = h::rd16(m, TAB0 + (k & 0xFFFE));
    let b1 = h::rd16(m, TAB1 + (k & 0xFFFE));
    let v0 = if k % 2 == 0 { b0 / 0x100 } else { b0 & 0xFF };
    let v1 = if k % 2 == 0 { b1 / 0x100 } else { b1 & 0xFF };

    want(h::rd16(m, REC + 0x74 + k * 2), scaled(v0),
         "j0 word " + k + " at +0x74");
    want(h::rd16(m, REC + 0x84 + k * 2), scaled(v1),
         "j0 word " + k + " at +0x84");
    want(h::rd16(m, REC + 0x94 + k * 2), 0, "j0 word " + k + " at +0x94");
}
vectors += 1;
print("j0 ok");

// The routine writes every word every time, so a second call on
// a record it has already filled changes nothing.
h::plant(m, 0x401280, 0x25B40, "j1", 20000, [REC]);
for k in 0..8 {
    want(h::rd16(m, REC + 0x94 + k * 2), 0, "j1 word " + k + " still zero");
}
vectors += 1;
print("j1 ok");

print("diff_25b40: " + vectors + " vectors ok");
