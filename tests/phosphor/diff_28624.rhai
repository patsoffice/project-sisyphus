// diff_28624.rhai - ROM-vs-C differential for the $28624 score
// uploader. Stages the slot block, the count word, the request
// byte, and the $40041C descriptor with its field, calls the
// entry, then asserts the field each requested slot left behind
// and the cleared request byte. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28624.rhai \
//     --machine marblemadness <roms>
//
// The entry walks the stride-$E2 slots at $400018 while the
// counter differs from the count word at $400396, and for each
// slot whose request bit is set in the byte at $40039C it hands
// the +0xBC score long to $28E3C with flags 2, row 2, width 7
// and a column from the live ROM table at $23D3A. Then it
// clears the request byte.
//
// Every slot formats into the one shared field, so only the last
// requested slot's digits survive the call. That is what the
// cases below assert, which is why each one names which slot is
// expected to write last.
//
// Three ROM details the cases pin. The counter is a byte but the
// loop compares it sign-extended against a word, so the count
// has to land in -128..127 or the ROM spins; S3 stops at 0 for
// no iterations at all. The request byte is sign-extended to a
// long before the bit mask, so a set bit 7 reads as every bit
// from 7 up being set, which S4 pins by requesting slot 0 with
// $80 and seeing no write. The shift is an ASL.L by a byte
// count, zero at 32 and above.
//
// Table bytes read live at $23D3A: slot 0 gives $03, slot 1
// gives $20.

import "mach" as h;

const SLOTS = 0x400018;
const STRIDE = 0xE2;
const COUNT = 0x400396;
const FLAG = 0x40039C;
const DESC = 0x40041C;
const FIELD = 0x400980;
const SENT = 0x7E;

fn stage(m, count, flag, s0, s1) {
    h::poke8(m, 0x40041C, 0x7E);
    h::poke8(m, 0x40041C + 1, 0x7E);
    h::poke32(m, 0x40041C + 2, 0x400980);
    h::poke8(m, 0x40041C + 6, 0x7E);
    h::poke32(m, 0x40041C + 8, 0x40041C);
    for i in 0..24 {
        h::poke8(m, 0x400980 + i, 0x7E);
    }
    h::poke16(m, 0x400396, count);
    h::poke8(m, 0x40039C, flag);
    h::poke32(m, 0x400018 + 0xBC, s0);
    h::poke32(m, 0x400018 + 0xE2 + 0xBC, s1);
    h::poke16(m, 0x401F00, 0);
    h::poke16(m, 0x401F3A, 0);
    h::poke16(m, 0x401F42, 0);
}

// `want` is the field the last requested slot leaves, or an
// empty list to assert the field was never written.
fn check(m, label, count, flag, s0, s1, wx, want) {
    stage(m, count, flag, s0, s1);
    h::plant(m, 0x401280, 0x28624, label, 300, []);
    if want.len() == 0 {
        if m.read(0, 0x400980) != 0x7E {
            throw label + ": field written with no request";
        }
    } else {
        for i in 0..want.len() {
            let got = m.read(0, 0x400980 + i);
            if got != want[i] {
                throw label + ": field byte " + i + " want " + want[i] +
                    " got " + got;
            }
        }
        if m.read(0, 0x400980 + want.len()) != 0 {
            throw label + ": field not NUL ended at " + want.len();
        }
        if m.read(0, 0x40041C) != wx {
            throw label + ": column want " + wx + " got " +
                m.read(0, 0x40041C);
        }
        if m.read(0, 0x40041C + 1) != 2 {
            throw label + ": row want 2 got " + m.read(0, 0x40041C + 1);
        }
    }
    if m.read(0, 0x40039C) != 0 {
        throw label + ": request byte not cleared";
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $28624 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// S0: slot 0 only. Flags 2 left-aligns and terminates at the
// first pad space, but the separators still land: bit 0 of the
// flags is what suppresses those, and 2 does not set it. Column
// $03 from the table.
check(m, "28624-s0", 2, 0x01, 1234, 9999, 0x03,
      [0x31, 0x2C, 0x32, 0x33, 0x34]);

// S1: slot 1 only, column $20.
check(m, "28624-s1", 2, 0x02, 1234, 9999, 0x20,
      [0x39, 0x2C, 0x39, 0x39, 0x39]);

// S2: both requested, so slot 1 writes last and wins the shared
// field, and its column is the one left staged.
check(m, "28624-both", 2, 0x03, 1234, 9999, 0x20,
      [0x39, 0x2C, 0x39, 0x39, 0x39]);

// S3: a zero count runs no iterations at all, yet still clears
// the request byte.
check(m, "28624-none", 0, 0x03, 1234, 9999, 0, []);

// S4: bit 7 set sign-extends to a long of ones from bit 7 up,
// which does not include bit 0, so slot 0 is not requested and
// with a count of 1 nothing writes.
check(m, "28624-sign", 1, 0x80, 1234, 9999, 0, []);

// S5: a seven digit score fills the width exactly.
check(m, "28624-wide", 1, 0x01, 1234567, 0, 0x03,
      [0x31, 0x2C, 0x32, 0x33, 0x34, 0x2C, 0x35, 0x36, 0x37]);

print("28624 ok: per-slot columns, shared field, sign extension");
