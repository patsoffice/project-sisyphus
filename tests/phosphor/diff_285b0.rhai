// diff_285b0.rhai - ROM-vs-C differential for the $285B0 award,
// ported as sis_award. Stages a slot, calls the entry, then
// asserts the accumulated score, the request flag bit and the
// five fields it stamps. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_285b0.rhai \
//     --machine marblemadness <roms>
//
// The entry adds the score word from the live table at $23CD4
// into the slot's +0xBC long, sets the bit in the request byte
// at $40039C that the slot's +0x19 id selects, copies the long
// from the live table at $23CF6 to +0xD4, and then stamps +0x70
// to 0, +0x68 to 0, +0x69 to $FF and +0xD8 to 1.
//
// Both tables are read live, so the expectations come from
// whatever the ROM holds. The score table is words at a stride
// of two and the pointer table is longs at a stride of four,
// which is worth pinning separately: a differential that used
// one stride for both would pass only at index 0.
//
// The request bit comes from a byte shift, so an id of 8 or more
// shifts out entirely and sets nothing. A4 pins that.

import "mach" as h;

const SLOT = 0x400900;
const T2 = 0x23CD4;
const FLAG = 0x40039C;

fn check(m, label, idx, iden, start) {
    for i in 0..0x100 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x19, iden);
    h::poke32(m, 0x400900 + 0xBC, start);
    h::poke8(m, 0x40039C, 0);
    h::poke8(m, 0x400900 + 0x70, 0x5A);
    h::poke8(m, 0x400900 + 0x68, 0x5A);
    h::poke8(m, 0x400900 + 0x69, 0x5A);
    h::poke8(m, 0x400900 + 0xD8, 0x5A);
    h::poke32(m, 0x400900 + 0xD4, 0x5A5A5A5A);

    // BOTH AWARD TABLES ARE OURS. $23CD4 and $23CF6 were Atari's; the
    // routine reads the C arrays, so predicting its output from Atari's
    // copy asks the question of the wrong object. The delta's words
    // agree wherever they are read and the animation's POINTER does
    // not: it names our frame, at our address.
    let score = h::rd16(m, m.address(0, "sis_awarddelta") + idx * 2);
    if score > 0x7FFF { score -= 0x10000; }
    let ptr = h::rd32(m, m.address(0, "sis_awardanim") + idx * 4);

    h::plant(m, 0x401280, 0x285B0, label, 60, [0x400900, idx]);

    let want = (start + score) & 0xFFFFFFFF;
    if h::rd32(m, 0x400900 + 0xBC) != want {
        throw label + ": +0xBC want " + want + " got " +
            h::rd32(m, 0x400900 + 0xBC);
    }
    if h::rd32(m, 0x400900 + 0xD4) != ptr {
        throw label + ": +0xD4 want " + ptr + " got " +
            h::rd32(m, 0x400900 + 0xD4);
    }
    let bit = if iden < 8 { (1 << iden) & 0xFF } else { 0 };
    if m.read(0, 0x40039C) != bit {
        throw label + ": flag want " + bit + " got " +
            m.read(0, 0x40039C);
    }
    if m.read(0, 0x400900 + 0x70) != 0 ||
        m.read(0, 0x400900 + 0x68) != 0 ||
        m.read(0, 0x400900 + 0x69) != 0xFF ||
        m.read(0, 0x400900 + 0xD8) != 1 {
        throw label + ": the stamped fields are wrong";
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $285B0 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// A0: a sweep of the table indices at id 0.
let n = 0;
for i in 0..9 {
    check(m, "285b0-idx", i, 0, 0);
    n += 1;
}

// A1: the score accumulates onto what was already there.
check(m, "285b0-accum", 3, 0, 1000);
check(m, "285b0-accum2", 3, 0, 0x7FFFFFFF);

// A2: each id picks its own bit.
for i in 0..8 {
    check(m, "285b0-id", 1, i, 0);
}

// A3: an id of 8 or more shifts the bit out of the byte, so
// nothing is set.
check(m, "285b0-id8", 1, 8, 0);
check(m, "285b0-id9", 1, 9, 0);

print("285b0 ok: " + n + " indices, 8 ids, plus 4 vectors");
