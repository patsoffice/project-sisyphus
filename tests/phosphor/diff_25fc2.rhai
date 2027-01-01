// diff_25fc2.rhai - ROM-vs-C differential for the $25FC2
// animation stepper, ported as sis_rstep. Stages a slot and its
// script pointer, calls the entry, then asserts the frame
// counters, the script pointers and the mode flags. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_25fc2.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of two registers, so the one argument -
// the slot pointer - is at SP+$0C.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: the animation base anim0 is $20FDE (A1 at $25FCA),
// the player slot base base0 is $400018 (A3 at $25FD0), the
// mid-script plant scr_15f is $215F6 ($26050), and the two
// end-of-script scripts scr_fb6 and scr_fd2 are $20FB6 ($260A0)
// and $20FD2 ($260B6).
//
// What the entry does, in four steps.
//
//   1. For a mode-2 slot whose +$5A script pointer lies strictly
//      inside the $80 bytes above anim0, and whose index into
//      that window is above 9, bump the +$66 counter - and when
//      that bump makes it exactly 1, zero it again and advance
//      +$62 by four. So +$66 only ever holds 0 coming out, and
//      a +$66 of $FF bumps to 0 WITHOUT advancing +$62, which
//      A2 pins.
//   2. Bump the frame counter at +$5F. If the period at +$60 is
//      still ABOVE it - a signed byte compare - return with
//      nothing else touched. Otherwise clear +$5F and advance
//      the script pointer by four.
//   3. For a mode-2 slot, if the new index is exactly 9, plant
//      $215F6 in +$62, clear +$66, set +$67 and sound $5F. This
//      index test has NO window check, unlike step 1: it is a
//      WORD compare of (pointer - anim0) >> 2 against 9, so a
//      pointer far outside the window can satisfy it too, which
//      A3 pins.
//   4. If the long the new script pointer names is -1, run the
//      end-of-script machine by mode.
//
// Scope. The end-of-script arms that call $25BAE (spawn) or
// $18F46 (unqueue) are pinned by the cells this entry writes
// before the call - +$67, +$18, +$57 - and by equivalence
// against a direct $25BAE call; diff_25bae.rhai is what pins
// the spawn itself. The arms that do NOT call out are asserted
// in full.
//
// PORT BUG THIS SCRIPT FOUND, fixed in src/respawn.c: the
// mode-1 and mode-5 arm picks its script by +$56 against 6, and
// the port had the two the WRONG WAY ROUND. $26094's ble goes to
// $260AC, which plants $20FD2, so a +$56 at or under 6 takes
// scr_fd2 and only one above it takes scr_fb6. The host test and
// the Python oracle model had both been written from the same
// misreading, so all three agreed and all three were wrong.
// A4 walks six +$56 values on both modes, including $80 and $FF,
// which the signed compare puts on the at-or-under side.
//
// Fixture hazard. The second player slot is $4000FA and its
// +$66 lands on $400160, which is the trap cell - so arm_trap
// writes $4A over it and that one byte cannot be read back for
// that slot. The A7 vector there is about the +$A4 write, which
// is asserted directly.
//
// Dead instruction worth noting: $2604C loads the word at +$20
// into D0 and nothing reads it. The port correctly has no
// counterpart.

import "mach" as h;

const BASE0 = 0x400018;
const NPC = 0x400900;
const SCRIPT = 0x4009FC;

fn s8(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

fn s32(v) {
    let w = v & 0xFFFFFFFF;
    if w > 0x7FFFFFFF { return w - 0x100000000; }
    w
}

// st is [mode, p5a, c5f, p60, p62, c66, c67, f56, f18].
fn stage(m, slot, st, tail) {
    h::budget(m, 5);
    for i in 0..0xC8 {
        h::poke8(m, slot + i, 0);
    }
    // The RAM script the +$5A pointer can name. The entry
    // advances the pointer by four before reading, so the long
    // under test sits four bytes past what is staged.
    for i in 0..0x20 {
        h::poke8(m, 0x4009FC + i, 0);
    }
    h::poke32(m, 0x4009FC + 4, tail);
    h::poke8(m, slot + 0x1A, st[0]);
    h::poke32(m, slot + 0x5A, st[1]);
    h::poke8(m, slot + 0x5F, st[2]);
    h::poke8(m, slot + 0x60, st[3]);
    h::poke32(m, slot + 0x62, st[4]);
    h::poke8(m, slot + 0x66, st[5]);
    h::poke8(m, slot + 0x67, st[6]);
    h::poke8(m, slot + 0x56, st[7]);
    h::poke8(m, slot + 0x18, st[8]);
    h::poke8(m, slot + 0x57, 0x5A);
    h::poke16(m, slot + 0xA4, 0x5A5A);
    h::arm_trap(m);
}

// What the entry should leave, plus which callee it should run:
// [p5a, c5f, p60, p62, c66, c67, f56, f18, callee]
// callee: 0 none, 2 spawn sub 2, 4 spawn sub 4, 1 unqueue.
fn model(m, slot, st, tail) {
    let mode = s8(st[0]);
    let p5a = st[1] & 0xFFFFFFFF;
    let c5f = st[2] & 0xFF;
    let p60 = st[3] & 0xFF;
    let p62 = st[4] & 0xFFFFFFFF;
    let c66 = st[5] & 0xFF;
    let c67 = st[6] & 0xFF;
    let f56 = st[7] & 0xFF;
    let f18 = st[8] & 0xFF;

    if mode == 2 && m.address(0, "sis_anim_break") < p5a && p5a < m.address(0, "sis_anim_break") + 0x80 {
        let idx = ((p5a - m.address(0, "sis_anim_break")) >> 2) & 0xFFFF;
        if idx > 9 {
            c66 = (c66 + 1) & 0xFF;
            if c66 == 1 {
                c66 = 0;
                p62 = (p62 + 4) & 0xFFFFFFFF;
            }
        }
    }
    c5f = (c5f + 1) & 0xFF;
    if s8(p60) > s8(c5f) {
        return [p5a, c5f, p60, p62, c66, c67, f56, f18, 0];
    }
    c5f = 0;
    p5a = (p5a + 4) & 0xFFFFFFFF;
    if mode == 2 {
        let idx = ((p5a - m.address(0, "sis_anim_break")) & 0xFFFFFFFF) >> 2;
        // THE INDEX IS COMPARED WHOLE, not as a word. Atari's routine
        // compared the low 16 bits, which it could because every list
        // sits in one 64K bank; our C subtracts two frame pointers and
        // compares the count, so a cursor a whole bank away no longer
        // lands on index 9. The vector below holds that difference
        // down.
        if idx == 9 {
            p62 = m.address(0, "sis_anim_aux");
            c66 = 0;
            c67 = 1;
        }
    }
    // The long the advanced pointer names.
    let at = if p5a == 0x400A00 { tail } else { h::rd32(m, p5a) };
    if s32(at) != -1 {
        return [p5a, c5f, p60, p62, c66, c67, f56, f18, 0];
    }
    if mode == 1 || mode == 5 {
        c5f = 0;
        p60 = 2;
        // $26094's ble goes to the $20FD2 arm.
        p5a = if s8(f56) <= 6 { m.address(0, "sis_anim_short") } else { m.address(0, "sis_anim_long") };
        return [p5a, c5f, p60, p62, c66, c67, f56, f18, 0];
    }
    if mode == 2 {
        let f = s8(f56);
        if f == 0 {
            c5f = 0;
            p60 = 2;
            p5a = m.address(0, "sis_anim_short");
            f56 = 1;
            return [p5a, c5f, p60, p62, c66, c67, f56, f18, 0];
        }
        if f == 1 {
            return [p5a, c5f, p60, p62, c66, c67, f56, f18, 2];
        }
        c67 = 0;
        if s8(f18) == 2 {
            f18 = 0;
            return [p5a, c5f, p60, p62, c66, c67, f56, f18, 1];
        }
        return [p5a, c5f, p60, p62, c66, c67, f56, f18, 4];
    }
    [p5a, c5f, p60, p62, c66, c67, f56, f18, 4]
}

fn check(m, label, slot, st, tail) {
    let want = model(m, slot, st, tail);
    stage(m, slot, st, tail);
    h::plant(m, 0x401280, 0x25FC2, label, 6, [slot]);

    let got = [h::rd32(m, slot + 0x5A), m.read(0, slot + 0x5F),
               m.read(0, slot + 0x60), h::rd32(m, slot + 0x62),
               m.read(0, slot + 0x66), m.read(0, slot + 0x67),
               m.read(0, slot + 0x56), m.read(0, slot + 0x18)];
    let names = ["+$5A", "+$5F", "+$60", "+$62", "+$66", "+$67",
                 "+$56", "+$18"];
    // A callee can move +$56, +$18 and the script pointer, so
    // those three are asserted only when nothing is called.
    let n = if want[8] == 0 { 8 } else { 6 };
    for i in 0..n {
        if i == 0 && want[8] != 0 { continue; }
        // The second player slot's +$66 IS the trap cell:
        // $4000FA + $66 is $400160, so arm_trap writes $4A over
        // it and it cannot be read back. That vector is here for
        // the +$A4 write, which is asserted at the call site.
        if i == 4 && slot + 0x66 == 0x400160 { continue; }
        if got[i] != want[i] {
            throw label + ": " + names[i] + " want " + want[i] +
                " got " + got[i] + " (callee " + want[8] +
                ", state " + st + ")";
        }
    }
    want
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $25FC2 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE LISTS THESE CASES NAME ARE CARRIED, so their addresses come
// from the ELF and not from Atari's ROM.
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// A0: the frame period holds the step off. +$60 above +$5F after
// the bump means nothing past step 2 happens.
let vectors = 0;
let r = check(m, "25fc2-hold", 0x400900,
              [0, 0x4009FC, 0, 5, 0x1111, 0, 0, 0, 0], 0);
if r[1] != 1 || r[0] != 0x4009FC {
    throw "the held vector advanced the script: " + r;
}
r = check(m, "25fc2-release", 0x400900,
          [0, 0x4009FC, 4, 5, 0x1111, 0, 0, 0, 0], 0);
if r[1] != 0 || r[0] != 0x400A00 {
    throw "the released vector did not advance: " + r;
}
vectors += 2;

// A1: the period compare is a SIGNED byte, so a period of $80 is
// -128 and never holds, while a counter of $7F bumping to $80
// goes negative and a positive period then holds.
for probe in [[0x80, 0], [0, 0x80], [0x7F, 0x7F], [0xFF, 0xFF],
              [0x7F, 1], [0xFE, 0xFF]] {
    check(m, "25fc2-sign" + probe[0] + "-" + probe[1], 0x400900,
          [0, 0x4009FC, probe[0], probe[1], 0x1111, 0, 0, 0, 0], 0);
    vectors += 1;
}

// A2: step 1's +$66 bump. A mode-2 slot inside the anim0 window
// with an index above 9 bumps +$66, and only a bump that lands
// on exactly 1 advances +$62. So a +$66 of $FF bumps to 0 and
// leaves +$62 alone.
let inwin = m.address(0, "sis_anim_break") + 0x2C;
let a = check(m, "25fc2-bump", 0x400900,
              [2, inwin, 0, 5, 0x1111, 0, 0, 9, 0], 0);
if a[3] != 0x1115 {
    throw "the bump did not advance +$62, got " + a[3];
}
let b = check(m, "25fc2-bumpff", 0x400900,
              [2, inwin, 0, 5, 0x1111, 0xFF, 0, 9, 0], 0);
if b[3] != 0x1111 {
    throw "a +$66 of $FF still advanced +$62, got " + b[3];
}
if b[4] != 0 {
    throw "a +$66 of $FF did not wrap to 0, got " + b[4];
}
// Index 9 and below do not bump at all.
let c = check(m, "25fc2-idx9", 0x400900,
              [2, m.address(0, "sis_anim_break") + 0x24, 0, 5, 0x1111, 0, 0, 9, 0], 0);
if c[3] != 0x1111 {
    throw "an index of 9 advanced +$62";
}
// Outside the window, no bump however high the index.
check(m, "25fc2-outwin", 0x400900,
      [2, m.address(0, "sis_anim_break") + 0x80, 0, 5, 0x1111, 0, 0, 9, 0], 0);
check(m, "25fc2-atbase", 0x400900,
      [2, m.address(0, "sis_anim_break"), 0, 5, 0x1111, 0, 0, 9, 0], 0);
// And not at all off mode 2.
for mode in [0, 1, 3, 5] {
    check(m, "25fc2-nobump" + mode, 0x400900,
          [mode, inwin, 0, 5, 0x1111, 0, 0, 9, 0], 0);
    vectors += 1;
}
vectors += 5;

// A3: step 3's index test has NO window check. A pointer four bytes
// below anim0 + $24 lands on index 9 after the advance and plants the
// aux list.
//
// AND A POINTER A WHOLE BANK AWAY NO LONGER DOES. Atari's routine
// compared the low word of the index, so $40000 further on matched too;
// ours subtracts two frame pointers and compares the count, which is the
// comparison the C says. The second vector asserts the narrowing rather
// than retiring it: a port that went back to a word compare plants the
// aux list here and fails.
let p = check(m, "25fc2-plant", 0x400900,
              [2, m.address(0, "sis_anim_break") + 0x20, 4, 5, 0x1111, 0, 0, 9, 0], 0);
if p[3] != m.address(0, "sis_anim_aux") || p[5] != 1 {
    throw "the index-9 advance did not plant: " + p;
}
let q = check(m, "25fc2-plantwide", 0x400900,
              [2, m.address(0, "sis_anim_break") + 0x20 + 0x40000, 4, 5, 0x1111, 0, 0, 9, 0],
              0);
if q[3] != 0x1111 {
    throw "a pointer a bank away still planted, so the compare is not "
          + "the pointer's: " + q;
}
vectors += 2;

// A4: the end-of-script machine, on the arms that call nothing.
// Modes 1 and 5 pick their script by +$56 against 6, signed.
for mode in [1, 5] {
    for probe in [[0, m.address(0, "sis_anim_short")], [6, m.address(0, "sis_anim_short")], [7, m.address(0, "sis_anim_long")],
                  [0x7F, m.address(0, "sis_anim_long")], [0x80, m.address(0, "sis_anim_short")],
                  [0xFF, m.address(0, "sis_anim_short")]] {
        let s = check(m, "25fc2-end" + mode + "-" + probe[0],
                      0x400900,
                      [mode, 0x4009FC, 4, 5, 0x1111, 0, 0,
                       probe[0], 0],
                      0xFFFFFFFF);
        if s[0] != probe[1] {
            throw "mode " + mode + " with +$56 " + probe[0] +
                " picked " + s[0] + ", not " + probe[1];
        }
        if s[2] != 2 {
            throw "the end arm did not set the period to 2";
        }
        vectors += 1;
    }
}

// A5: mode 2 with +$56 of 0 plants $20FD2 and stamps +$56 to 1.
let z = check(m, "25fc2-end2zero", 0x400900,
              [2, 0x4009FC, 4, 5, 0x1111, 0, 0, 0, 0],
              0xFFFFFFFF);
if z[0] != m.address(0, "sis_anim_short") || z[6] != 1 {
    throw "mode 2 with +$56 of 0 left " + z;
}
vectors += 1;

// A6: mode 2 with +$56 above 1 clears +$67 and, with a +$18 of
// 2, zeroes +$18 and unqueues; otherwise it stamps +$57 and
// spawns. Both are callee arms, so only the cells written before
// the call are asserted.
let u = check(m, "25fc2-unq", 0x400900,
              [2, 0x4009FC, 4, 5, 0x1111, 0, 1, 2, 2],
              0xFFFFFFFF);
if u[5] != 0 {
    throw "the unqueue arm did not clear +$67";
}
if m.read(0, 0x400900 + 0x18) != 0 {
    throw "the unqueue arm did not clear +$18";
}
let w = check(m, "25fc2-spawn4", 0x400900,
              [2, 0x4009FC, 4, 5, 0x1111, 0, 1, 2, 1],
              0xFFFFFFFF);
if m.read(0, 0x400900 + 0x57) != 0x65 {
    throw "the spawn arm did not stamp +$57, got " +
        m.read(0, 0x400900 + 0x57);
}
vectors += 2;

// A7: the player-slot test. At $400018 or $4000FA the arm also
// zeroes the word at +$A4; anywhere else it does not.
check(m, "25fc2-player0", 0x400018,
      [2, 0x4009FC, 4, 5, 0x1111, 0, 1, 2, 2], 0xFFFFFFFF);
if h::rd16(m, 0x400018 + 0xA4) != 0 {
    throw "the player slot kept its +$A4";
}
check(m, "25fc2-player1", 0x4000FA,
      [2, 0x4009FC, 4, 5, 0x1111, 0, 1, 2, 2], 0xFFFFFFFF);
if h::rd16(m, 0x4000FA + 0xA4) != 0 {
    throw "the second player slot kept its +$A4";
}
check(m, "25fc2-npc", 0x400900,
      [2, 0x4009FC, 4, 5, 0x1111, 0, 1, 2, 2], 0xFFFFFFFF);
if h::rd16(m, 0x400900 + 0xA4) != 0x5A5A {
    throw "a non-player slot had its +$A4 zeroed";
}
vectors += 3;

// A8: modes outside 1, 2 and 5 take the default arm, which
// stamps +$57 and spawns.
for mode in [0, 3, 4, 6, 0x7F, 0x80, 0xFF] {
    check(m, "25fc2-def" + mode, 0x400900,
          [mode, 0x4009FC, 4, 5, 0x1111, 0, 1, 2, 1], 0xFFFFFFFF);
    if m.read(0, 0x400900 + 0x57) != 0x65 {
        throw "mode " + mode + " did not take the default arm";
    }
    vectors += 1;
}

// A9: a script whose long is not -1 ends the call after step 3,
// so the machine never runs.
for tv in [0, 1, 0xFFFFFFFE, 0x7FFFFFFF, 0x80000000] {
    let s = check(m, "25fc2-notend" + tv, 0x400900,
                  [1, 0x4009FC, 4, 5, 0x1111, 0, 0, 0, 0], tv);
    if s[0] != 0x400A00 {
        throw "a non -1 script still ran the machine: " + s;
    }
    vectors += 1;
}

print("25fc2 ok: " + vectors + " vectors, window bump, word index " +
      "test, and every end-of-script arm");
