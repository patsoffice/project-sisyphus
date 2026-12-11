// diff_261bc.rhai - ROM-vs-C differential for the $261BC
// velocity rescale, ported as sis_rescale. Stages a slot and a
// threshold, calls the entry, then asserts the velocity pair, the
// +$C4 accumulator, the +$BC total and the $40039C flag byte.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_261bc.rhai \
//     --machine marblemadness <roms>
//
// Two stack arguments: the slot pointer at SP+$18 and the
// threshold long at SP+$1C, behind movem'd D2-D5 and A2.
//
// The entry folds the two velocity longs at +0 and +4 into one
// weighted speed - the larger absolute value plus three times the
// low word of the smaller shifted right by three - and then does
// two independent things with it:
//
//   the +$C4 accumulator, PRIMARY SLOTS ONLY: index the $1EEF8
//   two-word window by bits 18..15 of the speed, interpolate
//   between the pair by bits 14..12, shift right by nine, and add
//   the word into +$C4. Past $A0 it subtracts $A0 and calls
//   $28608, which adds 10 to +$BC and ORs the slot's +$19 bit
//   into $40039C.
//
//   the clamp: when the threshold is below the speed, scale both
//   velocity longs by (threshold << 6) / (speed >> 8).
//
// The port spells the primary test as an int flag, but THE ROM
// HAS NO FLAG: $26200 compares A2 against the literal $400018
// and $4000FA, so "primary" means the slot IS one of those two
// addresses. The fixture therefore stages real slots at both of
// them for the accumulate path, and at $400900 for the skip, and
// the trap is re-armed after staging because a slot at $4000FA
// reaches past $400160.
//
// Not reachable from the board, so not pinned here: $26250
// subtracts the window pair as a WORD before the signed multiply,
// where the port subtracts in 32 bits. The live table is
// 512, 1024, 1792, 3072, 4096, 8192, 12288, 16384 and then
// 20480 repeated, so no pair differs by enough to wrap a word
// and the two spellings agree everywhere the index can go.
//
// Also not reachable: $26292 is a divu.w, so a speed whose
// (speed >> 8) has a zero low word would divide by zero on the
// board. That needs a speed of $1000000 or more, which the
// weighted fold cannot produce from the velocities the game
// holds.

import "mach" as h;

const EEF8 = 0x1EEF8;
const FLAG = 0x40039C;
const P1 = 0x400018;
const P2 = 0x4000FA;
const NP = 0x400900;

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

fn wabs32(v) {
    let w = s32(v);
    if w < 0 { return (-w) & 0xFFFFFFFF; }
    w & 0xFFFFFFFF
}

// The weighted speed: $261C8 to $26200.
fn speed(v0, v1) {
    let u2 = wabs32(v0);
    let u3 = wabs32(v1);
    if u3 < u2 {
        return (u2 + ((u3 >> 3) & 0xFFFF) * 3) & 0xFFFFFFFF;
    }
    (u3 + ((u2 >> 3) & 0xFFFF) * 3) & 0xFFFFFFFF
}

// What the call should leave behind, as
// [v0, v1, c4, bc, flag].
fn model(m, prim, v0, v1, thresh, c4, bc, b19, flag) {
    let w = speed(v0, v1);
    let nc4 = c4 & 0xFFFF;
    let nbc = bc & 0xFFFFFFFF;
    let nflag = flag & 0xFF;

    if prim {
        let k = (w >> 15) & 0xF;
        let t0 = s16(h::rd16(m, 0x1EEF8 + k * 2));
        let t1 = s16(h::rd16(m, 0x1EEF8 + k * 2 + 2));
        let fr = (w >> 12) & 7;
        let d = (t0 + (((t1 - t0) * fr) >> 3)) >> 9;

        nc4 = (nc4 + d) & 0xFFFF;
        if s16(nc4) > 0xA0 {
            nc4 = (nc4 - 0xA0) & 0xFFFF;
            nbc = (nbc + 10) & 0xFFFFFFFF;
            nflag = (nflag | ((1 << (b19 & 0x3F)) & 0xFF)) & 0xFF;
        }
    }

    let n0 = v0 & 0xFFFFFFFF;
    let n1 = v1 & 0xFFFFFFFF;
    if (thresh & 0xFFFFFFFF) < w {
        let s = s16(((thresh << 6) & 0xFFFFFFFF) / ((w >> 8) & 0xFFFF));
        n0 = (((s16((s32(v0) >> 8) & 0xFFFF) * s) >> 6)) & 0xFFFFFFFF;
        n1 = (((s16((s32(v1) >> 8) & 0xFFFF) * s) >> 6)) & 0xFFFFFFFF;
    }
    [n0, n1, nc4, nbc, nflag]
}

fn check(m, label, slot, v0, v1, thresh, c4, b19) {
    for i in 0..0xC8 {
        h::poke8(m, slot + i, 0);
    }
    h::poke32(m, slot, v0);
    h::poke32(m, slot + 4, v1);
    h::poke16(m, slot + 0xC4, c4);
    h::poke32(m, slot + 0xBC, 0);
    h::poke8(m, slot + 0x19, b19);
    h::poke8(m, 0x40039C, 0);
    // A slot at $4000FA runs past the trap byte.
    h::arm_trap(m);

    let prim = slot == 0x400018 || slot == 0x4000FA;
    let want = model(m, prim, v0, v1, thresh, c4, 0, b19, 0);

    h::plant(m, 0x401280, 0x261BC, label, 6, [slot, thresh]);

    let got = [h::rd32(m, slot), h::rd32(m, slot + 4),
               h::rd16(m, slot + 0xC4), h::rd32(m, slot + 0xBC),
               m.read(0, 0x40039C)];
    let names = ["+0", "+4", "+$C4", "+$BC", "$40039C"];
    for i in 0..5 {
        if got[i] != want[i] {
            throw label + ": " + names[i] + " want " + want[i] +
                " got " + got[i];
        }
    }
    got
}

h::arm_trap(m);

// R0: a non-primary slot with the threshold above the speed, so
// neither path acts and the slot comes back untouched.
let r = check(m, "261bc-inert", 0x400900, 0x1000, 0x800, 0x80000, 0x40, 3);
if r[0] != 0x1000 || r[2] != 0x40 {
    throw "the inert vector moved the slot";
}

// R1: a non-primary slot under the threshold, so only the clamp
// acts and +$C4 stays put.
r = check(m, "261bc-clamp", 0x400900, 0x80000, 0x40000, 0x10000, 0x40, 3);
if r[0] == 0x80000 {
    throw "the clamp vector did not scale the velocity";
}
if r[2] != 0x40 {
    throw "a non-primary slot touched +$C4";
}

// R2: the same numbers at a primary address, which must now move
// +$C4. This is the pair that pins the address test.
let p = check(m, "261bc-prim1", 0x400018, 0x80000, 0x40000, 0x10000, 0x40, 3);
if p[2] == 0x40 {
    throw "a primary slot left +$C4 alone";
}
let q = check(m, "261bc-prim2", 0x4000FA, 0x80000, 0x40000, 0x10000, 0x40, 3);
if q[2] != p[2] {
    throw "the two primary addresses disagreed";
}

// R3: the +$A0 carry, which subtracts and calls $28608. The
// accumulator starts just under the line.
let c = check(m, "261bc-carry", 0x400018, 0x78000, 0x78000, 0x80000, 0xA0, 3);
if c[3] != 10 {
    throw "the carry did not add 10 to +$BC, got " + c[3];
}
if c[4] != 8 {
    throw "the carry set the wrong $40039C bit, got " + c[4];
}

// R4: the flag bit comes from the slot's +$19, so a different
// byte lights a different bit.
let f0 = check(m, "261bc-bit0", 0x400018, 0x78000, 0x78000, 0x80000, 0xA0, 0);
if f0[4] != 1 {
    throw "+$19 of 0 did not light bit 0, got " + f0[4];
}
let f7 = check(m, "261bc-bit7", 0x400018, 0x78000, 0x78000, 0x80000, 0xA0, 7);
if f7[4] != 0x80 {
    throw "+$19 of 7 did not light bit 7, got " + f7[4];
}

// R5: the threshold compare is unsigned and strict, so a
// threshold equal to the speed holds.
let w = speed(0x40000, 0);
let e = check(m, "261bc-equal", 0x400900, 0x40000, 0, w, 0x40, 3);
if e[0] != 0x40000 {
    throw "a threshold equal to the speed still clamped";
}
check(m, "261bc-under", 0x400900, 0x40000, 0, w - 1, 0x40, 3);

// R6: negative velocities, through the neg.l fold and the signed
// clamp.
check(m, "261bc-neg", 0x400018, 0xFFF80000, 0xFFFC0000, 0x10000, 0x40, 3);
check(m, "261bc-mixed", 0x400018, 0x80000, 0xFFFC0000, 0x10000, 0x40, 3);

// R7: a sweep over the window index, so every $1EEF8 bucket the
// speed can select is actually read. The deltas are what make
// the interpolation provable rather than consistent.
let seen = [];
let vectors = 0;
for k in 0..16 {
    for fr in [0, 3, 7] {
        let v = (k << 15) | (fr << 12);
        let s = check(m, "261bc-k" + k + "f" + fr, 0x400018, v, 0,
                      0x7FFFFFFF, 0, 3);
        if !seen.contains(s[2]) { seen.push(s[2]); }
        vectors += 1;
    }
}
if seen.len() < 4 {
    throw "the sweep produced " + seen.len() +
        " distinct accumulators, so the window is unproven";
}

print("261bc ok: " + (vectors + 12) + " vectors, " + seen.len() +
      " distinct window steps, both primary addresses");
