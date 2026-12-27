// diff_15db6.rhai - ROM-vs-C differential for the $15DB6 match
// dispatcher, ported as sis_path_arrive. Stages a slot and a record,
// calls the entry, then asserts the mode byte and WHICH callee
// ran. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15db6.rhai \
//     --machine marblemadness <roms>
//
// One stack argument, the slot pointer at SP+8, behind the saved
// D2 and the return address.
//
// The body is a position match and a dispatch:
//
//   match = (int8)rec[0] == (slot+$0C >> $13) and
//           (int8)rec[1] == (slot+$10 >> $13), where rec is the
//           record the slot's +$6E points at and both shifts are
//           arithmetic on the signed long
//   on a match, a mode of $23 is rewritten to $20 and the flag
//           becomes 1; otherwise the flag is 0
//   then the mode is tested AGAIN, after that possible rewrite:
//           $23 calls $15D10 with the slot alone, anything else
//           calls $15E24 with the slot and the flag
//
// THE ORDER IS THE POINT. Because the $23-to-$20 rewrite happens
// before the dispatch test, a matching slot in mode $23 leaves
// mode $20 and goes to $15E24 with flag 1 - it can never reach
// $15D10. The only route to $15D10 is mode $23 with NO match. A
// port that tested the mode once, or tested it before the
// rewrite, would send that case to the wrong callee.
//
// How the callee is identified. The script cannot watch the jsr,
// so it uses equivalence: run $15DB6 and keep the whole slot,
// then re-stage the identical bytes and run $15D10 directly, then
// re-stage again and run $15E24 with the flag the port says, and
// require the wrapper's post-state to equal the expected callee's
// and NOT the other one's. Every vector asserts that the two
// candidates actually differ first, so a vector where both
// callees happen to agree is rejected as undiscriminating rather
// than passing for free.

// IT OPENS build/romset-mod. While this row was dormant it ran on the
// stock machine --machine binds, so every vector below compared Atari's
// $15DB6 with itself and would have passed whatever a port did. The two
// direct callee runs then enter whichever of $15D10 and $15E24 the
// patched image holds, which is the point: $15E24 is sis_chase_mode
// already, so the equivalence is against the code that actually runs.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const SLOT = 0x400900;
const REC = 0x400A00;
const FLAG = 0x40039C;

fn s32(v) {
    let w = v & 0xFFFFFFFF;
    if w > 0x7FFFFFFF { return w - 0x100000000; }
    w
}

// Three plants per vector, each scanning work RAM, so the
// watchdog budget needs recycling. h::budget resets and re-arms
// before any staging happens.
fn stage(m, rx, ry, px, py, mode) {
    h::budget(m, 5);
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    for i in 0..8 {
        h::poke8(m, 0x400A00 + i, 0);
    }
    h::poke8(m, 0x400A00, rx);
    h::poke8(m, 0x400A00 + 1, ry);
    h::poke32(m, 0x400900 + 0x6E, 0x400A00);
    h::poke32(m, 0x400900 + 0x0C, px);
    h::poke32(m, 0x400900 + 0x10, py);
    h::poke8(m, 0x400900 + 0x1A, mode);
    h::poke8(m, 0x40039C, 0);
    h::arm_trap(m);
}

// The whole slot plus the accum flag, so any callee's writes show.
fn snap(m) {
    let out = [];
    for i in 0..0xC8 {
        out.push(m.read(0, 0x400900 + i));
    }
    out.push(m.read(0, 0x40039C));
    out
}

fn differs(a, b) {
    for i in 0..a.len() {
        if a[i] != b[i] { return true; }
    }
    false
}

fn same(a, b) {
    !differs(a, b)
}

fn check(m, label, rx, ry, px, py, mode) {
    // What the port says happens.
    let s8x = if rx > 0x7F { rx - 0x100 } else { rx };
    let s8y = if ry > 0x7F { ry - 0x100 } else { ry };
    let matched = s8x == (s32(px) >> 0x13) && s8y == (s32(py) >> 0x13);
    let want_mode = if matched && mode == 0x23 { 0x20 } else { mode };
    let want_flag = if matched { 1 } else { 0 };
    let want_d10 = want_mode == 0x23;

    stage(m, rx, ry, px, py, mode);
    h::plant(m, 0x401280, 0x15DB6, label, 6, [0x400900]);
    let got = snap(m);

    // The direct runs stage the POST-rewrite mode, because that
    // is what the callee sees under the wrapper: the $23-to-$20
    // write happens before the jsr. The mode cannot be asserted
    // on its own afterwards, because $15E24 writes it too - the
    // chase folds the mode through $21, $22 and $20 - so the
    // rewrite is pinned by the equivalence instead, and M1 below
    // proves it positively by showing the unrewritten staging
    // gives a different answer.
    stage(m, rx, ry, px, py, want_mode);
    h::plant(m, 0x401280, 0x15D10, label + "-d10", 6, [0x400900]);
    let via_d10 = snap(m);

    stage(m, rx, ry, px, py, want_mode);
    h::plant(m, 0x401280, 0x15E24, label + "-e24", 6,
             [0x400900, want_flag]);
    let via_e24 = snap(m);

    if same(via_d10, via_e24) {
        throw label + ": the two callees left identical state, so " +
            "this vector cannot tell them apart";
    }
    if want_d10 {
        if differs(got, via_d10) {
            throw label + ": mode $23 without a match did not run " +
                "$15D10";
        }
    } else if differs(got, via_e24) {
        throw label + ": expected $15E24 with flag " + want_flag +
            ", and the state does not match it";
    }
    [matched, want_mode, want_d10, got]
}

// Run $15E24 directly on a staging of our choosing, for the
// rewrite proof.
fn e24(m, label, rx, ry, px, py, mode, flag) {
    stage(m, rx, ry, px, py, mode);
    h::plant(m, 0x401280, 0x15E24, label, 6, [0x400900, flag]);
    snap(m)
}

h::arm_trap(m);

// M0: mode $23 with no match - the ONLY route to $15D10.
let r = check(m, "15db6-d10", 5, 5, 0, 0, 0x23);
if !r[2] {
    throw "the no-match $23 vector did not expect $15D10";
}

// M1: mode $23 WITH a match. The rewrite fires first, so the
// mode comes back $20 and the call goes to $15E24 with flag 1.
// This is the pair that pins the ordering.
r = check(m, "15db6-rewrite", 3, 4, 3 << 19, 4 << 19, 0x23);
if !r[0] || r[1] != 0x20 || r[2] {
    throw "a matching $23 slot was not rewritten and redirected";
}
// The rewrite, positively. $15E24 staged with the unrewritten
// $23 must leave different state from what the wrapper left, so
// the $20 the wrapper wrote before dispatching is real and not
// an artefact of the comparison staging it that way.
let raw23 = e24(m, "15db6-rewrite-raw", 3, 4, 3 << 19, 4 << 19,
                0x23, 1);
if same(raw23, r[3]) {
    throw "the wrapper's state matches $15E24 staged with an " +
        "unrewritten $23, so the $23-to-$20 write is unproven";
}

// M2: other modes always go to $15E24, with the flag following
// the match.
let vectors = 2;
for mode in [0x00, 0x20, 0x21, 0x22, 0x24, 0xFF] {
    check(m, "15db6-m" + mode + "-hit", 3, 4, 3 << 19, 4 << 19, mode);
    check(m, "15db6-m" + mode + "-miss", 3, 4, 7 << 19, 4 << 19, mode);
    vectors += 2;
}

// M3: the record bytes are SIGNED, so a record of $FF matches a
// position of -1 and not one of 255.
r = check(m, "15db6-negrec", 0xFF, 0xFF, -1 << 19, -1 << 19, 0x20);
if !r[0] {
    throw "a record of $FF did not match a position of -1";
}
r = check(m, "15db6-negmiss", 0xFF, 0xFF, 255 << 19, 255 << 19, 0x20);
if r[0] {
    throw "a record of $FF matched a position of 255";
}
vectors += 2;

// M4: the shift is arithmetic and by $13, so the low 19 bits of
// the position are invisible to the match.
r = check(m, "15db6-lowbits", 3, 4,
          (3 << 19) | 0x7FFFF, (4 << 19) | 0x7FFFF, 0x20);
if !r[0] {
    throw "the low 19 bits of the position broke the match";
}
r = check(m, "15db6-asr", 0xFF, 0xFF,
          (-1 << 19) | 0x7FFFF, (-1 << 19) | 0x7FFFF, 0x20);
if !r[0] {
    throw "the shift did not sign-extend";
}
vectors += 2;

// M5: both halves of the match must hold, so one axis agreeing
// is not enough.
r = check(m, "15db6-xonly", 3, 4, 3 << 19, 9 << 19, 0x20);
if r[0] { throw "the match ignored the y axis"; }
r = check(m, "15db6-yonly", 3, 4, 9 << 19, 4 << 19, 0x20);
if r[0] { throw "the match ignored the x axis"; }
vectors += 2;

print("15db6 ok: " + vectors +
      " vectors, callee identified by equivalence on every one");
