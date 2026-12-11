// diff_158f6.rhai - ROM-vs-C differential for the $158F6
// marble dispatcher and the $158CC two-entry walk. $158F6
// takes the slot long on the stack: the prologue pushes
// only A2, so with a7 set straight at the frame the slot
// sits at stack+4. $158CC takes no arguments and walks
// the fixed $4009A4/$400A20 pair, so its frame holds only
// the trap return. Each case lays the trap, sets sr, a7,
// and pc, runs until the trap, then asserts. Throws on
// mismatch. A fault mid-call throws out of run_until,
// and the exceptions assert below follows sight_1800f.rhai.
//
// Arms: D0 skips dead slots through the live $158CC walk;
// D1 runs the countdown trio (retarget plus syncpos,
// mover, shell); D3 runs the dollar countdown; D2 and
// D2f run the status-2 stepper chain (rstep, scroll,
// gate) with the scroll flag set and clear.
//
// Settled live (Ghidra plus Phosphor, not the model):
// the $1B9CC flag byte reads the low byte of the leftover
// pushed slot long, so the marble path ($4009A4/$400A20)
// always leaves it nonzero and a scratch slot at $400B00
// leaves it zero. The $1281C gate passes non-player (1)
// into $264AA, which the C port spells kind 1 (primary 0
// maps to kind 1); the handover note saying kind 2 names
// the wrong arm, and the bead's kind-1 reading is the one
// the ROM confirms.
//
// Aliased publish block: the ROM always publishes through
// the fixed $400680 block, so $1BB50 rewrites $400696 and
// $400698 and the compare can fire $1CABA. The host
// suite splits disp away from those cells, so its d2-out
// and d2f-tile vectors do not transfer: the model
// predicted the rebuild (d2 out 0) and the live ROM
// agrees, while the host test's fill-survives comment
// describes its split config only. The /tmp C probe runs
// the C port over these exact ROM-absolute bytes with
// disp aliased to $400680 and prints host-identical values
// for every asserted cell; the live runs below confirm
// them, including the in-range gate keep.
//
// Cleared mode byte, which decides the D1 velocities:
// $121B8 calls $29CCE unconditionally at $12368, and
// $29CCE saves slot+0x58 to D3b at $29D32, clears it at
// $29D36, and never puts it back. The whole body down to
// the $2B22E rts holds no `move.b D3b,(0x58,A2)`: every
// write to +0x58 comes off a live record (`move.b
// (0x1F,A3),(0x58,A2)`), and on the dead-record path
// ($400A9C+0x18 zero, branch at $29D48) the 25-record loop
// at $2B0F6 falls into the $2B108 tail, which reads +0x58
// for the mark lists only. So the tail mode read at $12744
// sees 0, not the staged 0x17, and the $25E7C fold runs in
// mode 0 over the mover outputs 0x1FC2/0x2C79. Folded
// through the real curve at $1EEF8 (512, 1024, 1792,
// 3072, ..., reached by the hardcoded `moveal #$1EEF8,A1`
// at $25EDE) that lands on 0x1DAF/0x2A22, which is what
// the live ROM and the C port both produce. An earlier
// probe run showed 0x1F35/0x2C4B only because it aimed the
// port's eef8 field at an unstaged RAM cell and folded
// through an all-zero curve; with the curve staged the two
// agree cell for cell, so there is no port fix owed here.
//
// Mode-0x24 mover arm, which decides the D3 velocities:
// $182BA calls $15DB6 first (at $182C4), and
// that resets the slot mode from 0x24 to 0x20 before the
// 0x24 test at $183E2, so the e-scaling at $183EA never
// runs on this arm. Live, the D2 and D3 registers both
// hold 10916 at $183E2 and the mover leaves
// 0x2AA4/0x2AA4, which the mode-0 fold then takes to
// 0x2875/0x2875. The port agrees once its mover reads the
// real tables: $182E2 indexes the slot pointer table at
// the hardcoded $1EFF6 ($400018, $4000FA, $4009A4,
// $400A20, ...) and the mover's rescale curve is the same
// $1EEF8 table, so a probe aiming either field at an
// unstaged RAM cell diverged on this arm for the same
// reason the D1 velocities did.
//
// Host vectors: tests/models/atl_model.py (D0/D1/D3/D2)
// and tests/test_slots.c (D0/D1/D3/D2/D2f).
//
// Usage:
//   phosphor-script run tests/phosphor/diff_158f6.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every fixture byte
// the routine reads. The stack sits at $401280; the trap
// cell holds $4AFC and run_until stops before executing
// it. The $401C28 extent cache, the $40066A support
// block, the pi binding at $400474, and the sight bitmap
// at $400F00 ride along per case; the countdown and
// trio arms also stage the live chaser at $400018, the
// count word, and the fixed record list at $400E00.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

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

// Call the $158F6 entry with the slot long. The prologue
// pushes one register, so the slot sits at stack+4.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_158f6(m, slot) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x158F6);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "158f6");
}

// Call the $158CC walk. It takes no arguments: the stack
// holds only the trap return.
fn call_158cc(m) {
    poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x158CC);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "158cc");
}

// Shared globals: publish block, support block, extent
// cache, queue, player slots, count word, pi binding,
// T65A scratch, EXTB word, flag cells, display words,
// gate scan state, and the sight bitmap guard. Every
// case calls this first, then stages its own slot and
// arm cells.
fn stage_globals(m) {
    poke32(m, 0x400684, 0);
    poke32(m, 0x400688, 0);
    poke32(m, 0x40068C, 0);
    poke16(m, 0x400690, 0);
    poke16(m, 0x400692, 0);
    poke16(m, 0x400694, 0);
    poke16(m, 0x40069A, 0);
    poke16(m, 0x40069C, 0);
    poke16(m, 0x40069E, 0);
    poke16(m, 0x4006A0, 0);
    poke16(m, 0x4006A2, 0);
    poke16(m, 0x4006A4, 0);
    poke16(m, 0x4006A6, 0);
    m.write_bytes(0, 0x40066A, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, 0x401C28, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.poke(0, 0x4003BC, 0xFF);
    poke16(m, 0x400396, 2);
    poke8(m, 0x400018 + 0x18, 0);
    poke8(m, 0x4000FA + 0x18, 0);
    poke32(m, 0x400474, 0x400C00);
    poke32(m, 0x400C00, 0x400C80);
    poke16(m, 0x400C00 + 0x18, 0);
    poke32(m, 0x40065A, 0x400D00);
    poke16(m, 0x400D00 + 0x2CE, 0);
    poke16(m, 0x400478, 0x100);
    poke8(m, 0x400666, 0);
    poke8(m, 0x400668, 0);
    poke16(m, 0x400394, 0);
    poke16(m, 0x400390, 0);
    poke8(m, 0x4003BA, 0);
    poke16(m, 0x40045C, 0);
    poke8(m, 0x400F00 + 3, 0xFF);
}

// Zero a slot record whole before staging it. The C probe
// memsets its whole map between arms, so a live arm that
// only re-poked the fields it cares about would inherit
// whatever the arm before it left in the rest of the
// record and stop being comparable: the D3 velocities move
// from 0x2875 to 0x1DAF on leftover chaser state alone.
// Records reach +0xC4 (the $183C6 rescale accumulator), so
// 0xD0 covers one whole; marble slots sit 0x7C apart and
// genuinely overlap at that width in the ROM's own layout,
// which is why each arm clears first and stages after.
fn clear_slot(m, slot) {
    let z = [];
    for i in 0..0xD0 {
        z.push(0);
    }
    m.write_bytes(0, slot, z);
}

// Live chaser at $400018 for the trio mover, mirroring
// the host wbase slot. The second chase slot stays dead.
fn stage_chaser(m) {
    clear_slot(m, 0x400018);
    poke8(m, 0x400018 + 0x18, 1);
    poke8(m, 0x400018 + 0x1B, 7);
    poke8(m, 0x400018 + 0x1A, 1);
    poke32(m, 0x400018 + 0x0C, 0x00800000);
    poke32(m, 0x400018 + 0x10, 0x00800000);
    poke8(m, 0x400018 + 0x36, 0);
}

// Fixed record list for the retarget waypoint pick.
fn stage_reclist(m) {
    m.write_bytes(0, 0x400E00, [2, 3, 0, 0, 0, 0, 0xFF]);
}

// Trio slot: countdown-armed marble with an out-of-range
// y for the shell gate arm.
fn stage_trio(m, slot) {
    clear_slot(m, slot);
    poke8(m, slot + 0x18, 1);
    poke8(m, slot + 0x1A, 0x21);
    poke16(m, slot + 0x6C, 1);
    poke32(m, slot + 0x0C, 0x00000080);
    poke32(m, slot + 0x10, 0x00000080);
    poke32(m, slot + 0x14, 0);
    poke32(m, slot + 0x00, 0);
    poke32(m, slot + 0x04, 0);
    poke32(m, slot + 0x08, 0);
    poke16(m, slot + 0x20, 0x0200);
    poke8(m, slot + 0x1B, 7);
    poke8(m, slot + 0x58, 0x17);
    poke8(m, slot + 0x59, 3);
    poke32(m, slot + 0x72, 0x400E00);
}

// Status-2 slot: stepper ticks, scroll publishes over an
// in-range packed y, gate keeps the slot.
fn stage_step(m, slot) {
    clear_slot(m, slot);
    poke8(m, slot + 0x18, 2);
    poke8(m, slot + 0x1A, 0x20);
    poke8(m, slot + 0x1B, 7);
    poke32(m, slot + 0x00, 0);
    poke32(m, slot + 0x04, 0);
    poke32(m, slot + 0x08, 0);
    poke32(m, slot + 0x0C, 0x00800000);
    poke32(m, slot + 0x10, 0x00800000);
    poke32(m, slot + 0x14, 0x00400000);
    poke16(m, slot + 0x20, 0x0200);
    poke8(m, slot + 0x24, 0);
    poke8(m, slot + 0x25, 0);
    poke8(m, slot + 0x58, 0x12);
    poke8(m, slot + 0x59, 0);
    poke32(m, slot + 0x1E, 0);
    poke32(m, slot + 0x22, 0);
    poke8(m, slot + 0x5F, 0);
    poke8(m, slot + 0x60, 5);
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// D0: the walk skips dead slots. The flag residue never
// reaches the scroll on this path.
stage_globals(m);
poke8(m, 0x4009A4 + 0x18, 0);
poke8(m, 0x4009A4 + 0x1A, 0x21);
poke8(m, 0x400A20 + 0x18, 0);
call_158cc(m);
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "d0: want marb0 skipped";
}
if m.read(0, 0x4009A4 + 0x1A) != 0x21 {
    throw "d0: want marb0 mode kept";
}
if m.read(0, 0x400A20 + 0x18) != 0 {
    throw "d0: want marb1 skipped";
}
print("d0 ok");

// D1: countdown trio. The $21 arm retargets (mode 0x23,
// push 0x70000, record list head), then syncpos, mover,
// and shell run. The shell gate stays shut on the
// out-of-range packed y.
stage_globals(m);
stage_chaser(m);
stage_reclist(m);
stage_trio(m, 0x4009A4);
poke16(m, 0x400696, 16);
poke16(m, 0x40097E, 0xFEAC);
poke8(m, 0x400A20 + 0x18, 0);
call_158f6(m, 0x4009A4);
if m.read(0, 0x4009A4 + 0x1A) != 0x23 {
    throw "d1: want mode 23";
}
if rd32(m, 0x4009A4) != 0x00001DAF {
    throw "d1: want vel 1DAF got " + rd32(m, 0x4009A4);
}
if rd32(m, 0x4009A4 + 4) != 0x00002A22 {
    throw "d1: want vely 2A22 got " + rd32(m, 0x4009A4 + 4);
}
if rd32(m, 0x4009A4 + 0x6E) != 0x400E00 {
    throw "d1: want rec list";
}
if rd16(m, 0x4009A4 + 0x20) != 0xFF00 {
    throw "d1: want y FF00";
}
if rd32(m, 0x4009A4 + 0x1E) != 0x0088FF00 {
    throw "d1: want hist";
}
if rd32(m, 0x4009A4 + 0x22) != 0x00000200 {
    throw "d1: want hist2";
}
if m.read(0, 0x4009A4 + 0x1C) != 0 {
    throw "d1: want gate shut";
}
if rd32(m, 0x4009A4 + 0x68) != 0x00070000 {
    throw "d1: want push";
}
if m.read(0, 0x4009A4 + 0x1D) != 7 {
    throw "d1: want dir";
}
print("d1 ok");

// D3: dollar countdown. Ticks to 1 without firing, then
// the trio folds the mode to 0x20.
stage_globals(m);
stage_chaser(m);
stage_reclist(m);
stage_trio(m, 0x4009A4);
poke8(m, 0x4009A4 + 0x1A, 0x24);
poke8(m, 0x4009A4 + 0x56, 2);
poke16(m, 0x400696, 16);
poke16(m, 0x40097E, 0xFEAC);
poke8(m, 0x400A20 + 0x18, 0);
call_158f6(m, 0x4009A4);
if m.read(0, 0x4009A4 + 0x1A) != 0x20 {
    throw "d3: want mode 20";
}
if m.read(0, 0x4009A4 + 0x56) != 1 {
    throw "d3: want count 1";
}
if rd32(m, 0x4009A4 + 0x68) != 0x00070000 {
    throw "d3: want push";
}
if rd32(m, 0x4009A4) != 0x00002875 {
    throw "d3: want vel 2875 got " + rd32(m, 0x4009A4);
}
if rd32(m, 0x4009A4 + 4) != 0x00002875 {
    throw "d3: want vely 2875 got " + rd32(m, 0x4009A4 + 4);
}
print("d3 ok");

// D2: status-2 with the flag set (slot low byte 0xA4).
// The stepper ticks, the scroll publishes the 0x80 point
// to tile 16 with the invalidate, the head extent block
// rebuilds to zero, and the gate keeps the in-range slot.
stage_globals(m);
poke16(m, 0x40097E, 0x40);
poke16(m, 0x400696, 0);
poke16(m, 0x400698, 0);
stage_step(m, 0x4009A4);
poke8(m, 0x400A20 + 0x18, 0);
m.write_bytes(0, 0x401C28, [0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF]);
call_158f6(m, 0x4009A4);
if m.read(0, 0x4009A4 + 0x5F) != 1 {
    throw "d2: want tick";
}
if rd16(m, 0x400690) != 0x80 {
    throw "d2: want pub";
}
if rd16(m, 0x400692) != 0x80 {
    throw "d2: want puby";
}
if rd16(m, 0x400696) != 16 {
    throw "d2: want tile 16";
}
if rd16(m, 0x400698) != 16 {
    throw "d2: want tiley 16";
}
if rd32(m, 0x401C28) != 0 {
    throw "d2: want out zero";
}
if rd32(m, 0x4009A4 + 0x1E) != 0x00880054 {
    throw "d2: want hist";
}
if rd16(m, 0x4009A4 + 0x20) != 0x0054 {
    throw "d2: want y 54";
}
if m.read(0, 0x4009A4 + 0x1C) != 1 {
    throw "d2: want gate kept";
}
if rd32(m, 0x4009A4) != 0 {
    throw "d2: want vel kept";
}
if rd32(m, 0x4009A4 + 0x14) != 0x00400000 {
    throw "d2: want z kept";
}
if m.read(0, 0x4009A4 + 0x1A) != 0x20 {
    throw "d2: want mode kept";
}
print("d2 ok");

// D2f: status-2 with the flag clear (scratch slot low
// byte zero). Same expectations: the plant skips, the
// publish still moves the indices, and the rebuild still
// zeroes the head block.
stage_globals(m);
poke16(m, 0x40097E, 0x40);
poke16(m, 0x400696, 0);
poke16(m, 0x400698, 0);
stage_step(m, 0x400B00);
m.write_bytes(0, 0x401C28, [0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF]);
call_158f6(m, 0x400B00);
if m.read(0, 0x400B00 + 0x5F) != 1 {
    throw "d2f: want tick";
}
if rd16(m, 0x400696) != 16 {
    throw "d2f: want tile 16";
}
if rd16(m, 0x400698) != 16 {
    throw "d2f: want tiley 16";
}
if rd32(m, 0x401C28) != 0 {
    throw "d2f: want out zero";
}
if rd32(m, 0x400B00 + 0x1E) != 0x00880054 {
    throw "d2f: want hist";
}
if rd16(m, 0x400B00 + 0x20) != 0x0054 {
    throw "d2f: want y 54";
}
if m.read(0, 0x400B00 + 0x1C) != 1 {
    throw "d2f: want gate kept";
}
print("d2f ok");
