// diff_160f6.rhai - ROM-vs-C differential for the $160F6
// support scan. Pokes a scratch slot plus the display
// globals the scan reads, lays a trap return plus the
// slot and ground arguments, sets pc to the entry, and
// asserts the support mask, the settle state, and the
// ride height. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_160f6.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The
// stack sits at $401280, below $40200 where CPU pushes
// round-trip and clear of the live slots (see
// diff_17934.rhai), and the trap cell holds $4AFC with
// run_until stopping before executing it. $160F6 takes
// the slot long at (SP+4) and the ground long at (SP+8):
// the 8-bit support mask comes from the display flags,
// tile indices, fractions, and heights, the +0x36 state
// settles (0 on a short fall, 2 past $60000 of air, 1
// with the tile anchor while supported), and the ride
// folds the winning height into the slot z. Both sound
// arms stay shut: every case runs class $12, which the
// ROM exempts from the $158AC call. A fault mid-call
// throws out of run_until, and the exceptions assert
// below follows sight_1800f.rhai. Every case re-pokes
// each byte the routine reads, including zeros.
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

const TRAP = 0x400160;
const STK = 0x401280;
const SLOT = 0x400800;

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Call the $160F6 entry with the slot and ground longs.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_160f6(m, slot, ground) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401280 + 4, slot);
    poke32(m, 0x401280 + 8, ground);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x160F6);
    m.run_until(0, 0x400160, 30);
    check_clean(m, "160f6");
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
    poke16(m, 0x400674, h74);
    poke16(m, 0x400676, 0);
    poke16(m, 0x400678, 0);
    poke16(m, 0x40067A, 0);
    poke16(m, 0x40067C, 0);
    poke16(m, 0x40067E, 0);
    poke16(m, 0x400680, 0);
    poke16(m, 0x400682, 0);
    poke16(m, 0x400696, 16);
    poke16(m, 0x400698, 20);
    poke16(m, 0x40069A, 16);
    poke16(m, 0x40069C, 20);
    poke16(m, 0x40069E, 2);
    poke16(m, 0x4006A0, 0);
}

// Scratch slot: velocity, height, tile anchor, state,
// mask, and the silent $12 class.
fn poke_slot(m, vel, z, a2e, a30, st, msk) {
    poke32(m, 0x400800 + 0x08, vel);
    poke32(m, 0x400800 + 0x14, z);
    poke16(m, 0x400800 + 0x2E, a2e);
    poke16(m, 0x400800 + 0x30, a30);
    m.poke(0, 0x400800 + 0x36, st);
    m.poke(0, 0x400800 + 0x37, msk);
    m.poke(0, 0x400800 + 0x58, 0x12);
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Mask plant: bit 0 through flag $66C with height 0.
// Settles to state 1 with the tile anchor; order 1
// against height 0 leaves z alone.
poke_disp(m, 1, 0);
poke_slot(m, 0, 0x00400000, 0, 0, 0, 0);
call_160f6(m, SLOT, 0);
if m.read(0, SLOT + 0x36) != 1 {
    throw "M: want state 1";
}
if m.read(0, SLOT + 0x37) != 1 {
    throw "M: want mask 1";
}
if rd16(m, SLOT + 0x2E) != 16 {
    throw "M: want anchor x 16";
}
if rd16(m, SLOT + 0x30) != 20 {
    throw "M: want anchor y 20";
}
if rd32(m, SLOT + 0x08) != 0xFFFFA000 {
    throw "M: want vel A000";
}
if rd32(m, SLOT + 0x14) != 0x00400000 {
    throw "M: want z kept";
}
print("mask ok");

// Tall fall: no mask bits, z a full $100000 above
// ground. Settles to state 2 with the anchor; the $12
// class keeps the $158AC arm shut.
poke_disp(m, 0, 0);
poke_slot(m, 0, 0x00100000, 0, 0, 0, 0);
call_160f6(m, SLOT, 0);
if m.read(0, SLOT + 0x36) != 2 {
    throw "F1: want state 2";
}
if rd16(m, SLOT + 0x2E) != 16 {
    throw "F1: want anchor x 16";
}
if rd16(m, SLOT + 0x30) != 20 {
    throw "F1: want anchor y 20";
}
if rd32(m, SLOT + 0x08) != 0xFFFFA000 {
    throw "F1: want vel A000";
}
if rd32(m, SLOT + 0x14) != 0x00100000 {
    throw "F1: want z kept";
}
print("fall ok");

// Short settle: no mask bits, z only $10000 above
// ground. Clears to state 0 with velocity 0 and
// leaves the anchor alone.
poke_disp(m, 0, 0);
poke_slot(m, 0x12345678, 0x00010000, 0xBEEF, 0xBEEF, 0, 0);
call_160f6(m, SLOT, 0);
if m.read(0, SLOT + 0x36) != 0 {
    throw "F0: want state 0";
}
if rd32(m, SLOT + 0x08) != 0 {
    throw "F0: want vel 0";
}
if rd16(m, SLOT + 0x2E) != 0xBEEF {
    throw "F0: want anchor kept";
}
if rd32(m, SLOT + 0x14) != 0x00010000 {
    throw "F0: want z kept";
}
print("settle ok");

// Grounded fall: the same tall z, but ground passed
// $B0000 leaves only $50000 of air, under the $60000
// trip. Settles to 0, proving the ground long is read.
poke_disp(m, 0, 0);
poke_slot(m, 0x12345678, 0x00100000, 0xBEEF, 0xBEEF, 0, 0);
call_160f6(m, SLOT, 0xB0000);
if m.read(0, SLOT + 0x36) != 0 {
    throw "G: want state 0";
}
if rd32(m, SLOT + 0x08) != 0 {
    throw "G: want vel 0";
}
print("ground ok");

// Ride: the mask plant again, already anchored, with
// the bit-0 height raised to 3. The mask re-derives
// to $01 (no re-anchor) and the ride folds height 3
// past order 1, lifting z by $20000.
poke_disp(m, 1, 3);
poke_slot(m, 0xFFFFA000, 0x00400000, 16, 20, 1, 1);
call_160f6(m, SLOT, 0);
if m.read(0, SLOT + 0x36) != 1 {
    throw "R: want state 1";
}
if m.read(0, SLOT + 0x37) != 1 {
    throw "R: want mask 1";
}
if rd32(m, SLOT + 0x14) != 0x00420000 {
    throw "R: want z lifted";
}
print("ride ok");

// State 2 untouched: the mask plant against a stale
// mask while settled at 2. The re-anchor gate skips,
// and the ride needs state 1, so nothing writes.
poke_disp(m, 1, 0);
poke_slot(m, 0x12345678, 0x00400000, 0xBEEF, 0xBEEF, 2, 0);
call_160f6(m, SLOT, 0);
if m.read(0, SLOT + 0x36) != 2 {
    throw "K: want state kept";
}
if m.read(0, SLOT + 0x37) != 0 {
    throw "K: want mask kept";
}
if rd16(m, SLOT + 0x2E) != 0xBEEF {
    throw "K: want anchor kept";
}
if rd32(m, SLOT + 0x08) != 0x12345678 {
    throw "K: want vel kept";
}
if rd32(m, SLOT + 0x14) != 0x00400000 {
    throw "K: want z kept";
}
print("kept ok");

print("160f6 ok: mask, fall, settle, ground, ride, kept");
