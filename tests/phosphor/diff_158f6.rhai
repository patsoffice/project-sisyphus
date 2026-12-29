// diff_158f6.rhai - ROM-vs-C differential for the $158F6
// marble dispatcher and the $158CC two-entry walk. $158F6
// takes the slot long on the stack: the prologue pushes
// only A2, so with a7 set straight at the frame the slot
// sits at stack+4. $158CC takes no arguments and walks the
// fixed $4009A4/$400A20 pair, so its frame holds only the
// trap return. Each case lays the trap, sets sr, a7, and
// pc, runs until the trap, then asserts. Throws on
// mismatch.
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
// the routine reads. The $401C28 extent cache, the $40066A
// support block, the pi binding at $400474, and the sight
// bitmap at $400F00 ride along per case; the countdown and
// trio arms also stage the live chaser at $400018, the
// count word, and the fixed record list at $400E00.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. Both $158CC and $158F6 are
// substituted, so the entry patches have to be in the image this
// script plants into; taking the machine --machine binds would plant
// Atari's code and compare it with itself.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// THE SEVEN CALLEES THAT ARE PORTS. $25FC2, $1B9CC, $1281C, $182BA,
// $121B8, $253BC and $160D4 are all substituted, so sis_marble_dispatch
// calls them directly and their ROM entries are never reached: the order
// leg at the foot of this file would see the status-2 chain as NO calls
// at all without these, and the mover would go missing from the tail of
// three.
//
// $160D4 WAS THE LAST ONE STOPPED AT BY ADDRESS, and porting it made o3
// and o4 read the countdown trio as a pair: the retarget simply vanished
// from the front of the list. Every entry in this table is a resolved
// symbol now, so there is no address left here to rot that way.
//
// $121B8 JOINED THEM AND THE TAIL OF THREE READ AS FOUR: with the
// breakpoint left on its ROM entry the order leg no longer stopped at
// the shell, so it ran INTO it and stopped at the track and gate calls
// nested inside, which step_over had been hiding all along. Nothing
// about the chain changed; only where the shell can be stopped at.
let SYM_RSTEP = m.address(0, "sis_anim_step");
let SYM_TRACK = m.address(0, "sis_screen_track");
let SYM_GATE = m.address(0, "sis_gate");
let SYM_MOVER = m.address(0, "sis_roll_steer");
let SYM_SHELL = m.address(0, "sis_roll_frame");
let SYM_HEAD = m.address(0, "sis_mark_footing");
let SYM_RETARGET = m.address(0, "sis_retarget");
if SYM_RSTEP == () || SYM_TRACK == () || SYM_GATE == ()
   || SYM_MOVER == () || SYM_SHELL == () || SYM_HEAD == ()
   || SYM_RETARGET == () {
    throw "158f6: sis_anim_step, sis_screen_track, sis_gate, " +
        "sis_roll_steer, sis_roll_frame or sis_retarget did not " +
        "resolve, so a chain would read as no calls at all";
}

// The seven symbols, as one table the order leg walks. A Rhai `fn` sees
// neither this nor a const, so calls_of takes it as a parameter.
let CALLEES = [
    #{ "at": SYM_RETARGET, "tag": "retarget" },
    #{ "at": SYM_HEAD, "tag": "head" },
    #{ "at": SYM_MOVER, "tag": "mover" },
    #{ "at": SYM_SHELL, "tag": "shell" },
    #{ "at": SYM_RSTEP, "tag": "rstep" },
    #{ "at": SYM_TRACK, "tag": "trail" },
    #{ "at": SYM_GATE, "tag": "gate" },
];

// Call the $158F6 entry with the slot long. The prologue
// pushes one register, so the slot sits at stack+4.
fn call_158f6(m, slot) {
    h::plant(m, 0x401280, 0x158F6, "158f6", 300, [slot]);
}

// Call the $158CC walk. It takes no arguments: the stack
// holds only the trap return.
fn call_158cc(m) {
    h::plant(m, 0x401280, 0x158CC, "158cc", 300, []);
}

// Shared globals: publish block, support block, extent
// cache, queue, player slots, count word, pi binding,
// T65A scratch, EXTB word, flag cells, display words,
// gate scan state, and the sight bitmap guard. Every
// case calls this first, then stages its own slot and
// arm cells.
fn stage_globals(m) {
    h::poke32(m, 0x400684, 0);
    h::poke32(m, 0x400688, 0);
    h::poke32(m, 0x40068C, 0);
    h::poke16(m, 0x400690, 0);
    h::poke16(m, 0x400692, 0);
    h::poke16(m, 0x400694, 0);
    h::poke16(m, 0x40069A, 0);
    h::poke16(m, 0x40069C, 0);
    h::poke16(m, 0x40069E, 0);
    h::poke16(m, 0x4006A0, 0);
    h::poke16(m, 0x4006A2, 0);
    h::poke16(m, 0x4006A4, 0);
    h::poke16(m, 0x4006A6, 0);
    m.write_bytes(0, 0x40066A, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, 0x401C28, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.poke(0, 0x4003BC, 0xFF);
    h::poke16(m, 0x400396, 2);
    h::poke8(m, 0x400018 + 0x18, 0);
    h::poke8(m, 0x4000FA + 0x18, 0);
    h::poke32(m, 0x400474, 0x400C00);
    h::poke32(m, 0x400C00, 0x400C80);
    h::poke16(m, 0x400C00 + 0x18, 0);
    h::poke32(m, 0x40065A, 0x400D00);
    h::poke16(m, 0x400D00 + 0x2CE, 0);
    h::poke16(m, 0x400478, 0x100);
    h::poke8(m, 0x400666, 0);
    h::poke8(m, 0x400668, 0);
    h::poke16(m, 0x400394, 0);
    h::poke16(m, 0x400390, 0);
    h::poke8(m, 0x4003BA, 0);
    h::poke16(m, 0x40045C, 0);
    h::poke8(m, 0x400F00 + 3, 0xFF);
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
    h::poke8(m, 0x400018 + 0x18, 1);
    h::poke8(m, 0x400018 + 0x1B, 7);
    h::poke8(m, 0x400018 + 0x1A, 1);
    h::poke32(m, 0x400018 + 0x0C, 0x00800000);
    h::poke32(m, 0x400018 + 0x10, 0x00800000);
    h::poke8(m, 0x400018 + 0x36, 0);
}

// Fixed record list for the retarget waypoint pick.
fn stage_reclist(m) {
    m.write_bytes(0, 0x400E00, [2, 3, 0, 0, 0, 0, 0xFF]);
}

// Trio slot: countdown-armed marble with an out-of-range
// y for the shell gate arm.
fn stage_trio(m, slot) {
    clear_slot(m, slot);
    h::poke8(m, slot + 0x18, 1);
    h::poke8(m, slot + 0x1A, 0x21);
    h::poke16(m, slot + 0x6C, 1);
    h::poke32(m, slot + 0x0C, 0x00000080);
    h::poke32(m, slot + 0x10, 0x00000080);
    h::poke32(m, slot + 0x14, 0);
    h::poke32(m, slot + 0x00, 0);
    h::poke32(m, slot + 0x04, 0);
    h::poke32(m, slot + 0x08, 0);
    h::poke16(m, slot + 0x20, 0x0200);
    h::poke8(m, slot + 0x1B, 7);
    h::poke8(m, slot + 0x58, 0x17);
    h::poke8(m, slot + 0x59, 3);
    h::poke32(m, slot + 0x72, 0x400E00);
}

// Status-2 slot: stepper ticks, scroll publishes over an
// in-range packed y, gate keeps the slot.
fn stage_step(m, slot) {
    clear_slot(m, slot);
    h::poke8(m, slot + 0x18, 2);
    h::poke8(m, slot + 0x1A, 0x20);
    h::poke8(m, slot + 0x1B, 7);
    h::poke32(m, slot + 0x00, 0);
    h::poke32(m, slot + 0x04, 0);
    h::poke32(m, slot + 0x08, 0);
    h::poke32(m, slot + 0x0C, 0x00800000);
    h::poke32(m, slot + 0x10, 0x00800000);
    h::poke32(m, slot + 0x14, 0x00400000);
    h::poke16(m, slot + 0x20, 0x0200);
    h::poke8(m, slot + 0x24, 0);
    h::poke8(m, slot + 0x25, 0);
    h::poke8(m, slot + 0x58, 0x12);
    h::poke8(m, slot + 0x59, 0);
    h::poke32(m, slot + 0x1E, 0);
    h::poke32(m, slot + 0x22, 0);
    h::poke8(m, slot + 0x5F, 0);
    h::poke8(m, slot + 0x60, 5);
}

h::arm_trap(m);

// D0: the walk skips dead slots. The flag residue never
// reaches the scroll on this path.
stage_globals(m);
h::poke8(m, 0x4009A4 + 0x18, 0);
h::poke8(m, 0x4009A4 + 0x1A, 0x21);
h::poke8(m, 0x400A20 + 0x18, 0);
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
h::poke16(m, 0x400696, 16);
h::poke16(m, 0x40097E, 0xFEAC);
h::poke8(m, 0x400A20 + 0x18, 0);
call_158f6(m, 0x4009A4);
if m.read(0, 0x4009A4 + 0x1A) != 0x23 {
    throw "d1: want mode 23";
}
if h::rd32(m, 0x4009A4) != 0x00001DAF {
    throw "d1: want vel 1DAF got " + h::rd32(m, 0x4009A4);
}
if h::rd32(m, 0x4009A4 + 4) != 0x00002A22 {
    throw "d1: want vely 2A22 got " + h::rd32(m, 0x4009A4 + 4);
}
if h::rd32(m, 0x4009A4 + 0x6E) != 0x400E00 {
    throw "d1: want rec list";
}
if h::rd16(m, 0x4009A4 + 0x20) != 0xFF00 {
    throw "d1: want y FF00";
}
if h::rd32(m, 0x4009A4 + 0x1E) != 0x0088FF00 {
    throw "d1: want hist";
}
if h::rd32(m, 0x4009A4 + 0x22) != 0x00000200 {
    throw "d1: want hist2";
}
if m.read(0, 0x4009A4 + 0x1C) != 0 {
    throw "d1: want gate shut";
}
if h::rd32(m, 0x4009A4 + 0x68) != 0x00070000 {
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
h::poke8(m, 0x4009A4 + 0x1A, 0x24);
h::poke8(m, 0x4009A4 + 0x56, 2);
h::poke16(m, 0x400696, 16);
h::poke16(m, 0x40097E, 0xFEAC);
h::poke8(m, 0x400A20 + 0x18, 0);
call_158f6(m, 0x4009A4);
if m.read(0, 0x4009A4 + 0x1A) != 0x20 {
    throw "d3: want mode 20";
}
if m.read(0, 0x4009A4 + 0x56) != 1 {
    throw "d3: want count 1";
}
if h::rd32(m, 0x4009A4 + 0x68) != 0x00070000 {
    throw "d3: want push";
}
if h::rd32(m, 0x4009A4) != 0x00002875 {
    throw "d3: want vel 2875 got " + h::rd32(m, 0x4009A4);
}
if h::rd32(m, 0x4009A4 + 4) != 0x00002875 {
    throw "d3: want vely 2875 got " + h::rd32(m, 0x4009A4 + 4);
}
print("d3 ok");

// D2: status-2 with the flag set (slot low byte 0xA4).
// The stepper ticks, the scroll publishes the 0x80 point
// to tile 16 with the invalidate, the head extent block
// rebuilds to zero, and the gate keeps the in-range slot.
stage_globals(m);
h::poke16(m, 0x40097E, 0x40);
h::poke16(m, 0x400696, 0);
h::poke16(m, 0x400698, 0);
stage_step(m, 0x4009A4);
h::poke8(m, 0x400A20 + 0x18, 0);
m.write_bytes(0, 0x401C28, [0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF]);
call_158f6(m, 0x4009A4);
if m.read(0, 0x4009A4 + 0x5F) != 1 {
    throw "d2: want tick";
}
if h::rd16(m, 0x400690) != 0x80 {
    throw "d2: want pub";
}
if h::rd16(m, 0x400692) != 0x80 {
    throw "d2: want puby";
}
if h::rd16(m, 0x400696) != 16 {
    throw "d2: want tile 16";
}
if h::rd16(m, 0x400698) != 16 {
    throw "d2: want tiley 16";
}
if h::rd32(m, 0x401C28) != 0 {
    throw "d2: want out zero";
}
if h::rd32(m, 0x4009A4 + 0x1E) != 0x00880054 {
    throw "d2: want hist";
}
if h::rd16(m, 0x4009A4 + 0x20) != 0x0054 {
    throw "d2: want y 54";
}
if m.read(0, 0x4009A4 + 0x1C) != 1 {
    throw "d2: want gate kept";
}
if h::rd32(m, 0x4009A4) != 0 {
    throw "d2: want vel kept";
}
if h::rd32(m, 0x4009A4 + 0x14) != 0x00400000 {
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
h::poke16(m, 0x40097E, 0x40);
h::poke16(m, 0x400696, 0);
h::poke16(m, 0x400698, 0);
stage_step(m, 0x400B00);
m.write_bytes(0, 0x401C28, [0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF]);
call_158f6(m, 0x400B00);
if m.read(0, 0x400B00 + 0x5F) != 1 {
    throw "d2f: want tick";
}
if h::rd16(m, 0x400696) != 16 {
    throw "d2f: want tile 16";
}
if h::rd16(m, 0x400698) != 16 {
    throw "d2f: want tiley 16";
}
if h::rd32(m, 0x401C28) != 0 {
    throw "d2f: want out zero";
}
if h::rd32(m, 0x400B00 + 0x1E) != 0x00880054 {
    throw "d2f: want hist";
}
if h::rd16(m, 0x400B00 + 0x20) != 0x0054 {
    throw "d2f: want y 54";
}
if m.read(0, 0x400B00 + 0x1C) != 1 {
    throw "d2f: want gate kept";
}
print("d2f ok");

// ---------------- the calls, and WHICH of them ----------------
//
// THE FIVE ARMS ABOVE CHECK FINAL CELLS AND THAT IS NOT ENOUGH. A
// teeth test over thirteen deliberate breaks left seven of them
// passing, every one an order or a gate: the retarget firing on a
// tick that did not reach zero, mode $22 never being staged, the drag
// byte decremented past zero, the status-2 arm falling through into
// the tail, and the tail's three calls reordered. All five arms still
// agreed, because the callees that make those differences visible
// either write cells no arm reads or write the same cells either way.
//
// THIS LEG READS THE CALLS THEMSELVES. Each callee is skipped rather
// than run - the return address is taken off the stack and the PC set
// to it - so what is being compared is Atari's dispatch and nothing
// below it, which is exactly the part a final-state window cannot
// see. It also runs in a few hundred cycles rather than a shell's
// worth, so the gate costs nothing to carry.
fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

// Stage one record with the four fields the dispatch reads, enter,
// and answer the tags of the calls it made, in order.
fn calls_of(m, slot, callees, status, mode, c6c, drag) {
    let by_addr = #{};
    let stops = [];
    for c in callees {
        by_addr[`${c.at}`] = c.tag;
        stops.push(c.at);
    }

    stage_globals(m);
    clear_slot(m, slot);
    h::poke8(m, slot + 0x18, status);
    h::poke8(m, slot + 0x1A, mode);
    h::poke16(m, slot + 0x6C, c6c);
    h::poke8(m, slot + 0x56, drag);

    // THE FRAME BY HAND, because h::plant RUNS the call: it ends on
    // `run_until(trap)`, so by the time it answers there is nothing
    // left to break at. Same frame, same masked sr, no run.
    let trap = 0x400160;
    h::poke32(m, 0x401280, trap);
    h::poke32(m, 0x401280 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x158F6);

    let seen = [];
    loop {
        // A ROUTINE THAT CALLS NOTHING MORE RUNS INTO THE TRAP, which
        // h::arm_trap has made an illegal instruction, so run_until
        // throws rather than stopping. That is the end of the list and
        // not an error: an early return shows up as a SHORTER list,
        // which the comparison catches.
        let reached = true;
        try { m.run_until(0, stops, 5); } catch { reached = false; }
        if !reached { break; }
        let pc = m.regs(0)["PC"];
        let tag = by_addr[`${pc}`];
        if tag == () {
            throw "order: stopped at $" + pc.to_hex() +
                ", which is none of the five callees";
        }
        seen.push(tag);
        if step_over(m) == trap { break; }
        if seen.len() > 8 {
            throw "order: more than eight calls, so the dispatch is " +
                "looping";
        }
    }
    seen
}

fn want_calls(m, slot, callees, status, mode, c6c, drag, want, what) {
    let got = calls_of(m, slot, callees, status, mode, c6c, drag);
    if got.to_string() != want.to_string() {
        throw what + ": calls " + got.to_string() + " want " +
            want.to_string();
    }
}

// THE TRAP CANNOT BE IN `stops`. h::plant lays an illegal instruction
// at $400160, so run_until over a list that held it would execute it
// and throw. The loop ends on the step-over whose return IS the trap,
// which is the same fact read from the other side.
//
// A SCRATCH RECORD, not one of the two marbles: $400B00 is what the
// d2f arm uses and it is outside the pair, so nothing the walk writes
// disturbs these.
let W = 0x400B00;

// The tail of three, in the ROM's order, on a plain live record.
want_calls(m, W, CALLEES, 1, 0x20, 0, 0, ["head", "mover", "shell"],
           "o1 a live record takes the tail of three");

// THE COUNTDOWN THAT DOES NOT REACH ZERO. 2 ticks to 1, so the
// retarget must not fire; staging 1 (as the d1 arm does) cannot tell
// a gate on the result from no gate at all.
want_calls(m, W, CALLEES, 1, 0x21, 2, 0, ["head", "mover", "shell"],
           "o2 a countdown of 2 does not retarget");

want_calls(m, W, CALLEES, 1, 0x21, 1, 0, ["retarget", "head", "mover", "shell"],
           "o3 but a countdown of 1 does");

// MODE $22 IS THE SECOND ACCEPTED MODE and no arm above stages it.
want_calls(m, W, CALLEES, 1, 0x22, 1, 0, ["retarget", "head", "mover", "shell"],
           "o4 mode $22 retargets too");

// AND NO OTHER MODE DOES, which is what makes the pair a test.
want_calls(m, W, CALLEES, 1, 0x23, 1, 0, ["head", "mover", "shell"],
           "o5 mode $23 does not");

// A NEGATIVE COUNTDOWN IS DISABLED, which is what $15AFA's -1 means.
want_calls(m, W, CALLEES, 1, 0x21, 0xFFFF, 0, ["head", "mover", "shell"],
           "o6 a countdown of -1 never ticks");

// THE DRAG BYTE, AND THE ARM THAT MAKES ITS SHAPE VISIBLE: already
// clear, so the correct code skips the decrement and retargets on
// this call. Decrementing first would wrap to $FF and retarget never.
want_calls(m, W, CALLEES, 1, 0x24, 0, 0, ["retarget", "head", "mover", "shell"],
           "o7 mode $24 with the drag already clear retargets at once");

want_calls(m, W, CALLEES, 1, 0x24, 0, 1, ["retarget", "head", "mover", "shell"],
           "o8 and a drag of 1 ticks to zero and retargets");

want_calls(m, W, CALLEES, 1, 0x24, 0, 2, ["head", "mover", "shell"],
           "o9 but a drag of 2 does not");

// THE STATUS-2 ARM RETURNS, and the tail must not follow it.
want_calls(m, W, CALLEES, 2, 0x20, 0, 0,
           ["rstep", "trail", "gate"],
           "o10 status 2 takes the rstep chain and returns");

// AND IT IS NOT REACHED WHEN THE MODE IS $24, the $24 test coming
// first: this record is status 2 AND mode $24, and takes the tail.
want_calls(m, W, CALLEES, 2, 0x24, 0, 2, ["head", "mover", "shell"],
           "o11 mode $24 wins over status 2");

// A DEAD RECORD CALLS NOTHING AT ALL, which the d0 arm says from the
// walk's side and this says from the record's.
{
    let got = calls_of(m, W, CALLEES, 0, 0x20, 1, 1);
    if got.len() != 0 {
        throw "o12 a dead record called " + got.to_string();
    }
}

// ---------------- the flag $1B9CC is handed ----------------
//
// WHAT THE SECOND ARGUMENT DOES, AND WHY THE TWELVE ABOVE CANNOT SEE
// IT. It is not an argument Atari wrote: $15964 pushes the record and
// $1595C's push of the same record is still below it, so the long at
// $8(SP) is the record's own address and $1B9E0 reads its LOW BYTE.
// A nonzero byte writes $FFFF into the tile cache at $400696 and
// $400698 before the query, and tile -1 is a tile no staged point is
// in, so the query's comparison differs and the sample refill runs.
// A zero byte leaves the cache alone and a point still inside the
// cached tile skips the refill entirely.
//
// SO THE WITNESS IS WHETHER THE REFILL WAS ENTERED, not a cell: the
// d2 arm above already asserts the cache ends at tile 16 and the grid
// at zero, and both hold whichever way the flag went, which is why a
// port passing a flat 0 agreed with all five arms and all twelve
// dispatches. $1CABA is ours, so the refill is a symbol to break on.
//
// THE TWO RECORDS DIFFER IN EXACTLY THE BYTE UNDER TEST: $4009A4 ends
// $A4 and $400B00 ends $00, and both of these fixtures quantize to
// tile 16, which is what the d2 and d2f arms measured. Staging the
// cache AT 16 is what makes the refill optional.
fn refill_ran(m, slot, refill) {
    stage_globals(m);
    stage_step(m, slot);
    h::poke16(m, 0x400696, 16);
    h::poke16(m, 0x400698, 16);

    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401280 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x158F6);

    let ran = true;
    try { m.run_until(0, [refill], 5); } catch { ran = false; }
    ran
}

{
    let refill = m.address(0, "sis_refill_grid");
    if refill == () {
        throw "158f6: sis_refill_grid did not resolve, so the flag " +
            "vectors below would prove nothing";
    }

    if !refill_ran(m, 0x4009A4, refill) {
        throw "f1: the refill did not run on $4009A4, whose low byte " +
            "$A4 is the flag $1B9CC reads - so the trail was handed " +
            "something other than the record's address";
    }

    if refill_ran(m, 0x400B00, refill) {
        throw "f2: the refill ran on $400B00, whose low byte is zero, " +
            "so the flag is not the record's address after all";
    }
}

print("order ok: 12 dispatches, and the flag both ways");
print("diff_158f6 ok: five arms across both entries - the dead-slot " +
      "skip, the +$6C countdown trio, the +$56 countdown, and the " +
      "status-2 chain with the scroll flag set and clear");
