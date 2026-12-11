// diff_26196.rhai - ROM-vs-C differential for the $26196
// threshold damp, ported as sis_dampen. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26196.rhai \
//     --machine marblemadness <roms>
//
// One stack argument, the slot pointer at SP+4, and no movem.
// The entry picks a threshold from the slot's +$1A - $40000 when
// that byte is zero, $50000 otherwise - and tails into $261BC.
//
// Since the whole body is the threshold choice, this pins it by
// equivalence rather than by re-deriving $261BC's arithmetic
// (that is diff_261bc.rhai's job): every vector runs $26196 on a
// staged slot, records the post-state, re-stages the identical
// bytes, runs $261BC directly with the threshold the port says,
// and requires the two post-states to agree. A wrong constant or
// an inverted test shows up as a disagreement.
//
// The discriminating vectors put the weighted speed BETWEEN the
// two thresholds, where $40000 clamps the velocity and $50000
// leaves it alone. Outside that band both thresholds act the
// same way and the equivalence would hold against either
// constant, so those vectors alone would prove nothing.
//
// The test is tst.b, so every non-zero byte picks $50000 - $01,
// $80 and $FF alike. A port spelling it as a signed test would
// pass on $01 and fail on $80.

import "mach" as h;

const SLOT = 0x400900;
const FLAG = 0x40039C;
const LO = 0x40000;
const HI = 0x50000;

// Stage the slot, then read back the five cells $261BC can move.
fn stage(m, slot, v0, v1, mode, c4) {
    for i in 0..0xC8 {
        h::poke8(m, slot + i, 0);
    }
    h::poke32(m, slot, v0);
    h::poke32(m, slot + 4, v1);
    h::poke8(m, slot + 0x1A, mode);
    h::poke16(m, slot + 0xC4, c4);
    h::poke32(m, slot + 0xBC, 0);
    h::poke8(m, slot + 0x19, 3);
    h::poke8(m, 0x40039C, 0);
    h::arm_trap(m);
}

fn readback(m, slot) {
    [h::rd32(m, slot), h::rd32(m, slot + 4),
     h::rd16(m, slot + 0xC4), h::rd32(m, slot + 0xBC),
     m.read(0, 0x40039C)]
}

// Run $26196, then the same staging through $261BC with the
// threshold the mode byte should have chosen, and compare.
fn check(m, label, slot, v0, v1, mode, c4) {
    stage(m, slot, v0, v1, mode, c4);
    h::plant(m, 0x401280, 0x26196, label, 6, [slot]);
    let via_wrap = readback(m, slot);

    let want_thresh = if mode == 0 { 0x40000 } else { 0x50000 };
    stage(m, slot, v0, v1, mode, c4);
    h::plant(m, 0x401280, 0x261BC, label + "-direct", 6,
             [slot, want_thresh]);
    let via_direct = readback(m, slot);

    let names = ["+0", "+4", "+$C4", "+$BC", "$40039C"];
    for i in 0..5 {
        if via_wrap[i] != via_direct[i] {
            throw label + ": " + names[i] + " came back " +
                via_wrap[i] + " through $26196 but " +
                via_direct[i] + " through $261BC with threshold " +
                want_thresh;
        }
    }
    via_wrap
}

h::arm_trap(m);

// D0: the band between the two thresholds, where the choice
// shows. A speed of $48000 is clamped by $40000 and spared by
// $50000, so the velocity longs alone separate the modes.
let zero = check(m, "26196-band-m0", 0x400900, 0x48000, 0, 0, 0x40);
if zero[0] == 0x48000 {
    throw "mode 0 did not clamp a speed above $40000";
}
let nonzero = check(m, "26196-band-m1", 0x400900, 0x48000, 0, 1, 0x40);
if nonzero[0] != 0x48000 {
    throw "a non-zero mode clamped a speed below $50000";
}

// D1: tst.b, so the high bit is just another non-zero byte and
// picks $50000 like $01 does.
let vectors = 2;
for mode in [0x02, 0x7F, 0x80, 0xC0, 0xFF] {
    let r = check(m, "26196-band-m" + mode, 0x400900, 0x48000, 0,
                  mode, 0x40);
    if r[0] != 0x48000 {
        throw "mode " + mode + " clamped, so it chose $40000";
    }
    vectors += 1;
}

// D2: below both thresholds nothing clamps, above both everything
// does. These hold for either constant, so they are here to pin
// the tail call rather than the choice.
for mode in [0, 1] {
    check(m, "26196-low-m" + mode, 0x400900, 0x1000, 0x800, mode, 0x40);
    check(m, "26196-high-m" + mode, 0x400900, 0x400000, 0x200000,
          mode, 0x40);
    vectors += 2;
}

// D3: the two band edges. The compare in $261BC is strict and
// unsigned, so a speed exactly on a threshold holds.
check(m, "26196-edge-lo", 0x400900, 0x40000, 0, 0, 0x40);
check(m, "26196-edge-hi", 0x400900, 0x50000, 0, 1, 0x40);
check(m, "26196-just-over", 0x400900, 0x50001, 0, 1, 0x40);
vectors += 3;

// D4: a primary address, so the +$C4 accumulate and the $28608
// carry run under the wrapper too.
check(m, "26196-prim", 0x400018, 0x48000, 0, 0, 0x40);
check(m, "26196-prim-carry", 0x400018, 0x78000, 0x78000, 1, 0xA0);
vectors += 2;

// D5: negative velocities, so the fold runs before the choice.
check(m, "26196-neg-m0", 0x400900, 0xFFFB8000, 0, 0, 0x40);
check(m, "26196-neg-m1", 0x400900, 0xFFFB8000, 0, 1, 0x40);
vectors += 2;

print("26196 ok: " + vectors +
      " vectors, equivalence against $261BC on both thresholds");
