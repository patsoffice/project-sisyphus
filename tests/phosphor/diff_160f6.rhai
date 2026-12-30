// diff_160f6.rhai - ROM-vs-C differential for the $160F6
// support scan. Pokes a scratch slot plus the display
// globals the scan reads, calls the entry with the slot
// and ground arguments, then asserts the support mask,
// the settle state, and the ride height. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_160f6.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The
// stack sits at $401280, clear of the live slots (see
// diff_17934.rhai). $160F6 takes the slot long at (SP+4)
// and the ground long at (SP+8): the 8-bit support mask
// comes from the display flags, tile indices, fractions,
// and heights, the +0x36 state settles (0 on a short
// fall, 2 past $60000 of air, 1 with the tile anchor
// while supported), and the ride folds the winning
// height into the slot z. Both sound arms stay shut:
// every case runs class $12, which the ROM exempts from
// the $158AC call. Every case re-pokes each byte the
// routine reads, including zeros.
//
// Regime: the fresh machine leaves the display globals
// zeroed, so each case stages the flag bytes, the tile
// words, the fractions, and the heights it needs; the
// $2398C order table stays live ROM. The mask plant
// (bit 0 through flag $66C with height 0) settles to
// state 1 with no ride delta, and the same plant with
// height 3 rides z up $20000 behind order 1. Expected
// plants come from the /tmp fresh-machine harness
// running the C port over the staged ROM bytes, which
// the live ROM run here confirms. The host suite pins
// the same decisions on synthetic fixtures.

import "mach" as h;

const TRAP = 0x400160;
const STK = 0x401280;
const SLOT = 0x400800;

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    mm
}

// Call the entry with the slot and ground longs. ONLY THE ENTRY
// MOVES BETWEEN THE LEGS: $158AC is the single callee and both
// sound arms stay shut here, every case running class $12, so
// there is no callee breakpoint to follow to a symbol.
fn call_160f6(m, entry, slot, ground) {
    h::plant(m, 0x401280, entry, "160f6", 30, [slot, ground]);
}

// Display globals: the flag bytes, the tile words, the
// fractions, and the heights. The bit-0 plant and the
// bit-0 height vary per case; the rest stay zeroed.
fn poke_disp(m, bit0, h74) {
    m.poke(0, 0x40066A, 0);
    m.poke(0, 0x40066C, bit0);
    m.poke(0, 0x40066E, 0);
    m.poke(0, 0x400670, 0);
    m.poke(0, 0x400672, 0);
    h::poke16(m, 0x400674, h74);
    h::poke16(m, 0x400676, 0);
    h::poke16(m, 0x400678, 0);
    h::poke16(m, 0x40067A, 0);
    h::poke16(m, 0x40067C, 0);
    h::poke16(m, 0x40067E, 0);
    h::poke16(m, 0x400680, 0);
    h::poke16(m, 0x400682, 0);
    h::poke16(m, 0x400696, 16);
    h::poke16(m, 0x400698, 20);
    h::poke16(m, 0x40069A, 16);
    h::poke16(m, 0x40069C, 20);
    h::poke16(m, 0x40069E, 2);
    h::poke16(m, 0x4006A0, 0);
}

// Scratch slot: velocity, height, tile anchor, state,
// mask, and the silent $12 class.
fn poke_slot(m, vel, z, a2e, a30, st, msk) {
    h::poke32(m, 0x400800 + 0x08, vel);
    h::poke32(m, 0x400800 + 0x14, z);
    h::poke16(m, 0x400800 + 0x2E, a2e);
    h::poke16(m, 0x400800 + 0x30, a30);
    m.poke(0, 0x400800 + 0x36, st);
    m.poke(0, 0x400800 + 0x37, msk);
    m.poke(0, 0x400800 + 0x58, 0x12);
}

fn run_leg(m, ported, tag) {
    h::arm_trap(m);
    let entry = if ported {
        m.address(0, "sis_support")
    } else {
        0x160F6
    };

// Mask plant: bit 0 through flag $66C with height 0.
// Settles to state 1 with the tile anchor; order 1
// against height 0 leaves z alone.
poke_disp(m, 1, 0);
poke_slot(m, 0, 0x00400000, 0, 0, 0, 0);
call_160f6(m, entry, global::SLOT, 0);
if m.read(0, global::SLOT + 0x36) != 1 {
    throw "M: want state 1";
}
if m.read(0, global::SLOT + 0x37) != 1 {
    throw "M: want mask 1";
}
if h::rd16(m, global::SLOT + 0x2E) != 16 {
    throw "M: want anchor x 16";
}
if h::rd16(m, global::SLOT + 0x30) != 20 {
    throw "M: want anchor y 20";
}
if h::rd32(m, global::SLOT + 0x08) != 0xFFFFA000 {
    throw "M: want vel A000";
}
if h::rd32(m, global::SLOT + 0x14) != 0x00400000 {
    throw "M: want z kept";
}
print(tag + " mask ok");

// DIAGONAL: bit 4, which no other case here reaches. The four
// diagonals gate on a BIT OF sis_supmask rather than on a
// direction byte, and they require both tile deltas to be
// exactly plus or minus one - so they cannot be staged the way
// the direction bits are. Bit 4 wants supmask bit 0 set, sub_x
// under 4, sub_y over 4, s2 of -1 and s3 of 1.
//
// THIS IS THE CASE THAT WAS MISSING. diff_259b4 faulted inside
// sis_sight the first time $160F6 was substituted, and removing
// the shim fixed it: the six cases below all stay inside the
// four direction bits, so nothing here had ever driven a
// diagonal through the port at all.
poke_disp(m, 0, 0);
m.poke(0, 0x40066A, 1);        // supmask bit 0, which gates bit 4
h::poke16(m, 0x40067C, 0);     // height4
h::poke16(m, 0x400696, 16);    // tile x
h::poke16(m, 0x400698, 20);    // tile y
h::poke16(m, 0x40069A, 15);    // prev tile x, so s2 is -1
h::poke16(m, 0x40069C, 21);    // prev tile y, so s3 is 1
h::poke16(m, 0x40069E, 2);     // sub x, under 4
h::poke16(m, 0x4006A0, 6);     // sub y, over 4
poke_slot(m, 0, 0x00400000, 0, 0, 0, 0);
call_160f6(m, entry, global::SLOT, 0);
if m.read(0, global::SLOT + 0x36) != 1 {
    throw "D: want state 1";
}
if m.read(0, global::SLOT + 0x37) != 0x10 {
    throw "D: want mask $10";
}
if h::rd16(m, global::SLOT + 0x2E) != 16 {
    throw "D: want anchor x 16";
}
if h::rd16(m, global::SLOT + 0x30) != 20 {
    throw "D: want anchor y 20";
}
print(tag + " diag ok");

// Tall fall: no mask bits, z a full $100000 above
// ground. Settles to state 2 with the anchor; the $12
// class keeps the $158AC arm shut.
poke_disp(m, 0, 0);
poke_slot(m, 0, 0x00100000, 0, 0, 0, 0);
call_160f6(m, entry, global::SLOT, 0);
if m.read(0, global::SLOT + 0x36) != 2 {
    throw "F1: want state 2";
}
if h::rd16(m, global::SLOT + 0x2E) != 16 {
    throw "F1: want anchor x 16";
}
if h::rd16(m, global::SLOT + 0x30) != 20 {
    throw "F1: want anchor y 20";
}
if h::rd32(m, global::SLOT + 0x08) != 0xFFFFA000 {
    throw "F1: want vel A000";
}
if h::rd32(m, global::SLOT + 0x14) != 0x00100000 {
    throw "F1: want z kept";
}
print(tag + " fall ok");

// Short settle: no mask bits, z only $10000 above
// ground. Clears to state 0 with velocity 0 and
// leaves the anchor alone.
poke_disp(m, 0, 0);
poke_slot(m, 0x12345678, 0x00010000, 0xBEEF, 0xBEEF, 0, 0);
call_160f6(m, entry, global::SLOT, 0);
if m.read(0, global::SLOT + 0x36) != 0 {
    throw "F0: want state 0";
}
if h::rd32(m, global::SLOT + 0x08) != 0 {
    throw "F0: want vel 0";
}
if h::rd16(m, global::SLOT + 0x2E) != 0xBEEF {
    throw "F0: want anchor kept";
}
if h::rd32(m, global::SLOT + 0x14) != 0x00010000 {
    throw "F0: want z kept";
}
print(tag + " settle ok");

// Grounded fall: the same tall z, but ground passed
// $B0000 leaves only $50000 of air, under the $60000
// trip. Settles to 0, proving the ground long is read.
poke_disp(m, 0, 0);
poke_slot(m, 0x12345678, 0x00100000, 0xBEEF, 0xBEEF, 0, 0);
call_160f6(m, entry, global::SLOT, 0xB0000);
if m.read(0, global::SLOT + 0x36) != 0 {
    throw "G: want state 0";
}
if h::rd32(m, global::SLOT + 0x08) != 0 {
    throw "G: want vel 0";
}
print(tag + " ground ok");

// Ride: the mask plant again, already anchored, with
// the bit-0 height raised to 3. The mask re-derives
// to $01 (no re-anchor) and the ride folds height 3
// past order 1, lifting z by $20000.
poke_disp(m, 1, 3);
poke_slot(m, 0xFFFFA000, 0x00400000, 16, 20, 1, 1);
call_160f6(m, entry, global::SLOT, 0);
if m.read(0, global::SLOT + 0x36) != 1 {
    throw "R: want state 1";
}
if m.read(0, global::SLOT + 0x37) != 1 {
    throw "R: want mask 1";
}
if h::rd32(m, global::SLOT + 0x14) != 0x00420000 {
    throw "R: want z lifted";
}
print(tag + " ride ok");

// State 2 untouched: the mask plant against a stale
// mask while settled at 2. The re-anchor gate skips,
// and the ride needs state 1, so nothing writes.
poke_disp(m, 1, 0);
poke_slot(m, 0x12345678, 0x00400000, 0xBEEF, 0xBEEF, 2, 0);
call_160f6(m, entry, global::SLOT, 0);
if m.read(0, global::SLOT + 0x36) != 2 {
    throw "K: want state kept";
}
if m.read(0, global::SLOT + 0x37) != 0 {
    throw "K: want mask kept";
}
if h::rd16(m, global::SLOT + 0x2E) != 0xBEEF {
    throw "K: want anchor kept";
}
if h::rd32(m, global::SLOT + 0x08) != 0x12345678 {
    throw "K: want vel kept";
}
if h::rd32(m, global::SLOT + 0x14) != 0x00400000 {
    throw "K: want z kept";
}
print(tag + " kept ok");

    7
}

let vectors = 0;

vectors += run_leg(leg(false), false, "rom");
vectors += run_leg(leg(true), true, "ours");

print("diff_160f6: " + vectors
      + " vectors ok over both images (mask, fall, settle, ground, ride, kept)");
