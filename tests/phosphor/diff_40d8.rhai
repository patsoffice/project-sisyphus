// diff_40d8.rhai - board differential for BIOS $40D8, the operator
// audit counter read.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_40d8.rhai \
//     --machine marblemadness <roms>
//
// The cold-boot init $1464A reads coin and credit state through
// this entry - counters $B and $C, which land in $4003DE and
// $4003DC - so unlike $4790's writes this one has to be MODELLED:
// the cartridge reads the answer back.
//
// WHAT IT DOES. A descriptor table at $795A, two bytes per
// counter, drives everything:
//
//   byte 0  low five bits are the OFFSET from the control block
//           ($401FFC chased), top three bits select the packing
//   byte 1  a secondary index; below $40 it names an extra byte at
//           ctl+$14+index that is appended
//
// The four packings, from the BTST chain at $004148, $004164 and
// $004182 - and note each tests the byte AFTER it was masked with
// $E0, so these are bits 7, 6 and 5 of that mask:
//
//   bit 7   v = (ctl[off] << 8) | ctl[off+1]       a 16-bit value
//   bit 6   v = (ctl[off] << 4) | (ctl[off+1] >> 4)   12-bit high
//   bit 5   v = ((ctl[off] & $F) << 8) + ctl[off+1]   12-bit low
//   none    v = ctl[off]                           a single byte
//
// Then, when byte 1 is below $40, v = (v << 8) | ctl[$14+index].
//
// THREE SPECIAL CASES, all pinned below:
//
//   1. COUNTER $D IS NOT A COUNTER. $0040F2 answers the
//      SIGN-EXTENDED config byte at $1006F and never touches the
//      block. On Marble that byte is $E3, so the answer is
//      negative - $FFFFFFE3 - which a port reading it unsigned
//      would get wrong.
//   2. ABOVE $D ANSWERS -1. $004106's CMP.L with BCC is UNSIGNED,
//      so a negative request is enormous rather than small and
//      also answers -1.
//   3. COUNTER $B IS SHIFTED BACK DOWN. $0041B4 shifts the
//      assembled value right eight for $B alone, which undoes the
//      16-bit packing and leaves just ctl[$0A]. That is the
//      credit counter, and $4442 writes it as a value plus its
//      one's complement, so the high half is a check byte rather
//      than data.
//
// The descriptors themselves are ROM, so this script reads them
// off the board rather than asserting them: what it pins is the
// ARITHMETIC each one drives.

import "mach" as h;

const CTL = 0x401FFC;
const BLK = 0x401E00;
const TAB = 0x795A;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Point the control long at a scratch block and fill it with a
// pattern whose every byte is distinguishable: ctl[i] = i + $10,
// so a wrong offset or a swapped byte shows up as a wrong value
// rather than as a coincidence.
fn stage(m) {
    h::budget(m, 0);
    for j in 0..0x60 {
        h::poke8(m, 0x401E00 + j, j + 0x10);
    }
    h::poke32(m, 0x401FFC, 0x401E00);
    h::arm_trap(m);
}

fn ask(m, n) {
    h::plant(m, 0x401280, 0x40D8, "40d8", 30, [n])
}

// The block byte the pattern puts at an offset.
fn blk(off) {
    off + 0x10
}

// Read a descriptor pair off the ROM table.
fn desc0(m, n) {
    m.read(0, 0x795A + n * 2)
}

fn desc1(m, n) {
    m.read(0, 0x795A + n * 2 + 1)
}

// What the arithmetic above says counter n should answer, built
// from the ROM descriptor and the staged pattern.
fn expect(m, n) {
    let b0 = m.read(0, 0x795A + n * 2);
    let b1 = m.read(0, 0x795A + n * 2 + 1);
    let off = b0 & 0x1F;
    let fmt = b0 & 0xE0;
    let v = off + 0x10;
    let nxt = off + 1 + 0x10;
    if (fmt & 0x80) != 0 {
        v = v * 0x100 + nxt;
    } else if (fmt & 0x40) != 0 {
        v = v * 0x10 + (nxt / 0x10);
    } else if (fmt & 0x20) != 0 {
        v = (v & 0x0F) * 0x100 + nxt;
    }
    if b1 < 0x40 {
        v = v * 0x100 + (0x14 + b1 + 0x10);
    }
    if n == 11 {
        v = v / 0x100;
    }
    v
}

// ---------------- the twelve table-driven counters ----------------

// Counters 0 to $C all come out of the block through the table.
// Driving every one of them against the same derivation pins the
// offsets, all four packings and the appended byte at once: a
// wrong packing for any single counter would disagree here.
for n in 0..13 {
    stage(m);
    let got = ask(m,n);
    want(got, expect(m, n), "40d8 counter " + n);
    vectors += 1;
}

// ---------------- the packings, named ----------------

// Counter $A is the plain 16-bit one: offset $11, so $21 and $22.
stage(m);
want(ask(m,10), 0x2122, "40d8 counter A is a bare 16-bit pair");
vectors += 1;

// Counter 3 is the 12-bit high packing at offset 3, with the
// appended byte for index 3. ($13 << 4) | ($14 >> 4) = $131, then
// append ctl[$14 + 3] = $27.
stage(m);
want(ask(m,3), 0x13127, "40d8 counter 3 packs 12 bits high");
vectors += 1;

// Counter 4 is the 12-bit LOW packing at offset 4: ($14 & $F) <<
// 8 plus $15 = $415, then append ctl[$14 + 4] = $28.
stage(m);
want(ask(m,4), 0x41528, "40d8 counter 4 packs 12 bits low");
vectors += 1;

// Counter 7 has no packing bits at all - a single byte at offset
// $0E - with the appended byte for index 7.
stage(m);
want(ask(m,7), 0x1E2B, "40d8 counter 7 is a single byte plus one");
vectors += 1;

// ---------------- counter $B, the shifted one ----------------

// $B assembles ctl[$0A]/ctl[$0B] as 16 bits then shifts back down,
// so only ctl[$0A] survives. Changing ctl[$0B] alone must not
// move the answer - that byte is $4442's check half, not data.
stage(m);
want(ask(m,11), 0x1A, "40d8 counter B answers just ctl[0A]");
h::poke8(m, BLK + 0x0B, 0x99);
want(ask(m,11), 0x1A, "40d8 counter B ignores the check byte");
h::poke8(m, BLK + 0x0A, 0x77);
want(ask(m,11), 0x77, "40d8 counter B follows ctl[0A]");
vectors += 3;

// Counter $C, next door, is NOT shifted, so it keeps both bytes.
stage(m);
want(ask(m,12), 0x1C1D, "40d8 counter C keeps both of its bytes");
vectors += 1;

// ---------------- counter $D and the bound ----------------

// $D answers the config byte, SIGN-EXTENDED, and never reads the
// block. On Marble the byte is $E3.
stage(m);
let cfg = m.read(0, 0x1006F);
let sext = cfg;
if cfg > 0x7F {
    sext = 0x100000000 - (0x100 - cfg);
}
want(ask(m,13), sext, "40d8 counter D answers the sign-extended config");
vectors += 1;

// Zeroing the whole block must not change it.
stage(m);
for j in 0..0x60 {
    h::poke8(m, BLK + j, 0);
}
want(ask(m,13), sext, "40d8 counter D does not read the block");
vectors += 1;

// $E is the first refusal, and the compare is UNSIGNED so a
// negative request is far past the bound rather than short of it.
stage(m);
want(ask(m,14), 0xFFFFFFFF, "40d8 counter E answers -1");
want(ask(m,0xFF), 0xFFFFFFFF, "40d8 a large request answers -1");
want(ask(m,0xFFFFFFFF), 0xFFFFFFFF,
     "40d8 a negative request is unsigned, so also -1");
vectors += 3;

// ---------------- the control long is chased ----------------

// Moving the block moves every answer, which is what makes ctl a
// field in the port rather than a constant.
h::budget(m, 0);
for j in 0..0x60 {
    h::poke8(m, 0x401E80 + j, j + 0x50);
}
h::poke32(m, 0x401FFC, 0x401E80);
h::arm_trap(m);
want(ask(m,10), 0x6162, "40d8 follows the control long to a new block");
vectors += 1;

print("diff_40d8 ok: " + vectors + " vectors");
