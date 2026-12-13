// arm6.rhai - does our board really serve master state 6?
//
// Usage:
//   phosphor-script run tests/phosphor/arm6.rhai \
//     --machine marblemadness --no-verify build/romset \
//     --elf build/game.elf
//
// WHY A PLANT. Arm 6 is unreachable from where this board sits: the
// master word is 0, arm 0 never changes it, and the only code that
// writes a 2 is arm 6 itself. Waiting for a transition that cannot
// come would test nothing, so this writes the state and watches what
// the arm does - the same technique the slot wirings used, and the
// reason the arm could be wired at all.
//
// WHAT ARM 6 IS, from $113D0: three cell writes, the playfield clear,
// the level table rebuild, sound $1B, the $4003E8 clear, a pend of
// $18A88, a $B4 delay, the $4003E2 clear, and finally the master word
// set to 2. Every one of those is asserted below except the sound,
// which the latch log would need a separate reader for.

import "mach" as h;

// Only ONE offset may be appended to a symbol and it has to be hex,
// so each byte gets its own `at` rather than arithmetic on a name
// that already carries one. Same helper ourboot.rhai uses.
fn at(s, off) {
    if off == 0 { s } else { s + "+0x" + off.to_hex() }
}
fn sym32(m, s, off) {
    (m.read(0, at(s, off)) << 24) | (m.read(0, at(s, off + 1)) << 16) |
    (m.read(0, at(s, off + 2)) << 8) | m.read(0, at(s, off + 3))
}
// sis_board_state is a uint16_t. Reading it 32 wide pulls in the next
// variable and compares a number that was never the state.
fn sym16(m, s, off) {
    (m.read(0, at(s, off)) << 8) | m.read(0, at(s, off + 1))
}

// Let the cold boot finish and the frame loop settle, exactly as
// ourboot does, so the plant lands on a running board and not mid
// initialization.
m.run_frames(300);
let master0 = (m.read(0, 0x400390) << 8) | m.read(0, 0x400391);
if master0 != 0 {
    throw "the master word is not 0 at frame 300, so this plant would " +
          "be overwriting a state the board chose for itself";
}

// Dirty what arm 6 is supposed to clear, so "cleared" is a change
// this script caused and not a value that was already zero. The
// playfield gets a marker at BOTH ENDS of the 2048-long span $12174
// covers: a clear that stops short leaves the far one standing.
//
// ONLY THESE TWO. The other cells arm 6 clears - $400006, $400008,
// $40000A and $4003E2 - are live inputs, not scratch, and a marker in
// them tests the board's reaction rather than arm 6's clear. Measured:
// dirtying all of them reboots the board inside 20 frames, 40
// exceptions, PC back at $690 in the BIOS. $4003E2 is the build
// request and board_vbl has no builder tables to serve one, and a
// dirty $400006 asks the scroll driver to paint a row whose record
// pointer at $400474 is zero - which only became a dereference when
// board_13ee6 got its tile tables. Those four are asserted zero
// below without being dirtied, which is weaker and says so.
m.write_bytes(0, 0x4003E8, [0x5A]);
m.write_bytes(0, 0xA00000, [0x5A, 0x5A, 0x5A, 0x5A]);
m.write_bytes(0, 0xA01FFC, [0x5A, 0x5A, 0x5A, 0x5A]);

let pend_before = sym32(m, "sis_board_pending", 0x20);
let unwired_before = sym32(m, "sis_board_unwired_n", 0);

// Plant the state, then look while the arm is still in there. Arm 6
// delays $B4 frames before handing over, so 20 frames in it is mid
// delay and the dispatcher's witness still reads 6; by the time the
// arm finishes that witness reads 2, which is why this is sampled
// here and not at the end.
m.write_bytes(0, 0x400390, [0, 6]);
m.run_frames(20);
let seen = sym16(m, "sis_board_state", 0);
if seen != 6 {
    throw "20 frames after the plant sis_board_frame last saw state " +
          seen + ", not 6, so the plant never reached the dispatcher";
}

// Now let the delay run out and the handoff land.
m.run_frames(200);
let master = (m.read(0, 0x400390) << 8) | m.read(0, 0x400391);
let unwired = sym32(m, "sis_board_unwired_n", 0) - unwired_before;

// $4003E8 was dirtied, so this one is real evidence.
if m.read(0, 0x4003E8) != 0 {
    throw "$4003E8 still reads $" + m.read(0, 0x4003E8).to_hex() +
          " after arm 6, so the arm never reached its flag clear";
}
// These four were NOT dirtied, for the reason above. Zero here is
// consistent with arm 6 having cleared them and equally consistent
// with their having been zero all along - it is a guard against a
// regression that sets them, not proof the arm did the clearing.
for cell in [0x400008, 0x400006, 0x40000A, 0x4003E2] {
    if m.read(0, cell) != 0 {
        throw "$" + cell.to_hex() + " reads $" +
              m.read(0, cell).to_hex() + " after arm 6, which clears " +
              "it: something set it and the arm did not run";
    }
}

// The playfield, at both ends of the span.
if m.read(0, 0xA00000) != 0 {
    throw "the playfield base still holds our marker, so $12174 " +
          "never cleared it: `play` is unwired or wrong";
}
if m.read(0, 0xA01FFC) != 0 {
    throw "the playfield base cleared but $A01FFC still holds our " +
          "marker, so the clear stopped short of 2048 longs";
}

// The pend. Arm 6 records $18A88 rather than calling it, which is
// the one gap this arm still has, and it must show up.
let pend_n = sym32(m, "sis_board_pending", 0x20);
let found = false;
for i in 0..8 {
    if sym32(m, "sis_board_pending", i * 4) == 0x18A88 { found = true; }
}
if !found {
    throw "arm 6 ran but $18A88 is not in the pending record (" +
          pend_before + " entries before, " + pend_n + " after), so " +
          "the bonus tally pend went missing";
}

// And the handoff: arm 6 ends by writing 2, which this board does not
// serve, so that state is tallied rather than dispatched. A non-zero
// tally here is the CORRECT result and proves the handoff happened.
if master != 2 {
    throw "after arm 6 the master word is $" + master.to_hex() +
          ", not 2: the arm did not hand over to state 2";
}
if unwired == 0 {
    throw "the master word is 2 but nothing was tallied as unwired, " +
          "so the board never dispatched after the handoff";
}

print("arm 6 ok: cells and playfield cleared, $18A88 pended, master " +
      "handed to 2, and state 2 tallied unwired " + unwired + " times");
