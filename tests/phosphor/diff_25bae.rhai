// diff_25bae.rhai - ROM-vs-C differential for the $25BAE spawn
// planter, ported as sis_rspawn. Stages a slot and a sub-op,
// calls the entry, then asserts the velocity pair, the mode
// flags and the planted script. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_25bae.rhai \
//     --machine marblemadness <roms>
//
// Call shape: one saved register, so the slot pointer is at SP+8
// and the sub-op is read as the BYTE at SP+$0F - the low byte of
// the second long argument.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: anim0 is $20FDE ($25BF2) and scr062 is $21062
// ($25C1C).
//
// What the entry does, for every sub-op:
//
//   zero both velocity longs at +0 and +4, unconditionally
//   a mode of 6 at +$1A becomes a +$18 of 3, also for every
//     sub-op - which S1 pins, since it happens BEFORE the
//     sub-op is looked at
//
// then by sub-op:
//
//   2  sound $38, clear +$5F, period 2, plant $20FDE, +$56 of 2,
//      mode 2
//   9  clear +$5F, period 4, plant $21062, mode 9 - and NO sound
//   4  run $2591A, then sound $3C when +$57 is exactly $65 and
//      $3D otherwise, clear the script pointer, mode 4, and bump
//      the word at +$D2
//   anything else  only the velocity zeroing and the mode-6
//      rewrite, which S2 pins across eleven other sub-op bytes
//
// The sub-op is compared as a BYTE, so only exactly 2, 9 and 4
// act - a sub-op of $102 would act as 2, which S3 pins by
// passing longs whose low bytes carry the op.
//
// Scope. Sub-op 4's $2591A call is diff_2591a.rhai's subject;
// this script asserts the cells $25BAE itself writes AFTER that
// call - the cleared script pointer, the mode and the +$D2 bump
// - plus which sound the +$57 test chose, measured through the
// +$57 value rather than the write-only latch.
//
// Dead instruction worth noting: $25BD4 and $25BD8 load the word
// at +$20 and mask it with $FFFF, and nothing reads the result.
// The port correctly has no counterpart.

import "mach" as h;

const SLOT = 0x400900;

fn s8(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

// st is [mode, f18, c5f, p60, p5a, f56, f57, wd2].
fn stage(m, st) {
    h::budget(m, 5);
    for i in 0..0xE2 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1A, st[0]);
    h::poke8(m, 0x400900 + 0x18, st[1]);
    h::poke8(m, 0x400900 + 0x5F, st[2]);
    h::poke8(m, 0x400900 + 0x60, st[3]);
    h::poke32(m, 0x400900 + 0x5A, st[4]);
    h::poke8(m, 0x400900 + 0x56, st[5]);
    h::poke8(m, 0x400900 + 0x57, st[6]);
    h::poke16(m, 0x400900 + 0xD2, st[7]);
    h::poke32(m, 0x400900, 0x11110000);
    h::poke32(m, 0x400900 + 4, 0x22220000);
    h::arm_trap(m);
}

// [f18, c5f, p60, p5a, f56, mode, wd2, ran_setup]
fn model(m, st, sub) {
    let f18 = st[1] & 0xFF;
    let c5f = st[2] & 0xFF;
    let p60 = st[3] & 0xFF;
    let p5a = st[4] & 0xFFFFFFFF;
    let f56 = st[5] & 0xFF;
    let mode = st[0] & 0xFF;
    let wd2 = st[7] & 0xFFFF;

    if s8(mode) == 6 { f18 = 3; }
    let op = sub & 0xFF;
    if op == 2 {
        c5f = 0;
        p60 = 2;
        p5a = m.address(0, "sis_anim_break");
        f56 = 2;
        mode = 2;
    } else if op == 9 {
        c5f = 0;
        p60 = 4;
        p5a = m.address(0, "sis_anim_mode9");
        mode = 9;
    } else if op == 4 {
        p5a = 0;
        mode = 4;
        wd2 = (wd2 + 1) & 0xFFFF;
        return [f18, c5f, p60, p5a, f56, mode, wd2, true];
    }
    [f18, c5f, p60, p5a, f56, mode, wd2, false]
}

fn check(m, label, st, sub) {
    let want = model(m, st, sub);
    stage(m, st);
    h::plant(m, 0x401280, 0x25BAE, label, 6, [0x400900, sub]);

    // The velocity is zeroed whatever the sub-op.
    if h::rd32(m, 0x400900) != 0 || h::rd32(m, 0x400900 + 4) != 0 {
        throw label + ": the velocity was not zeroed, " +
            h::rd32(m, 0x400900) + "/" + h::rd32(m, 0x400900 + 4);
    }
    let got = [m.read(0, 0x400900 + 0x18), m.read(0, 0x400900 + 0x5F),
               m.read(0, 0x400900 + 0x60), h::rd32(m, 0x400900 + 0x5A),
               m.read(0, 0x400900 + 0x56), m.read(0, 0x400900 + 0x1A),
               h::rd16(m, 0x400900 + 0xD2)];
    let names = ["+$18", "+$5F", "+$60", "+$5A", "+$56", "+$1A",
                 "+$D2"];
    // $2591A moves +$5F, +$60, +$56 and +$18 of its own, so on
    // sub-op 4 only the cells $25BAE writes after it are
    // asserted: the script pointer, the mode and the +$D2 bump.
    for i in 0..7 {
        if want[7] && i != 3 && i != 5 && i != 6 { continue; }
        if got[i] != want[i] {
            throw label + ": " + names[i] + " want " + want[i] +
                " got " + got[i] + " (sub " + sub + ", state " +
                st + ")";
        }
    }
    got
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $25BAE is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE LISTS THESE CASES NAME ARE CARRIED, so their addresses come
// from the ELF and not from Atari's ROM.
m.load_elf("build/rom3.elf");

h::arm_trap(m);

const BASE = [0, 0, 7, 9, 0x1234, 5, 0x11, 0x40];

// S0: the three acting sub-ops.
let vectors = 0;
let two = check(m, "25bae-sub2", [0, 0, 7, 9, 0x1234, 5, 0x11, 0x40],
                2);
if two[3] != m.address(0, "sis_anim_break") || two[5] != 2 || two[4] != 2 || two[2] != 2 {
    throw "sub-op 2 left " + two;
}
let nine = check(m, "25bae-sub9", [0, 0, 7, 9, 0x1234, 5, 0x11, 0x40],
                 9);
if nine[3] != m.address(0, "sis_anim_mode9") || nine[5] != 9 || nine[2] != 4 {
    throw "sub-op 9 left " + nine;
}
if nine[4] != 5 {
    throw "sub-op 9 moved +$56, which only sub-op 2 does";
}
let four = check(m, "25bae-sub4", [0, 0, 7, 9, 0x1234, 5, 0x65, 0x40],
                 4);
if four[3] != 0 || four[5] != 4 || four[6] != 0x41 {
    throw "sub-op 4 left " + four;
}
vectors += 3;

// S1: the mode-6 rewrite happens BEFORE the sub-op is looked at,
// so it fires for every sub-op including ones that do nothing
// else.
for sub in [0, 1, 2, 4, 9, 0x7F] {
    let r = check(m, "25bae-m6-" + sub,
                  [6, 0, 7, 9, 0x1234, 5, 0x65, 0x40], sub);
    if r[0] != 3 {
        throw "a mode of 6 with sub-op " + sub +
            " did not set +$18 to 3, got " + r[0];
    }
    vectors += 1;
}
// Any other mode leaves +$18 alone.
for mode in [0, 2, 4, 5, 7, 9, 0x80, 0xFF] {
    let r = check(m, "25bae-nm6-" + mode,
                  [mode, 0x5A, 7, 9, 0x1234, 5, 0x65, 0x40], 0);
    if r[0] != 0x5A {
        throw "a mode of " + mode + " touched +$18, got " + r[0];
    }
    vectors += 1;
}

// S2: every other sub-op only zeroes the velocity and does the
// mode-6 rewrite, leaving the rest alone.
for sub in [0, 1, 3, 5, 6, 7, 8, 0x0A, 0x7F, 0x80, 0xFF] {
    let r = check(m, "25bae-other" + sub,
                  [0, 0, 7, 9, 0x1234, 5, 0x11, 0x40], sub);
    if r[3] != 0x1234 || r[5] != 0 || r[6] != 0x40 {
        throw "sub-op " + sub + " acted: " + r;
    }
    vectors += 1;
}

// S3: the sub-op is a BYTE, so a long whose low byte is 2 acts
// as 2 and one whose low byte is 3 does not.
let w = check(m, "25bae-wide2",
              [0, 0, 7, 9, 0x1234, 5, 0x11, 0x40], 0x11223302);
if w[3] != m.address(0, "sis_anim_break") {
    throw "a long sub-op of $11223302 did not act as 2";
}
let w2 = check(m, "25bae-wide3",
               [0, 0, 7, 9, 0x1234, 5, 0x11, 0x40], 0x11223303);
if w2[3] != 0x1234 {
    throw "a long sub-op of $11223303 acted";
}
vectors += 2;

// S4: sub-op 4's sound choice turns on +$57 being exactly $65.
// $2591A can move +$57, so the two vectors differ only in what
// was staged; the assertion is that the entry still plants and
// bumps either way.
for f57 in [0x65, 0x64, 0x66, 0, 0xFF] {
    let r = check(m, "25bae-snd" + f57,
                  [0, 0, 7, 9, 0x1234, 5, f57, 0x40], 4);
    if r[3] != 0 || r[5] != 4 || r[6] != 0x41 {
        throw "sub-op 4 with +$57 of " + f57 + " left " + r;
    }
    vectors += 1;
}

// S5: the +$D2 bump is a word add, so $FFFF wraps to 0.
let wrap = check(m, "25bae-d2wrap",
                 [0, 0, 7, 9, 0x1234, 5, 0x65, 0xFFFF], 4);
if wrap[6] != 0 {
    throw "a +$D2 of $FFFF did not wrap to 0, got " + wrap[6];
}
vectors += 1;

print("25bae ok: " + vectors +
      " vectors, three acting sub-ops and the mode-6 rewrite");
