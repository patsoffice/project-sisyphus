// diff_26e14.rhai - ROM-vs-C differential for the $26E14
// display cursor seeder. Stages the $4003AE page bit, the
// read page streams, and garbage over the write page,
// calls the entry with the long argument, then asserts
// the page register, the advanced cursors, and the
// replayed words. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26e14.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every cell the
// leaf reads (the $4003AE word and the read page) plus
// garbage over every cell it writes (the $4003B0 word,
// the four cursors, and the write page). $26E14 takes one
// long argument at 4(SP): the caller pushes the full
// $400000 word, and only the low 16 bits survive the
// shift.
//
// NOTE (coverage): E0 reads low and writes high with an
// identity pack, stopping at the k=3 match; E1 reads high
// and writes low with a +$40 pack across the full 60,
// including one $C000-pen word; E2 pins the negative
// shift wrapping through the word; E3 carries into bits 14
// and 15 and is the only case that reads the x and
// attribute streams back.
//
// NO HOST TEST STANDS BESIDE THIS, and the line claiming
// one was stale: sis_mobram is a HARD cell with no typed
// storage, so a host test would need the image to span
// $A02FFF. It would also only compare the C with
// expectations written here, which is what this file
// already does against ATARI'S ROM. Four vectors, and a
// teeth run that breaks the port fourteen ways and watches
// all fourteen fail, is the check.

import "mach" as h;

// THE SUBSTITUTED IMAGE, not the one --machine bound. Without this the
// script drives the stock set and compares Atari with Atari, which
// passes whatever the port does; tools/audit.py fails any differential
// for a substituted routine that lacks it. This file was dormant and
// exempt until $26E14 was ported.
let m = open_lenient("marblemadness", "build/romset-mod");

// Stage garbage in the $4003B0 word and the four cursors.
fn dirty(m) {
    h::poke16(m, 0x4003B0, 0x5A5A);
    h::poke32(m, 0x400402, 0xA5A5A5A5);
    h::poke32(m, 0x4003F6, 0xA5A5A5A5);
    h::poke32(m, 0x4003FE, 0xA5A5A5A5);
    h::poke32(m, 0x4003FA, 0xA5A5A5A5);
}

// Call the $26E14 entry with the long argument.
fn call_26e14(m, param) {
    h::plant(m, 0x401280, 0x26E14, "26e14", 300, [param]);
}

h::arm_trap(m);

// E0: ae 0 reads low, writes high, param 0, match at k=3.
dirty(m);
h::poke16(m, 0x4003AE, 0);
for k in 0..60 {
    h::poke16(m, 0xA02000 + k * 2, 0x2000 + k);
    h::poke16(m, 0xA02000 + 0x180 + k * 2, 3);
    h::poke16(m, 0xA02200 + k * 2, 0xAAAA);
    h::poke16(m, 0xA02200 + 0x180 + k * 2, 0xAAAA);
}
call_26e14(m, 0);
if h::rd16(m, 0x4003B0) != 8 {
    throw "e0: b0";
}
if h::rd32(m, 0x400402) != 0xA02388 {
    throw "e0: c402";
}
if h::rd32(m, 0x4003F6) != 0xA02208 {
    throw "e0: cf6";
}
if h::rd16(m, 0xA02200) != 0x2000 {
    throw "e0: first";
}
if h::rd16(m, 0xA02206) != 0x2003 {
    throw "e0: third";
}
if h::rd16(m, 0xA02386) != 3 {
    throw "e0: s3";
}
print("e0 ok");

// E1: ae 8 reads high, writes low, param 2, full 60.
dirty(m);
h::poke16(m, 0x4003AE, 8);
for k in 0..60 {
    h::poke16(m, 0xA02000 + k * 2, 0xAAAA);
    h::poke16(m, 0xA02000 + 0x180 + k * 2, 0xAAAA);
    if k == 5 {
        h::poke16(m, 0xA02200 + k * 2, 0xC123);
    } else {
        h::poke16(m, 0xA02200 + k * 2, 0x1000 + k);
    }
    h::poke16(m, 0xA02200 + 0x180 + k * 2, 0x7FFF);
}
call_26e14(m, 2);
if h::rd16(m, 0x4003B0) != 0 {
    throw "e1: b0";
}
if h::rd32(m, 0x4003F6) != 0xA02078 {
    throw "e1: cf6";
}
for k in 0..60 {
    let w = h::rd16(m, 0xA02200 + k * 2);
    let want = ((w + 64) & 0x3FFF) | (w & 0xC000);
    if h::rd16(m, 0xA02000 + k * 2) != want {
        throw "e1: word " + k;
    }
}
print("e1 ok");

// E2: ae 8, param -4 wraps through the word, match at k=0.
dirty(m);
h::poke16(m, 0x4003AE, 8);
for k in 0..60 {
    h::poke16(m, 0xA02200 + k * 2, 0x1000);
    h::poke16(m, 0xA02200 + 0x180 + k * 2, 0);
}
call_26e14(m, 0xFFFFFFFC);
if h::rd16(m, 0xA02000) != 0x0F80 {
    throw "e2: first";
}
if h::rd32(m, 0x4003F6) != 0xA02002 {
    throw "e2: cf6";
}
print("e2 ok");

// E3: ae 0 reads low, writes high, param 2. THE ARMS THE OTHER THREE
// MISS, and a teeth run is what named them. E0, E1 and E2 never put a y
// near the top of the position field and never look at the x or
// attribute streams at all, so TWO deliberate breaks passed all three:
// widening `& $3FFF` to `& $FFFF`, and crossing the x and attribute
// cursors. Neither is a port bug and both were a vacuous window.
//
// The y values are chosen to carry INTO bits 14 and 15 across all four
// combinations of the pen bits, which is the only way the mask shows:
// $3FF0 + $40 reaches $4030 with the pen bits clear, so masking takes
// bit 14 back off and not masking leaves it on. $C123 in E1 could never
// show it, because its pen bits are already set and the or puts back
// exactly what the mask removed.
dirty(m);
h::poke16(m, 0x4003AE, 0);
let ys = [0x3FF0, 0x7FF0, 0xBFF0, 0xFFF0, 0x0010, 0x1234];
for k in 0..6 {
    h::poke16(m, 0xA02000 + k * 2, ys[k]);
    h::poke16(m, 0xA02000 + 0x80 + k * 2, 0xA000 + k);
    h::poke16(m, 0xA02000 + 0x100 + k * 2, 0xB000 + k);
    if k == 5 {
        h::poke16(m, 0xA02000 + 0x180 + k * 2, 5);
    } else {
        h::poke16(m, 0xA02000 + 0x180 + k * 2, 0x7FFF);
    }
    // Garbage over every word the call is expected to overwrite, so a
    // stream it never touches reads $DEAD rather than a stale pass.
    h::poke16(m, 0xA02200 + k * 2, 0xDEAD);
    h::poke16(m, 0xA02200 + 0x80 + k * 2, 0xDEAD);
    h::poke16(m, 0xA02200 + 0x100 + k * 2, 0xDEAD);
    h::poke16(m, 0xA02200 + 0x180 + k * 2, 0xDEAD);
}
call_26e14(m, 2);
for k in 0..6 {
    let w = ys[k];
    let want = ((w + 64) & 0x3FFF) | (w & 0xC000);
    if h::rd16(m, 0xA02200 + k * 2) != want {
        throw "e3: y " + k;
    }
    if h::rd16(m, 0xA02200 + 0x80 + k * 2) != 0xA000 + k {
        throw "e3: attr " + k;
    }
    if h::rd16(m, 0xA02200 + 0x100 + k * 2) != 0xB000 + k {
        throw "e3: x " + k;
    }
}
// The terminator is COPIED and then tested, so it is in the write bank.
if h::rd16(m, 0xA0238A) != 5 {
    throw "e3: seq term";
}
if h::rd32(m, 0x4003F6) != 0xA0220C {
    throw "e3: cf6";
}
if h::rd32(m, 0x4003FA) != 0xA0228C {
    throw "e3: cfa";
}
if h::rd32(m, 0x4003FE) != 0xA0230C {
    throw "e3: cfe";
}
if h::rd32(m, 0x400402) != 0xA0238C {
    throw "e3: c402";
}
print("e3 ok");
