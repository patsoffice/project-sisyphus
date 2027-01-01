// diff_1953e.rhai - ROM-vs-C differential for the $1953E
// animation choice, ported as sis_seqpick. Stages a slot's
// subtype and velocity, calls the entry, then asserts the
// animation pointer at +$1C. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1953e.rhai \
//     --machine marblemadness <roms>
//
// NOT RNG-dependent. This bead was on the deferred list as one
// of the random-draw differentials; it is not. The entry is a
// pure function of three slot fields with no RAM of its own.
//
// What the entry does. The subtype byte at +$25 is read SIGNED
// and only values above 6 act, so a byte of $80 - which is -128
// - keeps the existing pointer rather than falling into the
// subtype-9 arm. Subtype 7 writes one fixed pointer. Subtypes 8
// and 9 each pick one of five from the signs of the velocity,
// and every other subtype leaves +$1C ALONE, which the sentinel
// below checks rather than assuming.
//
// THE VELOCITY IS READ AS WORDS at +0 and +4 - the high halves
// of the 16.16 longs - so the low halves are invisible to the
// choice. S4 pins that by filling them with noise.
//
// The five-way choice on each of 8 and 9 is nested by y first
// then x, and every test is "less than 1" or "less than 0" on
// the signed word, so zero and positive are distinguished at
// every level: y negative, y zero with x negative, y zero with x
// zero, y zero with x positive, and y positive. S1 walks all
// five on both subtypes.

import "mach" as h;

const SLOT = 0x400900;

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

fn s8(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

fn want_ptr(m, sub, v0, v4) {
    let s1 = s16(v0 >> 16);
    let s2 = s16(v4 >> 16);
    let c = s8(sub);
    if c <= 6 {
        return -1;
    }
    if c < 8 {
        return m.address(0, "sis_mini_face7");
    }
    if c == 8 {
        if s2 < 1 {
            if s2 < 0 { return m.address(0, "sis_mini_face8_up"); }
            if s1 < 1 {
                if s1 < 0 { return m.address(0, "sis_mini_face8_left"); }
                return m.address(0, "sis_mini_face8_still");
            }
            return m.address(0, "sis_mini_face8_right");
        }
        return m.address(0, "sis_mini_face8_down");
    }
    if c == 9 {
        if s2 < 1 {
            if s2 < 0 { return m.address(0, "sis_mini_face9_up"); }
            if s1 < 1 {
                if s1 < 0 { return m.address(0, "sis_mini_face9_left"); }
                return m.address(0, "sis_mini_face9_still");
            }
            return m.address(0, "sis_mini_face9_right");
        }
        return m.address(0, "sis_mini_face9_down");
    }
    -1
}

fn check(m, label, sub, v0, v4) {
    h::budget(m, 5);
    for i in 0..0x40 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x25, sub);
    h::poke32(m, 0x400900, v0);
    h::poke32(m, 0x400900 + 4, v4);
    h::poke32(m, 0x400900 + 0x1C, 0x5A5A5A5A);
    h::arm_trap(m);

    let want = want_ptr(m, sub, v0, v4);
    h::plant(m, 0x401280, 0x1953E, label, 6, [0x400900]);

    let got = h::rd32(m, 0x400900 + 0x1C);
    if want < 0 {
        if got != 0x5A5A5A5A {
            throw label + ": subtype " + sub + " wrote " + got +
                " and should have left +$1C alone";
        }
        return -1;
    }
    if got != want {
        throw label + ": subtype " + sub + " want " + want +
            " got " + got + " (v " + v0 + "/" + v4 + ")";
    }
    got
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1953E is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE LISTS THESE CASES NAME ARE CARRIED, so their addresses come
// from the ELF and not from Atari's ROM.
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// S0: EVERY subtype byte, with one velocity. Only 7, 8 and 9 may
// write, and the sentinel proves the rest leave +$1C alone -
// including $80 and above, which are negative to the signed read
// and so fall below the "above 6" gate rather than reaching the
// 8 or 9 arms.
let wrote = [];
let vectors = 0;
for sub in 0..256 {
    let r = check(m, "1953e-sub" + sub, sub, 0, 0);
    if r >= 0 && !wrote.contains(sub) { wrote.push(sub); }
    vectors += 1;
}
if wrote.len() != 3 {
    throw "subtypes " + wrote + " wrote, expected exactly 7, 8 " +
        "and 9";
}
if !wrote.contains(7) || !wrote.contains(8) || !wrote.contains(9) {
    throw "the writing subtypes were " + wrote;
}

// S1: all five arms of the velocity choice, on both 8 and 9.
let seen8 = [];
let seen9 = [];
for probe in [[0, 0xFFFF0000], [0, 0], [0xFFFF0000, 0],
              [0x00010000, 0], [0, 0x00010000]] {
    let a = check(m, "1953e-s8-" + probe[0], 8, probe[0], probe[1]);
    if !seen8.contains(a) { seen8.push(a); }
    let b = check(m, "1953e-s9-" + probe[0], 9, probe[0], probe[1]);
    if !seen9.contains(b) { seen9.push(b); }
    vectors += 2;
}
if seen8.len() != 5 || seen9.len() != 5 {
    throw "subtype 8 reached " + seen8.len() + " arms and 9 " +
        seen9.len() + ", expected 5 each";
}

// S2: subtype 7 ignores the velocity entirely.
let p7 = check(m, "1953e-s7a", 7, 0, 0);
for probe in [[0x7FFF0000, 0x7FFF0000], [0x80000000, 0x80000000],
              [0xFFFF0000, 0x00010000]] {
    let r = check(m, "1953e-s7-" + probe[0], 7, probe[0], probe[1]);
    if r != p7 {
        throw "subtype 7 changed its pointer with the velocity";
    }
    vectors += 1;
}
vectors += 1;

// S3: the extremes of the signed word, so the boundaries are not
// only tested at plus and minus one.
for probe in [[0x7FFF0000, 0x7FFF0000], [0x80000000, 0x80000000],
              [0x7FFF0000, 0x80000000], [0x80000000, 0x7FFF0000]] {
    check(m, "1953e-x8-" + probe[0] + "-" + probe[1], 8,
          probe[0], probe[1]);
    check(m, "1953e-x9-" + probe[0] + "-" + probe[1], 9,
          probe[0], probe[1]);
    vectors += 2;
}

// S4: the LOW halves of the velocity longs are invisible to the
// choice, so filling them with noise must not change anything.
for sub in [8, 9] {
    let plain = check(m, "1953e-lo" + sub, sub, 0, 0);
    let noisy = check(m, "1953e-lon" + sub, sub, 0x0000FFFF,
                      0x0000FFFF);
    if plain != noisy {
        throw "the low half of the velocity changed subtype " +
            sub + "'s choice: " + plain + " against " + noisy;
    }
    let neg = check(m, "1953e-lop" + sub, sub, 0x0001FFFF,
                    0x0001FFFF);
    vectors += 3;
}

// S5: a sweep over the subtype and both velocity words.
let seed = 0x1953E;
let hits = 0;
for v in 0..120 {
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let sub = [7, 8, 9, 0, 6, 10, 0x80, 0xFF][(seed >> 13) % 8];
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let a = (seed >> 5) & 0xFFFFFFFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    let b = (seed >> 5) & 0xFFFFFFFF;
    if check(m, "1953e-lcg" + v, sub, a, b) >= 0 { hits += 1; }
    vectors += 1;
}
if hits == 0 {
    throw "no sweep vector wrote a pointer";
}

print("1953e ok: " + vectors + " vectors, all 256 subtypes, " +
      seen8.len() + " arms each on 8 and 9, " + hits +
      " writes on the sweep");
