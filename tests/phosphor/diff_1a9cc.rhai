// diff_1a9cc.rhai - ROM-vs-C differential for $1A9CC, the PEN ROW
// PACKER, ported as sis_paint_row.
//
// IT PACKS PALETTE INDICES AND NOT HEIGHTS. This file called it `the
// terrain strip packer` for as long as it existed, which had the right
// routine and the wrong noun. Each value is TEN BITS, which is the
// width of the board's shared 1024-entry palette index space (alpha
// $000, motion $100, playfield $200, translucent $300); a playfield
// cell is a different thing altogether, one word of hflip, a 7-bit
// PROM lookup and the low byte of a tile code. Measured rather than
// read off: planting $3FF in all eight source slots of a live call
// returned ten $FF bytes and nothing past them, so the eighty bits
// carry no gap and no spill.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a9cc.rhai \
//     --machine marblemadness <roms>
//
// The routine is pure - eight words in, 54 bytes out, no state and
// no hardware - so the expectation is computed here from the
// disassembly as a SECOND transcription, and the board adjudicates
// between it and the one in src/display_tiles.c. The widths are the
// whole content of the routine, so they are what the model spells
// out: aslw and orw touch low words only, rorl turns all 32 bits
// of a freshly zero-extended word, swap exchanges halves, and one
// orb reaches just the low byte.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $1A9CC is substituted, so the
// entry patch has to be in the image under test; without this line
// the script adjudicates between its model and Atari, which is a
// different and much weaker claim than the one it makes. It ran
// that way while the routine sat in old-ports/, and passing then
// said nothing about any port.
let m = open_lenient("marblemadness", "build/romset-mod");

const SRC = 0x401A00;
const DST = 0x401700;

let vectors = 0;

fn ror32(v, n) {
    ((v >> n) | (v << (32 - n))) & 0xFFFFFFFF
}

fn swap32(v) {
    (((v >> 16) & 0xFFFF) | ((v << 16) & 0xFFFF0000)) & 0xFFFFFFFF
}

// OR.W: the low word only.
fn orw(d, s) {
    (d & 0xFFFF0000) | ((d | s) & 0xFFFF)
}

// The packer, read off $1A9D8 to $1AA32.
fn model(m, src) {
    let out = [];
    let s = src;
    let pass = 0;
    let going = true;

    while going {
        let d1 = (h::rd16(m, s) << 6) & 0xFFFF;
        let d0 = ror32(h::rd16(m, s + 8), 4);
        d0 = orw(d0, d1);
        d0 = swap32(d0);
        d1 = (h::rd16(m, s + 0x10) << 2) & 0xFFFF;
        d0 = orw(d0, d1);
        // $1A9F0 is an or.b.
        d0 = (d0 & 0xFFFFFF00) | ((d0 | m.read(0, s + 0x18)) & 0xFF);
        out.push((d0 >> 24) & 0xFF);
        out.push((d0 >> 16) & 0xFF);
        out.push((d0 >> 8) & 0xFF);
        out.push(d0 & 0xFF);
        // $1A9F6 tests here, after the first long.
        if pass == 5 {
            going = false;
        } else {
            d1 = (h::rd16(m, s + 0x18) << 8) & 0xFFFF;
            d0 = ror32(h::rd16(m, s + 0x20), 2);
            d0 = orw(d0, d1);
            d0 = swap32(d0);
            d1 = (h::rd16(m, s + 0x28) << 4) & 0xFFFF;
            d0 = orw(d0, d1);
            let d1l = ror32(h::rd16(m, s + 0x30), 6);
            d0 = orw(d0, d1l & 0xFFFF);
            out.push((d0 >> 24) & 0xFF);
            out.push((d0 >> 16) & 0xFF);
            out.push((d0 >> 8) & 0xFF);
            out.push(d0 & 0xFF);
            d1l = swap32(d1l);
            d1l = orw(d1l, h::rd16(m, s + 0x38));
            out.push((d1l >> 8) & 0xFF);
            out.push(d1l & 0xFF);
            s += 0x40;
            pass += 1;
        }
    }
    out
}

// Three sources: one with a single bit per word so each lands
// somewhere traceable, one with every bit set, and one of mixed
// values that exercises the carries between fields.
fn stage(m, which) {
    h::budget(m, 60);
    for j in 0..0x200 {
        h::poke8(m, 0x401A00 + j, 0);
    }
    for j in 0..0x80 {
        h::poke8(m, 0x401700 + j, 0x5A);
    }
    for pass in 0..6 {
        let b = 0x401A00 + pass * 0x40;
        for k in 0..8 {
            let at = b + k * 8;
            if which == 0 {
                h::poke16(m, at, 1 << k);
            } else if which == 1 {
                h::poke16(m, at, 0xFFFF);
            } else {
                h::poke16(m, at, (0x1234 + pass * 0x111 + k * 0x2B) & 0xFFFF);
            }
        }
    }
    h::arm_trap(m);
}

for which in [0, 1, 2] {
    stage(m, which);
    let want = model(m, 0x401A00);
    h::plant(m, 0x401280, 0x1A9CC, "1a9cc-" + which, 30,
             [0x401700, 0x401A00]);
    if want.len() != 54 {
        throw "the model produced " + want.len() +
            " bytes, want 54 - five rounds of ten and one of four";
    }
    for k in 0..54 {
        let got = m.read(0, 0x401700 + k);
        if got != want[k] {
            throw "source " + which + " byte " + k + ": board gave " +
                got + ", the model says " + want[k];
        }
    }
    // The sixth round writes only its first long, so nothing goes
    // past 54 bytes.
    if m.read(0, 0x401700 + 54) != 0x5A {
        throw "source " + which + ": wrote past 54 bytes";
    }
    vectors += 2;
}

h::check_clean(m, "1a9cc");
print("1a9cc ok: " + vectors + " vectors - 54 bytes against an " +
      "independent model of the packing, on single-bit, all-ones " +
      "and mixed sources");
