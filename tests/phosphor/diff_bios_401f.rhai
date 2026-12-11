// diff_bios_401f.rhai - ROM-vs-C differential for the three BIOS
// services $10504 reaches at $3F3E, $4008 and $43D6. Stages the
// BIOS-owned cells at the top of the shared 8 KB work RAM, calls
// each entry, then asserts the value it answers and every cell it
// writes. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_bios_401f.rhai \
//     --machine marblemadness <roms>
//
// Like diff_bios_3874.rhai and diff_bios_3784.rhai this pins BIOS
// code rather than cartridge code, and for the same reason:
// src/bios.c models these three, so the model has to agree with
// the board. They earn modelling where the $2572/$3520 blitters do
// not, because their whole effect lands in RAM the cartridge reads
// back - no video, no sound, no BIOS ROM tables.
//
// The low jump table is NOT a table of addresses: each slot holds
// a six-byte "jmp", so the cartridge's "jsr (a4)" with a4 = $142
// executes the trampoline. $118, $230 and $236 reach $2678, $4008
// and $3F3E; $1BA reaches $43D6.
//
// Every address staged below lies inside $400000-$401FFF, and the
// descriptor record is parked at $401E00, under the BIOS slice.

import "mach" as h;

const CTL = 0x401FFC;
const REC = 0x401E00;
const CRED = 0x401FF7;
const SPARE = 0x401FF5;
const TICKS = 0x401FF8;
const STAMP = 0x401F82;
const FLAGS = 0x401F81;

let vectors = 0;

// The descriptor $3F3E chases, with the +$0A/+$0B pair.
fn stage_desc(m, v, chk) {
    h::budget(m, 1);
    for j in 0..0x20 {
        h::poke8(m, 0x401E00 + j, 0);
    }
    h::poke32(m, 0x401FFC, 0x401E00);
    h::poke8(m, 0x401E00 + 0x0A, v);
    h::poke8(m, 0x401E00 + 0x0B, chk);
    h::arm_trap(m);
}

// A0: the classifier. $3F62 is a bcs, so the branch is taken
// BELOW the $E0 bound and that is the path computing (v & 3) + 1;
// $E0 and over fall through to 0. A pair that is not a one's
// complement is forced to 0 first and so answers 1, whatever the
// first byte was.
for c in [[0x00, 0xFF, 1], [0x01, 0xFE, 2], [0x02, 0xFD, 3],
          [0x03, 0xFC, 4], [0xDF, 0x20, 4], [0x7F, 0x80, 4],
          [0xE0, 0x1F, 0], [0xFF, 0x00, 0], [0xE3, 0x00, 1]] {
    stage_desc(m, c[0], c[1]);
    let got = h::plant(m, 0x401280, 0x3F3E, "3f3e", 30, []);
    if got != c[2] {
        throw "3f3e +$0A " + c[0] + " +$0B " + c[1] + ": want " +
            c[2] + " got " + got;
    }
    vectors += 1;
}

// A1: the credit spend. A descriptor at or over the bound makes
// the classifier answer 0, and then nothing is charged and it
// still answers 1 - that is the first case. The rest stage a pair
// under the bound so the charge runs. $80 in the first byte counts
// toward the total and IS decremented: $403E is tst.b then bls,
// and tst.b clears the carry, so the test is against zero.
//
// +$0A, +$0B, cred, spare, n, want ret, want cred, want spare
for c in [[0xE0, 0x1F, 5, 5, 3, 1, 5, 5],
          [0x00, 0xFF, 5, 0, 3, 1, 2, 0],
          [0x00, 0xFF, 2, 5, 4, 1, 0, 3],
          [0x00, 0xFF, 1, 1, 5, 0, 1, 1],
          [0x00, 0xFF, 0x80, 0x7F, 3, 1, 0x7D, 0x7F],
          [0x00, 0xFF, 5, 5, 0, 1, 5, 5]] {
    stage_desc(m, c[0], c[1]);
    h::poke8(m, 0x401FF7, c[2]);
    h::poke8(m, 0x401FF5, c[3]);
    h::arm_trap(m);
    let got = h::plant(m, 0x401280, 0x4008, "4008", 30, [c[4]]);
    if got != c[5] {
        throw "4008 spend " + c[4] + " from " + c[2] + "/" + c[3] +
            ": want " + c[5] + " got " + got;
    }
    if m.read(0, 0x401FF7) != c[6] {
        throw "4008 spend " + c[4] + ": cred is " +
            m.read(0, 0x401FF7) + " want " + c[6] +
            " - the first byte is spent while NON-ZERO";
    }
    if m.read(0, 0x401FF5) != c[7] {
        throw "4008 spend " + c[4] + ": spare is " +
            m.read(0, 0x401FF5) + " want " + c[7];
    }
    vectors += 3;
}

// A2: the elapsed-time accounting. The OLD flag byte picks which
// of the three counters take the gap; the third always does. The
// new byte is latched afterwards, so it cannot affect this call.
//
// now, stamp, old, new, want c1, want c2, want c3
for c in [[0x100, 0x40, 0x00, 0x03, 7, 8, 0xC9],
          [0x100, 0x40, 0x01, 0x00, 0xC7, 8, 0xC9],
          [0x100, 0x40, 0x02, 0x00, 7, 0xC8, 0xC9],
          [0x100, 0x40, 0x03, 0x00, 0xC7, 0xC8, 0xC9],
          [0x100, 0x100, 0x03, 0x00, 7, 8, 9]] {
    h::budget(m, 1);
    h::poke32(m, 0x401FF8, c[0]);
    h::poke32(m, 0x401F82, c[1]);
    h::poke32(m, 0x401F82 + 4, 7);
    h::poke32(m, 0x401F82 + 8, 8);
    h::poke32(m, 0x401F82 + 12, 9);
    h::poke8(m, 0x401F81, c[2]);
    h::arm_trap(m);
    let got = h::plant(m, 0x401280, 0x43D6, "43d6", 30, [c[3]]);
    if got != 0x401F86 {
        throw "43d6: answered " + got + " want $401F86, the first " +
            "counter's address";
    }
    if h::rd32(m, 0x401F82) != c[0] {
        throw "43d6: the stamp is " + h::rd32(m, 0x401F82) +
            " want the tick count " + c[0];
    }
    for k in [[4, c[4]], [8, c[5]], [12, c[6]]] {
        if h::rd32(m, 0x401F82 + k[0]) != k[1] {
            throw "43d6 old flags " + c[2] + ": counter at +" +
                k[0] + " is " + h::rd32(m, 0x401F82 + k[0]) +
                " want " + k[1];
        }
    }
    if m.read(0, 0x401F81) != c[3] {
        throw "43d6: the new flag byte was not latched";
    }
    vectors += 6;
}

h::check_clean(m, "bios_401f");
print("bios 401f ok: " + vectors + " vectors - $3F3E's complement " +
      "check and its bcs bound, $4008's spend-while-non-zero loop " +
      "and two-byte split, and $43D6's old-flag accumulation");
