// diff_1a668.rhai - ROM-vs-C differential for the $1A668
// tile decoder. Stages a bit stream and a pen stream in work
// RAM, calls the entry with the dest, bits and pen longs and
// D6 zero, then asserts every word the decode writes against
// expectations taken from tests/models/tile_model.py. Throws
// on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a668.rhai \
//     --machine marblemadness <roms>
//
// No boot is needed or wanted: each case re-pokes every byte
// the routine reads. The decoder reads tables A and B from
// fixed ROM addresses, so the script first asserts their
// opening words, pinning the ROM revision.
//
// IT OPENS romset-mod EXPLICITLY, because the machine
// --machine builds is Atari's own chips. Without this the
// vectors below run the ROM against the model and say
// nothing about sis_decode_tile. NAME THE EDIT: drop the
// open and every vector passes with the port deleted.
//
// D6 IS PINNED TO ZERO, and that is the contract rather than
// an incidental. $1A684 clears D2 and D4 and not D6, so
// Atari's decoder begins reading whatever its caller left
// there, and a C port has nothing truthful to pass for it.
// Setting it here makes the two sides equal; src/tile.c
// carries why a conforming stream cannot tell them apart.
//
// EACH VECTOR ASSERTS EVERY WORD THE DECODE WRITES, which is
// more than the tile. $1A78C tests the destination against
// dest+$48 only BETWEEN codes, so a run that begins inside
// the last word writes past the tile; L2 below is built to do
// exactly that and asserts the five words past it, and the
// sentinel sweep after each vector asserts that nothing
// FURTHER was touched. L0 alone could not see the overshoot -
// it happens to end flush - and a port that stopped at 36
// words passed the whole file before L2 existed.

import "mach" as h;

const BITS = 0x400800;
const PENS = 0x400820;
const DEST = 0x400840;
const SENT = 0x1111;
// Enough for the longest overshoot a run can produce: 36 plus
// the seven a run beginning at word 35 would add.
const SPAN = 44;

// Call the $1A668 entry with dest, bits and pen longs.
fn call_1a668(m, dest, bits, pen) {
    m.set_reg(0, "d6", 0);
    h::plant(m, 0x401280, 0x1A668, "1a668", 300, [dest, bits, pen]);
}

// Stage one case and assert every word of `want`, then that the
// rest of the span still holds the sentinel.
fn vector(m, label, bits, pens, want) {
    h::budget(m, 5);
    for i in 0..44 {
        h::poke16(m, 0x400840 + i * 2, 0x1111);
    }
    for i in 0..bits.len() {
        h::poke8(m, 0x400800 + i, bits[i]);
    }
    for i in 0..pens.len() {
        h::poke8(m, 0x400820 + i, pens[i]);
    }
    call_1a668(m, 0x400840, 0x400800, 0x400820);
    for k in 0..want.len() {
        let got = h::rd16(m, 0x400840 + k * 2);
        if got != want[k] {
            throw label + ": word " + k + " is $" + got.to_hex() +
                ", want $" + want[k].to_hex();
        }
    }
    for k in want.len()..44 {
        if h::rd16(m, 0x400840 + k * 2) != 0x1111 {
            throw label + ": word " + k + " was written, past everything " +
                "the decode should reach";
        }
    }
    print(label + " ok: " + want.len() + " words, " +
          (want.len() - 36) + " past the tile");
}

let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// Tables A and B open with the model fixture words.
if h::rd16(m, 0x2499A) != 0x015F {
    throw "want table A revision";
}
if h::rd16(m, 0x249DA) != 0xABCD {
    throw "want table B revision";
}

// L0: the shared stream from tests/models/tile_model.py, which
// reaches all five arms and ends flush with the tile.
vector(m, "l0",
    [0x80, 0x04, 0x3B, 0x8C, 0x7A, 0xF8, 0x00, 0x43, 0x39, 0x60,
     0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
    [5, 0x02, 10, 0x03, 25, 0x04, 40, 0x05],
    [0x0200, 0x0201, 0x0202, 0x0203, 0x0204, 0x0305, 0x0306, 0x0307,
     0x0308, 0x0471, 0x0300, 0x0300, 0x0300, 0x0300, 0x0300, 0x0400,
     0x0400, 0x0400, 0x044D, 0x044E, 0x044D, 0x044E, 0x044D, 0x044E,
     0x044D, 0x044E, 0x0400, 0x0401, 0x0402, 0x0403, 0x0404, 0x0405,
     0x0406, 0x0407, 0x0552, 0x0400]);

// L1: the two things L0 cannot see, built to order.
//
// A LITERAL WHOSE SEED BIT IS CLEAR. $1A6B2's bcc takes the
// shifted-out bit, so only an odd code writes the accumulator.
// Word 3 is such a literal and words 4 and 5 are the run after
// it, which must continue from $0102 and not restart from the
// literal's own $0007. A port that seeded unconditionally
// passed L0.
//
// AND cls EXACTLY $1000, the top class that still dispatches to
// sis_tilerun. $1A71C compares with bgt, so $1000 belongs to the
// table arm and $1400 to the alternating one; words 6 to 8 are a
// run of sis_tilerun word 4. A port writing `<` instead of `<=`
// passed L0 too, because no code in it sits on the boundary.
vector(m, "l1",
    [0x88, 0x04, 0x0C, 0x01, 0xC0, 0x51, 0x38, 0xD5, 0xB3, 0x0E,
     0x1C, 0x38, 0x70, 0x00, 0x00, 0x00],
    [60, 0x02, 60, 0x03],
    [0x0300, 0x0301, 0x0302, 0x0207, 0x0303, 0x0304, 0x0373, 0x0373,
     0x0373, 0x0371, 0x024D, 0x024E, 0x024D, 0x024E, 0x024E, 0x024D,
     0x024E, 0x024D, 0x0305, 0x0306, 0x0307, 0x0308, 0x0309, 0x030A,
     0x030B, 0x030C, 0x030D, 0x030E, 0x030F, 0x0310, 0x0311, 0x0312,
     0x0313, 0x0314, 0x0315, 0x0316, 0x0317, 0x0318, 0x0319, 0x031A,
     0x031B, 0x031C]);

// L2: the overshoot. A run of eight begins at word 33, so the
// decode writes through word 40 and the bound is never tested
// inside it. Words 36 to 40 are the five past the tile.
vector(m, "l2",
    [0x90, 0x04, 0x38, 0x70, 0xE1, 0xCB, 0x80, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x00, 0x00, 0x00, 0x00],
    [200, 0x06],
    [0x0800, 0x0801, 0x0802, 0x0803, 0x0804, 0x0805, 0x0806, 0x0807,
     0x0808, 0x0809, 0x080A, 0x080B, 0x080C, 0x080D, 0x080E, 0x080F,
     0x0810, 0x0811, 0x0812, 0x0813, 0x0814, 0x0815, 0x0816, 0x0817,
     0x0818, 0x0819, 0x081A, 0x081B, 0x081C, 0x081D, 0x081E, 0x081F,
     0x0820, 0x068A, 0x068A, 0x068A, 0x068A, 0x068A, 0x068A, 0x068A,
     0x068A]);

print("1a668 ok: all five arms, a cleared seed bit, the $1000 class " +
      "boundary, and the overshoot past the tile");
