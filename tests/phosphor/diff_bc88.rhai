// diff_bc88.rhai - ROM-vs-C differential for the $1BC88
// proximity slot swap. Pokes fixtures into work RAM,
// points the call at a link frame with a trap return,
// sets pc to the entry, runs until the trap, then
// asserts the return flag plus the publish, swap,
// velocity, retarget, and kill-tail writes. Throws on
// mismatch.
//
// Wired into check-phosphor. An earlier revision planted
// the trap and stack at five digit $0401xx addresses,
// which land in program ROM ($000000-$07FFFF). Debugger
// writes patch ROM so the fixture read back fine, but the
// routine's own CPU writes to a ROM stack are dropped:
// the loop counter never advanced and every case timed
// out mid-loop. All scratch now lives in work RAM at six
// digit $400xxx addresses, where pushes round-trip.


// Usage:
//   phosphor-script run tests/phosphor/diff_bc88.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate, the
// $24AC6 pointer table is ROM so the pointed-to slots
// are poked in place, and the $24AD6 velocity bytes are
// ROM so the one byte the fixtures index is read live.
// The stack and trap sit in work RAM at $4001xx where
// CPU pushes round-trip; the trap cell holds $4AFC and
// run_until stops before executing it. $1BC88 takes the slot long
// at (A6+8), so the frame is trap, pad, slot. A fault
// mid-call throws out of run_until, and the exceptions
// assert below follows sight_1800f.rhai. Sound delivery
// through the low-RAM $23C handler is out of scope here:
// these scripts assert registers and RAM only, and the
// C sound latch stays host-tested.

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const BASE0 = 0x400018;
const BASE1 = 0x4000FA;
const TAB = 0x400100;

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

// Call the $1BC88 entry with the slot; return D0.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
// $1BC88 runs a link.w A6,-0xC frame, so A6 sits 4
// below the entry SP: the slot long lives at (A6+8),
// the trap return at the entry SP for the final rts.
fn call_bc88(m, slot) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x1BC88);
    m.run_until(0, 0x400160, 5);
    check_clean(m, "bc88");
    m.regs(0)["D0"]
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// The one velocity byte every fixture indexes: the
// position longs stay small so the high word is 0.
let tab0 = m.read(0, 0x24AD6);
print("tab0=" + tab0);

// B0: miss. The pointed-to slots stay zeroed, so both
// records fail the live-mode check. Returns 0 with no
// writes.
poke16(m, 0x400394, 0);
poke16(m, 0x400690, 0);
poke16(m, 0x400692, 0);
poke16(m, 0x400694, 0);
if call_bc88(m, SLOT) != 0 {
    throw "b0: want D0 0";
}
if rd32(m, SLOT) != 0 {
    throw "b0: slot written on miss";
}
print("miss ok");

// Shared hit setup: publish sources, the probe point,
// both player records live with matching words, and a
// zero D6 count for two table iterations.
fn hit_setup(m) {
    poke32(m, 0x400684, 0x00300000);
    poke32(m, 0x400688, 0x00400000);
    poke32(m, 0x40068C, 0x00500000);
    poke16(m, 0x400690, 0x10);
    poke16(m, 0x400692, 0x20);
    poke16(m, 0x400694, 0x30);
    poke16(m, 0x400394, 0);
    m.poke(0, 0x4000FA + 0x18, 1);
    poke32(m, 0x4000FA + 0x0C, 0x00100000);
    poke32(m, 0x4000FA + 0x10, 0x00200000);
    poke32(m, 0x4000FA + 0x14, 0x00300000);
    m.poke(0, 0x4000FA + 0x1A, 0);
    poke32(m, 0x4000FA, 7);
    poke32(m, 0x4000FA + 4, 8);
}

// B1: player hit. Both slots are player marbles, so no
// retarget runs, the table impulse is not quadrupled,
// and the slot velocity sits above the candidate: both
// halves take the negated impulse.
hit_setup(m);
poke32(m, BASE0, 5);
poke32(m, BASE0 + 4, 6);
m.poke(0, BASE0 + 0x58, 0);
m.poke(0, BASE0 + 0x36, 0);
if call_bc88(m, BASE0) != 1 {
    throw "b1: want D0 1";
}
let mag = tab0 << 12;
if rd32(m, BASE0 + 0x0C) != 0x00300000 {
    throw "b1: publish wrong";
}
if rd32(m, BASE0) != ((7 + mag) & 0xFFFFFFFF) ||
   rd32(m, BASE0 + 4) != ((8 + mag) & 0xFFFFFFFF) {
    throw "b1: slot vel wrong";
}
if rd32(m, BASE0 + 0xE2) != ((5 - mag) & 0xFFFFFFFF) ||
   rd32(m, BASE0 + 0xE2 + 4) != ((6 - mag) & 0xFFFFFFFF) {
    throw "b1: cand vel wrong";
}
if rd32(m, BASE0 + 0x68) != 0 || m.read(0, BASE0 + 0x1A) != 0 {
    throw "b1: player slot retargeted";
}
print("player hit ok");

// B2: retarget hit. The scratch slot hits the live
// $400018 record with the slot class set, so the slot
// takes the negated quadrupled impulse and the retarget
// plants the nearest table. Latch effects stay
// host-tested.
hit_setup(m);
poke16(m, 0x400394, 1);
m.poke(0, 0x4000FA + 0x18, 0);
poke32(m, SLOT, 5);
poke32(m, SLOT + 4, 6);
m.poke(0, SLOT + 0x58, 0);
m.poke(0, SLOT + 0x36, 0);
m.poke(0, SLOT + 0x6C, 0xFF);
m.poke(0, SLOT + 0x6C + 1, 0xFF);
poke32(m, SLOT + 0x72, TAB);
m.poke(0, TAB, 0);
m.poke(0, TAB + 1, 0);
m.poke(0, TAB + 6, 20);
m.poke(0, TAB + 7, 20);
m.poke(0, TAB + 12, 0xFF);
m.poke(0, BASE0 + 0x18, 1);
poke32(m, BASE0 + 0x0C, 0x00100000);
poke32(m, BASE0 + 0x10, 0x00200000);
poke32(m, BASE0 + 0x14, 0x00300000);
m.poke(0, BASE0 + 0x1A, 0);
poke32(m, BASE0, 7);
poke32(m, BASE0 + 4, 8);
if call_bc88(m, SLOT) != 1 {
    throw "b2: want D0 1";
}
let mag4b = (tab0 << 12) * 4;
if rd32(m, SLOT) != ((7 + mag4b) & 0xFFFFFFFF) ||
   rd32(m, SLOT + 4) != ((8 + mag4b) & 0xFFFFFFFF) {
    throw "b2: slot vel wrong";
}
if rd32(m, SLOT + 0x6E) != TAB || rd32(m, SLOT + 0x68) != 0x70000 {
    throw "b2: slot retarget wrong";
}
if m.read(0, SLOT + 0x1A) != 0x23 || rd16(m, SLOT + 0x6C) != 0x96 {
    throw "b2: slot retarget plant wrong";
}
if m.read(0, SLOT + 0x56) != 0x14 {
    throw "b2: slot plant bump wrong";
}
if rd32(m, SLOT + 0x0C) != 0x00300000 ||
   rd32(m, SLOT + 0x10) != 0x00400000 ||
   rd32(m, SLOT + 0x14) != 0x00500000 {
    throw "b2: publish wrong";
}
print("retarget hit ok");

// B5: keep-velocity. Same shape, but the published slot
// velocity sits below the candidate longs, so both halves
// take the plain table impulse instead of the negated one
// (the keep branch subtracts the impulse, it does not keep
// the published velocity).
hit_setup(m);
poke32(m, 0x400684, 5);
poke32(m, 0x400688, 6);
poke32(m, 0x40068C, 7);
poke32(m, BASE0, 5);
poke32(m, BASE0 + 4, 6);
m.poke(0, BASE0 + 0x58, 0);
m.poke(0, BASE0 + 0x36, 0);
if call_bc88(m, BASE0) != 1 {
    throw "b5: want D0 1";
}
if rd32(m, BASE0) != 0xFFFF8007 || rd32(m, BASE0 + 4) != 0xFFFF8008 {
    throw "b5: slot keep wrong";
}
if rd32(m, BASE0 + 0xE2) != 0x8005 || rd32(m, BASE0 + 0xE2 + 4) != 0x8006 {
    throw "b5: cand keep wrong";
}
print("keep-velocity ok");

// B3: player-candidate tail. The scratch slot hits the
// live $400018 record with the slot mode set, so the
// tail runs the death jingle and the sub-2 plant on the
// candidate. Latch effects stay host-tested.
hit_setup(m);
poke16(m, 0x400394, 1);
m.poke(0, 0x4000FA + 0x18, 0);
poke32(m, SLOT, 5);
poke32(m, SLOT + 4, 6);
m.poke(0, SLOT + 0x58, 0);
m.poke(0, SLOT + 0x36, 1);
m.poke(0, SLOT + 0x6C, 0xFF);
m.poke(0, SLOT + 0x6C + 1, 0xFF);
poke32(m, SLOT + 0x72, TAB);
m.poke(0, TAB, 0);
m.poke(0, TAB + 1, 0);
m.poke(0, TAB + 6, 20);
m.poke(0, TAB + 7, 20);
m.poke(0, TAB + 12, 0xFF);
m.poke(0, BASE0 + 0x18, 1);
poke32(m, BASE0 + 0x0C, 0x00100000);
poke32(m, BASE0 + 0x10, 0x00200000);
poke32(m, BASE0 + 0x14, 0x00300000);
m.poke(0, BASE0 + 0x1A, 0);
poke32(m, BASE0, 7);
poke32(m, BASE0 + 4, 8);
if call_bc88(m, SLOT) != 1 {
    throw "b3: want D0 1";
}
let mag4 = (tab0 << 12) * 4;
if rd32(m, SLOT) != ((7 + mag4) & 0xFFFFFFFF) ||
   rd32(m, SLOT + 4) != ((8 + mag4) & 0xFFFFFFFF) {
    throw "b3: slot vel wrong";
}
if rd32(m, SLOT + 0x6E) != TAB || rd32(m, SLOT + 0x68) != 0x70000 {
    throw "b3: slot retarget wrong";
}
if rd32(m, BASE0) != 0 || rd32(m, BASE0 + 4) != 0 {
    throw "b3: cand vels not cleared";
}
if m.read(0, BASE0 + 0x1A) != 2 || m.read(0, BASE0 + 0x56) != 2 {
    throw "b3: cand plant mode wrong";
}
if rd32(m, BASE0 + 0x5A) != 0x20FDE {
    throw "b3: cand setup block wrong";
}
if m.read(0, BASE0 + 0x18) != 1 {
    throw "b3: cand mode touched";
}
print("player-candidate tail ok");

// B4: stranger-candidate tail. The player slot hits the
// live scratch record with the slot mode set, so the
// tail grants one award to the live base record, latches
// mode 2 on the candidate, and plants sub-2. The t2/t3
// award tables are ROM: their idx-3 entries are read
// live.
poke32(m, 0x400684, 0x00300000);
poke32(m, 0x400688, 0x00400000);
poke32(m, 0x40068C, 0x00500000);
poke16(m, 0x400690, 0x10);
poke16(m, 0x400692, 0x20);
poke16(m, 0x400694, 0x30);
poke16(m, 0x400394, 1);
m.poke(0, 0x4000FA + 0x18, 0);
poke32(m, BASE0, 5);
poke32(m, BASE0 + 4, 6);
m.poke(0, BASE0 + 0x58, 0);
m.poke(0, BASE0 + 0x36, 1);
m.poke(0, BASE0 + 0x18, 1);
m.poke(0, BASE0 + 0x19, 5);
poke32(m, BASE0 + 0xBC, 0);
poke16(m, 0x400396, 1);
poke32(m, 0x40039C, 0);
let c2 = rd32(m, 0x24AC6 + 8);
poke32(m, c2, 7);
poke32(m, c2 + 4, 8);
m.poke(0, c2 + 0x18, 1);
poke32(m, c2 + 0x0C, 0x00100000);
poke32(m, c2 + 0x10, 0x00200000);
poke32(m, c2 + 0x14, 0x00300000);
m.poke(0, c2 + 0x1A, 0);
m.poke(0, c2 + 0x6C, 0xFF);
m.poke(0, c2 + 0x6C + 1, 0xFF);
poke32(m, c2 + 0x72, TAB);
m.poke(0, TAB, 0);
m.poke(0, TAB + 1, 0);
m.poke(0, TAB + 6, 20);
m.poke(0, TAB + 7, 20);
m.poke(0, TAB + 12, 0xFF);
if call_bc88(m, BASE0) != 1 {
    throw "b4: want D0 1";
}
let t2v = rd16(m, 0x23CD4 + 6);
let t3v = rd32(m, 0x23CF6 + 12);
if rd32(m, BASE0 + 0xBC) != t2v {
    throw "b4: grant score wrong";
}
if m.read(0, 0x40039C) != 0x20 {
    throw "b4: grant flag wrong";
}
if rd32(m, BASE0 + 0xD4) != t3v {
    throw "b4: grant addr wrong";
}
if rd32(m, c2) != 0 || rd32(m, c2 + 4) != 0 {
    throw "b4: cand vels not cleared";
}
if m.read(0, c2 + 0x18) != 2 {
    throw "b4: cand mode not latched";
}
if m.read(0, c2 + 0x1A) != 2 || m.read(0, c2 + 0x56) != 2 {
    throw "b4: cand plant mode wrong";
}
if rd32(m, c2 + 0x5A) != 0x20FDE {
    throw "b4: cand setup block wrong";
}
if rd32(m, c2 + 0x68) != 0x70000 || rd32(m, c2 + 0x6E) != TAB {
    throw "b4: cand retarget wrong";
}
print("stranger-candidate tail ok");
