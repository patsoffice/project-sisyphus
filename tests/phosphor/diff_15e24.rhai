// diff_15e24.rhai - ROM-vs-C differential for the $15E24
// player-slot chase, ported as sis_chase. Stages the work-RAM
// slot table and the subject slot, calls the entry, then asserts
// the mode byte, the +$68 step and the +$7A class. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15e24.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of nine registers, so the slot pointer is
// at SP+$28 and the flag is read as a BYTE at SP+$2F - the low
// byte of the long argument, which is how $15DB6 pushes it.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes:
//
//   wbase   $400018 (A3 at $15E30), stride $E2
//   nslots  the WORD at $400396 (A1), re-read every iteration
//   cslots  the BYTE at $400397 - which is THE LOW BYTE OF THAT
//           SAME WORD, not an independent cell
//
// That last one matters. The port has nslots as a uint16 field
// and cslots as a separate uint8, so it can model a starting
// count that disagrees with the slot count; the ROM cannot. The
// running count therefore always starts equal to the low byte of
// nslots, and the post-loop "c != nslots" test is exactly "at
// least one slot matched" for any count under $80. The fixture
// writes the one word and lets the byte follow, so it only
// stages states the board can actually be in.
//
// What the entry does. It walks nslots slots looking for a live
// one (+$18 of 1) of the subject's class (+$1B) that is not
// settled (+$36 not 2) and is in mode 0, 1 or 5, keeping the LAST
// such slot. If one was found it takes the weighted gap to it,
// publishes that slot's +$19 as a sign-extended word into +$7A,
// and folds the mode to $21 when the gap is under $280 and the
// subject is eligible, else $22 when +$6C is set. With no match,
// or no fold, a mode other than $23 becomes $20. Then a changed
// mode forces the flag, and the flag writes +$68 from the mode
// and runs the mode dispatcher.
//
// Quirk worth knowing: at exactly two slots with both matching,
// $15EB0 calls $15FE6 on the FIRST TWO table slots regardless of
// which one the walk had settled on, and the loser of that
// comparison is what the gap is measured against.
//
// Scope. This asserts the three cells the chase itself writes:
// +$1A, +$68 and +$7A. The tail call into $1605C and the
// $15FE6 comparison have their own differentials
// (diff_1605c.rhai, diff_15fe6.rhai), and whatever those write
// elsewhere in the slot is their business, not this script's.
// Staging two table slots runs from $400018 to $4001DC, over the
// $400160 trap cell, so the trap is re-armed after every
// staging.

import "mach" as h;

// THE PATCHED SET, AND NOT THE MACHINE --machine BINDS. $15E24 is
// substituted, so the stock set would run Atari's code on both sides of
// every assertion below and compare it with itself. Opening romset-mod
// puts the entry JMP, the shim and sis_chase_mode in front of each
// plant; $160D4, $1605C and the slot table stay Atari's either way.
let m = open_lenient("marblemadness", "build/romset-mod");

const WBASE = 0x400018;
const NSLOTS = 0x400396;
const SUBJ = 0x400900;
const STRIDE = 0xE2;

fn s8(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

fn s32(v) {
    let w = v & 0xFFFFFFFF;
    if w > 0x7FFFFFFF { return w - 0x100000000; }
    w
}

// A table slot: [live, class, settle, mode, x, y, c19].
fn put_tslot(m, at, r) {
    for i in 0..0xE2 {
        h::poke8(m, at + i, 0);
    }
    h::poke8(m, at + 0x18, r[0]);
    h::poke8(m, at + 0x1B, r[1]);
    h::poke8(m, at + 0x36, r[2]);
    h::poke8(m, at + 0x1A, r[3]);
    h::poke32(m, at + 0x0C, r[4]);
    h::poke32(m, at + 0x10, r[5]);
    h::poke8(m, at + 0x19, r[6]);
}

// The subject: [mode, class, settle, x, y, g6c].
fn stage(m, tab, s) {
    h::budget(m, 5);
    h::poke16(m, 0x400396, tab.len());
    for i in 0..tab.len() {
        put_tslot(m, 0x400018 + i * 0xE2, tab[i]);
    }
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1A, s[0]);
    h::poke8(m, 0x400900 + 0x1B, s[1]);
    h::poke8(m, 0x400900 + 0x36, s[2]);
    h::poke32(m, 0x400900 + 0x0C, s[3]);
    h::poke32(m, 0x400900 + 0x10, s[4]);
    h::poke16(m, 0x400900 + 0x6C, s[5]);
    h::poke32(m, 0x400900 + 0x68, 0x5A5A5A5A);
    h::poke16(m, 0x400900 + 0x7A, 0x5A5A);
    // The table runs over $400160.
    h::arm_trap(m);
}

fn eligible(r) {
    r[0] == 1 && r[2] != 2 && (r[3] == 0 || r[3] == 1 || r[3] == 5)
}

// The weighted gap, $15ED0 onward.
fn gap(fx, fy, sx, sy) {
    let d2 = s32(fx) - s32(sx);
    if d2 < 0 { d2 = -d2; }
    let d3 = s32(fy) - s32(sy);
    if d3 < 0 { d3 = -d3; }
    let q2 = (d2 >> 12) & 0xFFFF;
    let u6 = (d3 >> 12) & 0xFFFF;
    if u6 < q2 {
        return q2 + s16(u6 >> 3) * 3;
    }
    u6 + s16(q2 >> 3) * 3
}

// [mode, step68, pub7A, wrote68, wrote7A]
fn model(m, tab, s, flag) {
    let c1 = s8(s[0]);
    let mode = s[0] & 0xFF;
    let n = tab.len();
    let c = n & 0xFF;
    let found = -1;
    let pub7a = -1;

    for i in 0..n {
        if eligible(tab[i]) && (s[1] & 0xFF) == (tab[i][1] & 0xFF) {
            c = (c - 1) & 0xFF;
            found = i;
        }
    }

    let folded = false;
    if s8(c) != n {
        // At exactly two slots with both matching, the comparison
        // is over the first two table slots whatever the walk
        // settled on; $15FE6 answering non-zero picks the second.
        if n == 2 && c == 0 {
            found = if paircmp(tab[1], tab[0]) != 0 { 1 } else { 0 };
        }
        let g = gap(tab[found][4], tab[found][5], s[3], s[4]);
        pub7a = s16(s8(tab[found][6])) & 0xFFFF;
        if g < 0x280 && ((s[5] & 0xFFFF) != 0 || (s[1] & 0xFF) == 7 ||
                         (s[1] & 0xFF) == 9) && (s[2] & 0xFF) == 0 {
            mode = 0x21;
            folded = true;
        } else if (s[5] & 0xFFFF) != 0 {
            mode = 0x22;
            folded = true;
        }
    }
    if !folded && mode != 0x23 {
        mode = 0x20;
    }

    // The changed-mode test uses the mode as the chase left it,
    // before $160D4 gets a chance to change it again.
    let changed = c1 != s8(mode);
    let retarget = changed && c1 == 0x21;
    let f = flag;
    if changed && c1 != 0x21 {
        f = 1;
    }

    // $160D4 does not just refresh a record: it writes mode $23
    // and sets +$68 to $70000. So on the retarget branch the
    // mode the caller sees is $23, not the $20 the chase wrote,
    // and +$68 is written even with the flag clear.
    let step = -1;
    if retarget {
        mode = 0x23;
        step = 0x70000;
    }
    if f != 0 {
        let s5 = 0;
        if mode == 0x21 { s5 = 0xC0; }
        else if mode == 0x22 { s5 = 0x80; }
        else if mode == 0x20 || mode == 0x23 { s5 = 0x70; }
        step = (s5 << 12) & 0xFFFFFFFF;
    }
    [mode, step, pub7a, retarget]
}

// $15FE6, mirrored from diff_15fe6.rhai's subject so the
// two-slot tie can be predicted without another plant.
fn paircmp(a, b) {
    let ax = s16(s32(a[4]) >> 19);
    let ay = s16(s32(a[5]) >> 19);
    let bx = s16(s32(b[4]) >> 19);
    let by = s16(s32(b[5]) >> 19);
    if (a[0] & 0xFF) == 1 && (b[0] & 0xFF) == 1 {
        if (b[1] & 0xFF) == (a[1] & 0xFF) {
            if s16(bx + by) < s16(ax + ay) { return 1; }
        } else if s8(b[1]) < s8(a[1]) {
            return 1;
        }
    }
    0
}

fn check(m, label, tab, s, flag) {
    let want = model(m, tab, s, flag);
    stage(m, tab, s);
    h::plant(m, 0x401280, 0x15E24, label, 6, [0x400900, flag]);

    let mode = m.read(0, 0x400900 + 0x1A);
    if mode != want[0] {
        throw label + ": mode want " + want[0] + " got " + mode;
    }
    if want[1] >= 0 {
        let step = h::rd32(m, 0x400900 + 0x68);
        if step != want[1] {
            throw label + ": +$68 want " + want[1] + " got " + step;
        }
    } else if h::rd32(m, 0x400900 + 0x68) != 0x5A5A5A5A {
        throw label + ": +$68 was written with the flag clear";
    }
    if want[2] >= 0 {
        let p = h::rd16(m, 0x400900 + 0x7A);
        if p != want[2] {
            throw label + ": +$7A want " + want[2] + " got " + p;
        }
    } else if h::rd16(m, 0x400900 + 0x7A) != 0x5A5A {
        throw label + ": +$7A was published with no match";
    }
    want
}

h::arm_trap(m);

// A matching table slot and a non-matching one, both near the
// subject, plus a far match.
const NEAR = [1, 4, 0, 0, 0x1000, 0x1000, 0x11];
const FAR = [1, 4, 0, 0, 0x7000000, 0x7000000, 0x12];
const DEAD = [0, 4, 0, 0, 0x1000, 0x1000, 0x13];
const SETTLED = [1, 4, 2, 0, 0x1000, 0x1000, 0x14];
const WRONGC = [1, 9, 0, 0, 0x1000, 0x1000, 0x15];
const WRONGM = [1, 4, 0, 3, 0x1000, 0x1000, 0x16];

// E0: no slots at all, so nothing matches and a non-$23 mode
// becomes $20.
let r = check(m, "15e24-empty", [], [0x00, 4, 0, 0, 0, 0], 0);
if r[0] != 0x20 || r[2] >= 0 {
    throw "an empty table still published or did not reach $20";
}

// E1: mode $23 survives the no-match path, which is the one
// place $23 is not rewritten.
r = check(m, "15e24-keep23", [], [0x23, 4, 0, 0, 0, 0], 0);
if r[0] != 0x23 {
    throw "a $23 mode was rewritten with no match, got " + r[0];
}

// E2: each reason a slot is skipped, one at a time. None may
// publish +$7A.
let vectors = 2;
for probe in [DEAD, SETTLED, WRONGC, WRONGM] {
    let s = check(m, "15e24-skip", [probe], [0x00, 4, 0, 0, 0, 0], 0);
    if s[2] >= 0 {
        throw "a skipped slot still published +$7A";
    }
    vectors += 1;
}

// E3: a near match with +$6C set folds to $21 and publishes the
// found slot's +$19.
r = check(m, "15e24-near", [NEAR], [0x00, 4, 0, 0, 0, 1], 0);
if r[0] != 0x21 {
    throw "a near match with +$6C set did not fold to $21, got " +
        r[0];
}
if r[2] != 0x11 {
    throw "+$7A did not carry the found slot's +$19, got " + r[2];
}

// E4: the same slot moved far away falls through to $22, which
// is the gap test on its own.
r = check(m, "15e24-far", [FAR], [0x00, 4, 0, 0, 0, 1], 0);
if r[0] != 0x22 {
    throw "a far match did not fall through to $22, got " + r[0];
}
if r[2] != 0x12 {
    throw "a far match did not publish +$7A anyway, got " + r[2];
}
vectors += 2;

// E5: with +$6C clear the subject must be class 7 or 9 to fold
// to $21, and a far match with +$6C clear reaches neither fold.
check(m, "15e24-c7", [[1, 7, 0, 0, 0x1000, 0x1000, 0x21]],
      [0x00, 7, 0, 0, 0, 0], 0);
check(m, "15e24-c9", [[1, 9, 0, 0, 0x1000, 0x1000, 0x22]],
      [0x00, 9, 0, 0, 0, 0], 0);
check(m, "15e24-c4", [NEAR], [0x00, 4, 0, 0, 0, 0], 0);
check(m, "15e24-farclear", [FAR], [0x00, 4, 0, 0, 0, 0], 0);
vectors += 4;

// E6: a settled subject cannot fold to $21 however near the
// match is.
check(m, "15e24-subjsettle", [NEAR], [0x00, 4, 1, 0, 0, 1], 0);
vectors += 1;

// E7: the walk keeps the LAST eligible slot, so two matches at
// different places publish the second one's +$19.
r = check(m, "15e24-last",
          [[1, 4, 0, 0, 0x1000, 0x1000, 0x31],
           [1, 4, 0, 0, 0x2000, 0x2000, 0x32]],
          [0x00, 4, 0, 0, 0, 1], 0);
vectors += 1;

// E8: the two-slot tie, where $15FE6 decides and the walk's own
// choice is discarded. Both orders of the pair.
check(m, "15e24-tie1",
      [[1, 4, 0, 0, 0x1000, 0x1000, 0x41],
       [1, 4, 0, 0, 0x8000000, 0x8000000, 0x42]],
      [0x00, 4, 0, 0, 0, 1], 0);
check(m, "15e24-tie2",
      [[1, 4, 0, 0, 0x8000000, 0x8000000, 0x43],
       [1, 4, 0, 0, 0x1000, 0x1000, 0x44]],
      [0x00, 4, 0, 0, 0, 1], 0);
vectors += 2;

// E9: the +$68 step follows the final mode, and the flag is
// forced by a changed mode even when the caller passed 0.
for probe in [[0x00, 0x20], [0x21, 0x21], [0x22, 0x22],
              [0x23, 0x23], [0x05, 0x20]] {
    check(m, "15e24-step" + probe[0], [], [probe[0], 4, 0, 0, 0, 0], 0);
    check(m, "15e24-stepf" + probe[0], [], [probe[0], 4, 0, 0, 0, 0], 1);
    vectors += 2;
}

// E10: a mode of $21 that changes takes the retarget branch
// instead of forcing the flag, so the caller's 0 stays 0 and
// +$68 is never written.
r = check(m, "15e24-retarget", [], [0x21, 4, 0, 0, 0, 0], 0);
if !r[3] {
    throw "the $21 vector did not expect the retarget branch";
}
// $160D4's own +$68 write is $70000, which is also what the
// flag block would write for a $23 mode - so the two agree and
// the branch cannot be told apart by +$68 alone. The mode is
// what gives it away: the chase wrote $20 and $160D4 replaced
// it with $23.
if r[0] != 0x23 {
    throw "the retarget branch did not leave mode $23, got " + r[0];
}
if r[1] != 0x70000 {
    throw "the retarget branch left +$68 as " + r[1];
}
vectors += 1;

// E11: +$7A is published as a SIGN-EXTENDED byte, so $FF comes
// back as $FFFF.
r = check(m, "15e24-neg7a", [[1, 4, 0, 0, 0x1000, 0x1000, 0xFF]],
          [0x00, 4, 0, 0, 0, 1], 0);
if r[2] != 0xFFFF {
    throw "+$19 of $FF did not sign-extend, got " + r[2];
}
vectors += 1;

// E12: the gap sweep, so the $280 boundary is crossed rather
// than assumed. Each step moves the match further out.
let modes = [];
for step in 0..24 {
    let d = step * 0x40000;
    let s = check(m, "15e24-gap" + step,
                  [[1, 4, 0, 0, d, 0, 0x50]],
                  [0x00, 4, 0, 0, 0, 1], 0);
    if !modes.contains(s[0]) { modes.push(s[0]); }
    vectors += 1;
}
if modes.len() < 2 {
    throw "the gap sweep never crossed $280, modes " + modes;
}

// E13 TO E20 EXIST BECAUSE OF A TEETH RUN. Everything above stages
// only the reasons a slot is REJECTED, so a port that rejected more
// than the ROM does agreed with every one of them: `status == 1`
// widened to any live status, `support_state != 2` narrowed to zero
// only, and the mode set with the 5 dropped all passed. So did keeping
// the first match rather than the last, firing the two-slot tie
// whichever slots matched, dropping either magnitude's sign, and
// skipping the tail dispatch. These are the accepting cases.

// E13: a slot mid-respawn, which is status 2 and not live. $15E50 is
// `cmpi.b #1` and not a test, so this is skipped where any-live-counts
// would take it.
check(m, "15e24-respawning", [[2, 4, 0, 0, 0x1000, 0x1000, 0x61]],
      [0x00, 4, 0, 0, 0, 1], 0);
vectors += 1;

// E14: a support state of 1. Only 2 is skipped, so this slot is a
// candidate: the test is `cmpi.b #2`, not a test for a clear byte.
r = check(m, "15e24-support1", [[1, 4, 1, 0, 0x1000, 0x1000, 0x62]],
          [0x00, 4, 0, 0, 0, 1], 0);
if r[2] != 0x62 {
    throw "a slot settled at 1 was skipped, +$7A came back " + r[2];
}
vectors += 1;

// E15: the two accepted modes the rejection cases never reach. Mode 5
// is the one a shortened set loses.
for probe in [[1, 0x63], [5, 0x64]] {
    r = check(m, "15e24-mode" + probe[0],
              [[1, 4, 0, probe[0], 0x1000, 0x1000, probe[1]]],
              [0x00, 4, 0, 0, 0, 1], 0);
    if r[2] != probe[1] {
        throw "a slot in mode " + probe[0] + " was skipped";
    }
    vectors += 1;
}

// E16: THREE SLOTS, which is past what the game sets and the only way
// to see which match the walk keeps. At two slots the tie below
// discards the walk's choice entirely, so E7 above cannot tell first
// from last; here the tie does not fire and the third slot's own +$19
// is the answer.
r = check(m, "15e24-three",
          [[1, 4, 0, 0, 0x1000, 0x1000, 0x71],
           [0, 4, 0, 0, 0x1000, 0x1000, 0x72],
           [1, 4, 0, 0, 0x2000, 0x2000, 0x73]],
          [0x00, 4, 0, 0, 0, 1], 0);
if r[2] != 0x73 {
    throw "the walk did not keep the last match, +$7A is " + r[2];
}
vectors += 1;

// E17: two slots with ONE match, where the tie must NOT fire. The
// running count is 1 rather than 0, and the walk's own slot stands
// even though the other slot would win the comparison.
r = check(m, "15e24-onlyone",
          [[1, 4, 0, 0, 0x8000000, 0x8000000, 0x51],
           [0, 4, 0, 0, 0x1000, 0x1000, 0x52]],
          [0x00, 4, 0, 0, 0, 1], 0);
if r[2] != 0x51 {
    throw "the tie fired with only one match, +$7A is " + r[2];
}
vectors += 1;

// E17b: the same, arranged so the tie would answer DIFFERENTLY. Slot 0
// is live and leading but in a mode the walk rejects, slot 1 is the
// only match. The walk's running count is 1 and the tie must not fire;
// fire it anyway and $15FE6, which looks at status and position and not
// at the mode, hands back slot 0 instead.
r = check(m, "15e24-tie-not-fired",
          [[1, 4, 0, 3, 0x8000000, 0x8000000, 0x53],
           [1, 4, 0, 0, 0x1000, 0x1000, 0x54]],
          [0x00, 4, 0, 0, 0, 1], 0);
if r[2] != 0x54 {
    throw "the tie fired past a one-slot match, +$7A is " + r[2];
}
vectors += 1;

// E18: BOTH AXES NONZERO, so the three eighths of the smaller gap
// reaches the sum. $200 and $100 weigh out to $260, just inside the
// boundary; three quarters of the smaller would be $2C0, just outside
// it, and every case above has one axis at zero.
r = check(m, "15e24-weighted", [[1, 4, 0, 0, 0x200000, 0x100000, 0x91]],
          [0x00, 4, 0, 0, 0, 1], 0);
if r[0] != 0x21 {
    throw "the weighted gap did not come in under $280, mode " + r[0];
}
vectors += 1;

// E19: the same magnitudes with the match BEHIND the subject on both
// axes. Each delta is negated by its own instruction, and a port that
// keeps either sign reads a gap of tens of thousands.
r = check(m, "15e24-behind", [[1, 4, 0, 0, 0, 0, 0x92]],
          [0x00, 4, 0, 0x200000, 0x100000, 1], 0);
if r[0] != 0x21 {
    throw "a match behind the subject did not fold, mode " + r[0];
}
vectors += 1;

// E20: THE TAIL DISPATCH, which nothing above can see. $1605C hands
// $160AE a zero for mode $20, and $160AE writes +$6E from +$72 plus
// six times the signed byte at the path's own +$2. Staging those two
// pointers makes the call visible: without it +$6E keeps the fixture's
// value.
stage(m, [], [0x00, 4, 0, 0, 0, 0]);
h::poke32(m, 0x400900 + 0x6E, 0x400A00);
h::poke32(m, 0x400900 + 0x72, 0x400B00);
h::poke8(m, 0x400A02, 3);
h::plant(m, 0x401280, 0x15E24, "15e24-dispatch", 6, [0x400900, 1]);
if h::rd32(m, 0x400900 + 0x6E) != 0x400B12 {
    throw "the tail dispatch did not advance the path pointer, +$6E is $" +
        h::rd32(m, 0x400900 + 0x6E).to_hex();
}
vectors += 1;

// And the same with the byte negative, which is where $160AE's two
// extensions show: it sign-extends the byte to a WORD and then takes
// that word as UNSIGNED into the long multiply, so $FF steps forward
// by six times $FFFF rather than back by six. The value is the
// board's; this vector exists to keep it that way, since the step is
// Atari's code and a port of it would be the obvious place to write a
// signed multiply instead.
stage(m, [], [0x00, 4, 0, 0, 0, 0]);
h::poke32(m, 0x400900 + 0x6E, 0x400A00);
h::poke32(m, 0x400900 + 0x72, 0x400B00);
h::poke8(m, 0x400A02, 0xFF);
h::plant(m, 0x401280, 0x15E24, "15e24-dispatch-neg", 6, [0x400900, 1]);
if h::rd32(m, 0x400900 + 0x6E) != 0x460AFA {
    throw "the path step was not six times the unsigned word, +$6E is $" +
        h::rd32(m, 0x400900 + 0x6E).to_hex();
}
vectors += 1;

// ONE EDIT TO THE PORT CANNOT BE SEEN FROM HERE. $15EFC's `bls` could
// be `blo`: the two arms of the weighted gap are the same expression
// when the two magnitudes are equal, so no input tells them apart.
// $182BA carries the same instruction and the same note.

print("15e24 ok: " + vectors + " vectors, " + modes.len() +
      " modes across the gap sweep");
