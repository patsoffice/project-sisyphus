// diff_18a1e.rhai - ROM-vs-C differential for the $18A1E
// triplet packer, ported as sis_textpos. Stages a record, calls
// the entry, then asserts the published words and the packed
// long. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_18a1e.rhai \
//     --machine marblemadness <roms>
//
// The record is three words at +0, +2 and +4, a packed long at
// +6, and a gate byte at +$0A. When that byte is not -1 the
// entry publishes the first two words to $400690 and $400692 and
// packs the long; a -1 byte returns with nothing touched.
//
// The packed long is the same shape $13334 builds (see
// diff_13334.rhai): the high word is the published pair's
// difference plus $88, the low word is the third word plus the
// $40097E global plus $54, minus the pair's mean, where the mean
// is an arithmetic shift of the sum of the two sign-extended
// words.
//
// The gate is an equality against -1, not a sign test, so a
// byte of $80 passes it. P4 pins that.

import "mach" as h;

const REC = 0x400900;
const G690 = 0x400690;
const G692 = 0x400692;
const G97E = 0x40097E;

fn s16(v) {
    if v > 0x7FFF { return v - 0x10000; }
    v
}

fn check(m, label, gate, w0, w1, w2, g97e, acts) {
    for i in 0..16 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke16(m, 0x400900, w0);
    h::poke16(m, 0x400900 + 2, w1);
    h::poke16(m, 0x400900 + 4, w2);
    h::poke32(m, 0x400900 + 6, 0x5A5A5A5A);
    h::poke8(m, 0x400900 + 0x0A, gate);
    h::poke16(m, 0x400690, 0x1111);
    h::poke16(m, 0x400692, 0x1111);
    h::poke16(m, 0x40097E, g97e);

    h::plant(m, 0x401280, 0x18A1E, label, 30, [0x400900]);

    if !acts {
        if h::rd16(m, 0x400690) != 0x1111 ||
            h::rd16(m, 0x400692) != 0x1111 ||
            h::rd32(m, 0x400900 + 6) != 0x5A5A5A5A {
            throw label + ": acted with the gate set to -1";
        }
        return;
    }

    if h::rd16(m, 0x400690) != w0 {
        throw label + ": $400690 want " + w0 + " got " +
            h::rd16(m, 0x400690);
    }
    if h::rd16(m, 0x400692) != w1 {
        throw label + ": $400692 want " + w1 + " got " +
            h::rd16(m, 0x400692);
    }
    let hi = (s16(w1) - s16(w0) + 0x88) & 0xFFFF;
    let mean = (s16(w0) + s16(w1)) >> 1;
    let lo = (s16(w2) + s16(g97e) + 0x54 - mean) & 0xFFFF;
    let want = (hi << 16) | lo;
    if h::rd32(m, 0x400900 + 6) != want {
        throw label + ": packed long want " + want + " got " +
            h::rd32(m, 0x400900 + 6);
    }
}

// BOTH LEGS. $18A1E and $189E2 are substituted, so a run on the
// stock set compares Atari's code with itself; each vector below
// is driven once on Atari's image and once on ours.
fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported {
        mm.load_elf("build/rom3.elf");
    }
    mm
}

let vectors = 0;

for pass in 0..2 {
let m = leg(pass == 1);
let tag = if pass == 1 { "-mod" } else { "" };
h::arm_trap(m);

// P0: a plain triplet.
check(m, "18a1e" + tag, 0, 0x40, 0x60, 0x10, 0x40, true);

// P1: zero everywhere, leaving the constants.
check(m, "18a1e-zero" + tag, 0, 0, 0, 0, 0, true);

// P2: negative words, through the difference and the mean.
check(m, "18a1e-neg" + tag, 1, 0xFFC0, 0xFFE0, 0, 0, true);

// P3: the mean's shift is arithmetic, so an odd negative sum
// rounds towards minus infinity.
check(m, "18a1e-odd" + tag, 1, 0xFFFF, 0, 0, 0, true);

// P4: the gate is an equality against -1, so $80 still acts.
check(m, "18a1e-gate80" + tag, 0x80, 0x40, 0x60, 0, 0, true);
check(m, "18a1e-gate7f" + tag, 0x7F, 0x40, 0x60, 0, 0, true);

// P5: only -1 stops it.
check(m, "18a1e-gateff" + tag, 0xFF, 0x40, 0x60, 0, 0, false);

// P6: the $40097E global lands in the low word.
check(m, "18a1e-g97e" + tag, 0, 0x40, 0x60, 0, 0x100, true);

vectors += 8;
}

print("diff_18a1e: " + vectors +
      " vectors ok across two legs");
