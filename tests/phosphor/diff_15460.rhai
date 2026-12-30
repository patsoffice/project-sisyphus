// diff_15460.rhai - ROM-vs-C differential for the $15460
// sequence stepper, ported as sis_actor_sequence. Stages a slot and its
// waypoint target, calls the entry, then asserts the sequence
// pointers, the velocity pair and the step flags. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15460.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of four registers, so the one argument -
// the record pointer - is at SP+$14. No hardcoded RAM at all:
// everything this entry touches is inside the record or behind
// its +$4A pointer, which is why the port takes a bare pointer
// and a mem base rather than a context struct.
//
// NOT RNG-dependent. This bead was on the deferred list as one
// of the random-draw differentials; it is not. The entry is a
// pure function of the record and the two bytes its +$4A names.
//
// What the entry does. The mode byte at +$1A is read SIGNED and
// bounds-checked at $15472 and $1547E: below 0 or above 6 jumps
// straight to the tail. In range it indexes a PC-relative word
// table at $1549A and dispatches:
//
//   0 and 3  steer toward the waypoint the +$4A pointer names,
//            reading its two bytes against the position longs
//            shifted right by $13, and pick one of five
//            sequence pointers from the chosen step
//   1        plants $20CD8 and clears +$27
//   2        advances toward $20D64, or measures the gap
//            between +$58 and +$5C and sets +$26 to -1 or 1
//   4        picks one of four pointers from the signs and
//            magnitudes of +$1C and +$20
//   5        plants $20E28, 6 plants $20D6C
//
// The tail at $15642 runs for EVERY mode, in range or not: it
// copies +$5C to +$58, clears +$24, and sets +$25 to 2 when the
// mode byte is 0 or 4 and 1 otherwise. So an out-of-range mode
// is not a no-op - it still republishes and restamps, which the
// port gets right by falling through its else-if chain.
//
// On the model. It was written from the PREVIOUS port, the one
// now in old-ports/, so M6's sweep is what makes it a test: 200
// vectors from a deterministic LCG over the mode, both position
// longs, the waypoint bytes, the velocity and the two sequence
// pointers, with a check that the sweep actually reached at
// least six distinct +$5C values. The port it now runs against
// was written from the ROM and not from this file.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb). This file predates the port and was
// written against `--machine`, the STOCK romset, where the entry
// patch is absent: as committed it compared Atari with Atari.
let m = open_lenient("marblemadness", "build/romset-mod");
// For the sequence arrays the port names; see fn model below.
m.load_elf("build/rom3.elf");

const SLOT = 0x400900;
const TGT = 0x400A00;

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

// st is [mode, px, py, t0, t1, v0, p58, p5c, i1c, i20].
fn stage(m, st) {
    h::budget(m, 5);
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    for i in 0..8 {
        h::poke8(m, 0x400A00 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1A, st[0]);
    h::poke32(m, 0x400900 + 0x0C, st[1]);
    h::poke32(m, 0x400900 + 0x10, st[2]);
    h::poke32(m, 0x400900 + 0x4A, 0x400A00);
    h::poke8(m, 0x400A00, st[3]);
    h::poke8(m, 0x400A00 + 1, st[4]);
    h::poke32(m, 0x400900, st[5]);
    h::poke32(m, 0x400900 + 0x58, st[6]);
    h::poke32(m, 0x400900 + 0x5C, st[7]);
    h::poke32(m, 0x400900 + 0x1C, st[8]);
    h::poke32(m, 0x400900 + 0x20, st[9]);
    h::poke8(m, 0x400900 + 0x26, 0x5A);
    h::poke8(m, 0x400900 + 0x27, 0x5A);
    h::poke8(m, 0x400900 + 0x24, 0x5A);
    h::poke8(m, 0x400900 + 0x25, 0x5A);
    h::arm_trap(m);
}

// [p5c, v0, v4, m26, m27, p58, m24, m25]
// THE SEQUENCES BY NAME. These were thirteen hex literals, which is
// what src/sequence.h carried too; the port stores the address of our
// own array now, so the model has to name the same object rather than
// Atari's copy of its bytes. The machine is passed in for that.
fn model(m, st) {
    let mode = s8(st[0]);
    let p5c = st[7] & 0xFFFFFFFF;
    let v0 = st[5] & 0xFFFFFFFF;
    let v4 = 0x5A5A5A5A;
    let m26 = 0x5A;
    let m27 = 0x5A;
    let touched4 = false;

    if mode == 0 || mode == 3 {
        let s3 = s16(s32(st[1]) >> 0x13);
        let s4 = s16(s32(st[2]) >> 0x13);
        let s7 = s8(st[3]);
        let s5 = s8(st[4]);
        let c11 = 0;
        let c9 = 0;
        if s32(st[5]) == 0 {
            if s7 < s3 { c11 = -8; }
            else if s3 < s7 { c11 = 8; }
            else if s5 < s4 { c9 = -8; }
            else if s4 < s5 { c9 = 8; }
        } else if s5 < s4 { c9 = -8; }
        else if s4 < s5 { c9 = 8; }
        else if s7 < s3 { c11 = -8; }
        else if s3 < s7 { c11 = 8; }

        if c9 < 1 {
            if c9 < 0 { p5c = m.address(0, "sis_anim_y_neg"); }
            else if c11 < 1 {
                if c11 < 0 { p5c = m.address(0, "sis_anim_x_neg"); }
                else { p5c = m.address(0, "sis_anim_rest"); }
            } else { p5c = m.address(0, "sis_anim_x_pos"); }
        } else { p5c = m.address(0, "sis_anim_y_pos"); }
        v0 = (c11 << 16) & 0xFFFFFFFF;
        v4 = (c9 << 16) & 0xFFFFFFFF;
        touched4 = true;
        m26 = 1;
    } else if mode == 1 {
        p5c = m.address(0, "sis_anim_mode1");
        m27 = 0;
        m26 = 1;
    } else if mode == 2 {
        if (st[7] & 0xFFFFFFFF) != m.address(0, "sis_anim_mode2") {
            if (st[6] & 0xFFFFFFFF) == (st[7] & 0xFFFFFFFF) {
                p5c = m.address(0, "sis_anim_mode2");
                m26 = 1;
            } else {
                let d = s16((s32(st[6]) - s32(st[7])) >> 2);
                m26 = if d < 4 { 0xFF } else { 1 };
            }
        }
    } else if mode == 4 {
        let i1 = s32(st[8]);
        let i2 = s32(st[9]);
        let a10 = if i1 < 0 { -i1 } else { i1 };
        let a8 = if i2 < 0 { -i2 } else { i2 };
        if a8 < a10 {
            if i1 < 1 { p5c = m.address(0, "sis_anim_m4_x_neg"); } else { p5c = m.address(0, "sis_anim_m4_x_pos"); }
        } else if i2 < 1 { p5c = m.address(0, "sis_anim_m4_y_neg"); }
        else { p5c = m.address(0, "sis_anim_m4_y_pos"); }
        m26 = 1;
    } else if mode == 5 {
        p5c = m.address(0, "sis_anim_mode5");
    } else if mode == 6 {
        p5c = m.address(0, "sis_anim_mode6");
    }

    let mb = st[0] & 0xFF;
    [p5c, v0, if touched4 { v4 } else { 0 }, m26, m27, p5c, 0,
     if mb == 0 || mb == 4 { 2 } else { 1 }, touched4]
}

fn check(m, label, st) {
    let want = model(m, st);
    stage(m, st);
    h::plant(m, 0x401280, 0x15460, label, 6, [0x400900]);

    let got = [h::rd32(m, 0x400900 + 0x5C), h::rd32(m, 0x400900),
               h::rd32(m, 0x400900 + 4), m.read(0, 0x400900 + 0x26),
               m.read(0, 0x400900 + 0x27),
               h::rd32(m, 0x400900 + 0x58), m.read(0, 0x400900 + 0x24),
               m.read(0, 0x400900 + 0x25)];
    let names = ["+$5C", "+0", "+4", "+$26", "+$27", "+$58",
                 "+$24", "+$25"];
    for i in 0..8 {
        // The velocity pair is only written on modes 0 and 3.
        if i == 1 && !want[8] { continue; }
        if i == 2 && !want[8] { continue; }
        if got[i] != want[i] {
            throw label + ": " + names[i] + " want " + want[i] +
                " got " + got[i] + " (state " + st + ")";
        }
    }
    if !want[8] {
        if h::rd32(m, 0x400900) != (st[5] & 0xFFFFFFFF) {
            throw label + ": +0 moved off modes 0 and 3";
        }
        if h::rd32(m, 0x400900 + 4) != 0 {
            throw label + ": +4 moved off modes 0 and 3";
        }
    }
    got
}

h::arm_trap(m);

fn base() {
    [0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
}

// M0: every mode in range plus both sides of the bounds, and the
// tail must run for all of them.
let seen = [];
let vectors = 0;
for mode in [0, 1, 2, 3, 4, 5, 6, 7, 0x40, 0x7F, 0x80, 0xFF] {
    let st = base();
    st[0] = mode;
    let r = check(m, "15460-m" + mode, st);
    if !seen.contains(r[0]) { seen.push(r[0]); }
    // The tail always runs: +$58 takes +$5C and +$24 clears.
    if r[5] != r[0] || r[6] != 0 {
        throw "the tail did not run for mode " + mode;
    }
    vectors += 1;
}
if seen.len() < 5 {
    throw "the mode walk produced only " + seen.len() +
        " distinct +$5C values";
}

// M1: +$25 is 2 for a mode byte of 0 or 4 and 1 otherwise,
// including for out-of-range bytes.
for probe in [[0, 2], [4, 2], [1, 1], [2, 1], [3, 1], [5, 1],
              [6, 1], [7, 1], [0x80, 1], [0xFF, 1]] {
    let st = base();
    st[0] = probe[0];
    let r = check(m, "15460-s25-" + probe[0], st);
    if r[7] != probe[1] {
        throw "mode byte " + probe[0] + " gave +$25 of " + r[7];
    }
    vectors += 1;
}

// M2: the mode-0 steering. All five sequence pointers have to be
// reachable, which needs both the zero-velocity and the moving
// branch and both axes.
let p0 = [];
for probe in [[0, 0, 0, 0, 0], [0, 1 << 19, 0, 0, 0],
              [0, 0, 1, 0, 0], [0, 0, 0, 1 << 19, 0],
              [0, 0, 0, 0, 1], [1, 0, 0, 0, 0],
              [1, 1 << 19, 0, 0, 0], [1, 0, 1, 0, 0],
              [1, 0, 0, 1 << 19, 0], [1, 0, 0, 0, 1]] {
    for mode in [0, 3] {
        let st = base();
        st[0] = mode;
        st[5] = probe[0];
        st[1] = probe[1];
        st[3] = probe[2];
        st[2] = probe[3];
        st[4] = probe[4];
        let r = check(m, "15460-steer" + mode + "-" + probe[1], st);
        if !p0.contains(r[0]) { p0.push(r[0]); }
        vectors += 1;
    }
}
if p0.len() < 5 {
    throw "the steering probes reached only " + p0.len() +
        " of the five sequence pointers";
}

// M3: mode 2's three branches - already at $20D64, +$58 equal to
// +$5C, and the gap measurement on both sides of 4.
check(m, "15460-m2at", [2, 0, 0, 0, 0, 0, 0, m.address(0, "sis_anim_mode2"), 0, 0]);
check(m, "15460-m2eq", [2, 0, 0, 0, 0, 0, 0x1000, 0x1000, 0, 0]);
let g = check(m, "15460-m2gap",
              [2, 0, 0, 0, 0, 0, 0x1000 + 0x10, 0x1000, 0, 0]);
if g[3] != 1 {
    throw "a gap of 4 gave +$26 of " + g[3] + ", not 1";
}
let g2 = check(m, "15460-m2gap2",
               [2, 0, 0, 0, 0, 0, 0x1000 + 0x0C, 0x1000, 0, 0]);
if g2[3] != 0xFF {
    throw "a gap of 3 gave +$26 of " + g2[3] + ", not -1";
}
let g3 = check(m, "15460-m2neg",
               [2, 0, 0, 0, 0, 0, 0x1000, 0x2000, 0, 0]);
if g3[3] != 0xFF {
    throw "a negative gap gave +$26 of " + g3[3];
}
vectors += 5;

// M4: mode 4's four pointers, from the signs and magnitudes of
// +$1C and +$20.
let p4 = [];
for probe in [[0x100, 0x10], [0xFFFFFF00, 0x10],
              [0x10, 0x100], [0x10, 0xFFFFFF00],
              [0, 0], [1, 1], [0xFFFFFFFF, 1],
              [1, 0xFFFFFFFF], [0x100, 0x100]] {
    let st = base();
    st[0] = 4;
    st[8] = probe[0];
    st[9] = probe[1];
    let r = check(m, "15460-m4-" + probe[0] + "x" + probe[1], st);
    if !p4.contains(r[0]) { p4.push(r[0]); }
    vectors += 1;
}
if p4.len() < 4 {
    throw "mode 4 reached only " + p4.len() + " of its four pointers";
}

// M5: the +$4A pointer is followed, so a different target gives
// a different answer from the same position.
let st = base();
st[0] = 0;
st[1] = 0;
st[3] = 1;
check(m, "15460-tgt1", st);
st[3] = 0xFF;
check(m, "15460-tgt2", st);
vectors += 2;

// M6: the sweep. Written from the port, so breadth is what makes
// the model a test rather than a restatement.
let seed = 0x15460;
let sweep = [];
for v in 0..200 {
    let s = base();
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    // Mostly the seven handled modes, with out-of-range bytes
    // mixed in. A flat draw over all 256 would spend 97 per cent
    // of the sweep in the fall-through and plant almost nothing.
    let mpool = [0, 1, 2, 3, 4, 5, 6, 0, 2, 4, 0x80, 0xFF];
    s[0] = mpool[(seed >> 13) % 12];
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    s[1] = (seed >> 5) & 0xFFFFFFFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    s[2] = (seed >> 5) & 0xFFFFFFFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    s[3] = (seed >> 13) & 0xFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    s[4] = (seed >> 13) & 0xFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    s[5] = if ((seed >> 13) & 1) == 0 { 0 } else { (seed >> 5) & 0xFFFFFFFF };
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    s[6] = (seed >> 5) & 0xFFFFFFFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    s[7] = if ((seed >> 13) & 3) == 0 { m.address(0, "sis_anim_mode2") } else { (seed >> 5) & 0xFFFFFFFF };
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    s[8] = (seed >> 5) & 0xFFFFFFFF;
    seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
    s[9] = (seed >> 5) & 0xFFFFFFFF;
    let r = check(m, "15460-lcg" + v, s);
    // Count only the pointers the entry PLANTS. An unhandled
    // mode leaves +$5C holding whatever the sweep staged, so
    // counting every distinct value would flatter the sweep
    // with numbers that prove nothing.
    let planted = [m.address(0, "sis_anim_y_neg"), m.address(0, "sis_anim_x_neg"), m.address(0, "sis_anim_rest"), m.address(0, "sis_anim_x_pos"), m.address(0, "sis_anim_y_pos"),
                   m.address(0, "sis_anim_mode1"), m.address(0, "sis_anim_mode2"), m.address(0, "sis_anim_m4_x_neg"), m.address(0, "sis_anim_m4_x_pos"), m.address(0, "sis_anim_m4_y_neg"),
                   m.address(0, "sis_anim_m4_y_pos"), m.address(0, "sis_anim_mode5"), m.address(0, "sis_anim_mode6")];
    if planted.contains(r[0]) && !sweep.contains(r[0]) {
        sweep.push(r[0]);
    }
    vectors += 1;
}
if sweep.len() < 8 {
    throw "the sweep planted only " + sweep.len() +
        " of the thirteen sequence pointers, too narrow";
}

print("15460 ok: " + vectors + " vectors, " + sweep.len() +
      " of the thirteen sequence pointers planted by the sweep");
