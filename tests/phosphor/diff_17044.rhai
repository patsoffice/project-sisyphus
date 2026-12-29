// diff_17044.rhai - ROM-vs-C differential for $17044, the title
// logo stamp, ported as sis_title_stamp. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_17044.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and
// every vector below passes with sis_title_stamp deleted.
//
// Six rows of twenty words from $19F04 into the playfield at
// $A00116, with $58 added after each row so the destination steps a
// whole 128-byte playfield row while writing only 40 of its bytes.
//
// THE EXPECTED WORDS ARE READ FROM THE ROM AT RUN TIME, not written
// out here. $19F04 is ordinary cartridge ROM and not the Slapstic
// window, so both legs can read it; a transcribed copy here would
// only prove this file agrees with itself.
//
// THERE IS NO VECTOR FOR THE TABLE'S SHAPE, and that is deliberate.
// One stood here asserting that row 0 repeats an edge tile between
// two different corners, which is true of the data - but j0 compares
// all 120 words against the ROM, so nothing can break the shape
// without breaking j0 first. No edit makes it fail on its own, so it
// was removed rather than left reading as coverage. The teeth agree:
// generating ascending codes instead of copying is caught by j0 at
// "118 of 120 words wrong, first at index 2", which is also the
// measurement that the run ascends for exactly two words.
//
// WHAT THE 88 UNWRITTEN BYTES ARE FOR. The gap between rows is the
// whole of the row-stride claim: a port that advanced by 40 and not
// 128 would lay six rows contiguously and every one of them would
// still hold the right words. J2 is the vector that separates those
// two, by sentinelling the gaps and reading them back.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

const SRC = 0x19F04;
const DST = 0xA00116;
const SENTINEL = 0x5A5A;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Fill the six rows the stamp crosses, gaps included, with a value
// the table never holds, then run the routine.
fn stamp(m) {
    h::budget(m, 0);
    h::arm_trap(m);
    for r in 0..6 {
        for i in 0..64 {
            h::poke16(m, 0xA00116 + r * 128 + i * 2, 0x5A5A);
        }
    }
    h::plant(m, 0x401280, 0x17044, "17044", 200, []);
}

stamp(m);

// J0: every one of the 120 words lands, at the row stride of 128.
let bad = 0;
let first = -1;
for r in 0..6 {
    for c in 0..20 {
        let exp = h::rd16(m, SRC + (r * 20 + c) * 2);
        let got = h::rd16(m, DST + r * 128 + c * 2);
        if got != exp {
            bad += 1;
            if first < 0 { first = r * 20 + c; }
        }
    }
}
if bad != 0 {
    throw "j0 " + bad + " of 120 words wrong, first at index " + first;
}
vectors += 1;
print("j0 ok: 120 words");

// J2: the 88 bytes after each row's 40 are NOT written. This is the
// row stride, and nothing in j0 can see it.
let touched = 0;
for r in 0..6 {
    for i in 20..64 {
        if h::rd16(m, 0xA00116 + r * 128 + i * 2) != SENTINEL {
            touched += 1;
        }
    }
}
if touched != 0 {
    throw "j2 " + touched + " byte-pairs in the row gaps were written";
}
vectors += 1;
print("j2 ok: the gaps are untouched");

// J3: and it stops after six rows, so the seventh is still the
// sentinel. A count of 7 writes 20 words over the top of it.
h::budget(m, 0);
for i in 0..20 {
    h::poke16(m, 0xA00116 + 6 * 128 + i * 2, 0x5A5A);
}
h::plant(m, 0x401280, 0x17044, "17044 again", 200, []);
let over = 0;
for i in 0..20 {
    if h::rd16(m, 0xA00116 + 6 * 128 + i * 2) != SENTINEL { over += 1; }
}
if over != 0 {
    throw "j3 a seventh row was written: " + over + " words";
}
vectors += 1;
print("j3 ok: six rows and no more");

// J4: the word BEFORE the start is untouched too, which pins the
// $116 and not a base rounded down to the row.
h::budget(m, 0);
h::poke16(m, DST - 2, SENTINEL);
h::plant(m, 0x401280, 0x17044, "17044 third", 200, []);
want(h::rd16(m, DST - 2), SENTINEL, "j4 nothing before $A00116");
vectors += 1;
print("j4 ok");

print("diff_17044 ok: " + vectors + " vectors");
