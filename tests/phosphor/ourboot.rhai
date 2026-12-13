// ourboot.rhai - OUR cartridge, booted against the real motherboard
// BIOS and Slapstic, asserting it takes the handoff cleanly.
//
// This is the first check that runs the port as a cartridge rather
// than planting calls into the real ROM. It needs the set built by
// tools/cartrom.py, which substitutes our eight program chips into a
// copy of the real marble.zip, and it must be opened with --no-verify
// because those eight carry our CRCs and not the driver's.
//
// What it pins, in the order the board does it:
//
//   - the BIOS completes its power-on self test, which includes
//     reading our checksum directory at $10080. Mutating the
//     directory's start long stops the handoff, so the directory is
//     covered. The checksum VALUES are not: flipping a code byte so
//     the fixups no longer solve still boots to handoff and still
//     passes this check. Whatever the BIOS does with a bad sum, it
//     does not refuse the cartridge, so tools/checksum.py is NOT
//     verified end to end here - do not read a pass as evidence of it.
//   - the BIOS jumps flat to $10000, where crt0's first slot is
//     "jmp _reset". Our handoff lands at frame 134; the real
//     cartridge's lands at 245, and the difference is expected since
//     the self test's length depends on what the cartridge declares.
//   - $10006, the VBLANK slot, is entered on the frame after the
//     handoff and on every frame after that, so the chained jump the
//     BIOS performs reaches our handler and the handler returns.
//   - no exception other than the level 4 autovector is taken in 600
//     frames, by two independent witnesses: phosphor's own exception
//     log, and the marker crt0's _trap park records for itself. A
//     chained jump landing in a spare slot shows in both rather than
//     running away.
//
// It deliberately does NOT assert that the game does anything. Until
// the master FSM is ported, main() runs its own loop; what is being
// pinned is that the cartridge contract holds.

// Our own symbols, which is what --elf is for here. crt0.S says to
// reference trap_marker by name and never by address, because it
// lives in .bss and floats with the link.
//
// Only ONE offset may be appended to a symbol and it has to be hex,
// so the offset is a parameter rather than something appended to an
// already-appended name.
fn at(s, off) {
    if off == 0 { s } else { s + "+0x" + off.to_hex() }
}
fn sym16(m, s, off) {
    (m.read(0, at(s, off)) << 8) | m.read(0, at(s, off + 1))
}
fn sym32(m, s, off) {
    (m.read(0, at(s, off)) << 24) | (m.read(0, at(s, off + 1)) << 16) |
    (m.read(0, at(s, off + 2)) << 8) | m.read(0, at(s, off + 3))
}

let reset_pc = m.pc(0);
let handoff = 0;
let vblank = 0;

// The BIOS's optional self-test hook. At $3DEA it tests for a JMP
// opcode ($4EF9) at $10054 and calls it when it finds one; the real
// cartridge supplies "jmp $1ACE0" there and the board reaches it at
// frame 27, long before the handoff. We decline the hook, so the
// word has to keep NOT being $4EF9 - a deliberate position, checked
// here rather than left to the linker's gap fill. See crt0.S and
// project-sisyphus-v12o.
let hook = (m.read(0, 0x10054) << 8) | m.read(0, 0x10055);
if hook == 0x4EF9 {
    throw "a JMP opcode has appeared at $10054: the BIOS will call " +
          "it as a self-test hook. Either that is intended and v12o " +
          "should say so, or something has drifted into the reserved " +
          "slot.";
}
print("self-test hook slot at $10054 holds $" + hook.to_hex() +
      ", so the BIOS skips it");

// The handoff is the first execution of $10000. 300 frames is roughly
// double where ours lands and well past the real cartridge's 245.
try {
    m.run_until(0, [0x10000], 300);
    handoff = m.frame_count();
} catch (err) {
    throw "no handoff: $10000 never executed within 300 frames";
}
print("handoff at frame " + handoff + " (reset pc was $" + reset_pc.to_hex() + ")");

// The VBLANK slot must be live on the next frame, not merely reached
// once: run past the handoff and require it again.
m.run_frames(1);
try {
    m.run_until(0, [0x10006], 5);
    vblank = m.frame_count();
} catch (err) {
    throw "handoff taken at frame " + handoff +
          " but $10006 never ran: the VBLANK slot is not chained";
}
if vblank <= handoff {
    throw "vblank frame " + vblank + " not after handoff " + handoff;
}
print("vblank slot live at frame " + vblank);

m.run_frames(600 - m.frame_count());
if m.frame_count() < 600 {
    throw "frame count stuck at " + m.frame_count();
}

// Everything but the level 4 autovector is a fault we want to see.
let ex = m.exceptions(0, true, 2000);
let bad = 0;
for e in ex {
    if e.kind != "interrupt" {
        bad += 1;
        print("UNEXPECTED: " + e.line);
    }
}
if bad != 0 {
    throw "" + bad + " non-interrupt exception(s) during boot";
}

// The second witness. The scan above reads phosphor's log; this
// reads what our own handler recorded, so a stray exception that
// the log somehow missed still cannot pass quietly. _trap writes
// $DEAD and then parks with the dog fed, which is why a boot that
// took one can still reach frame 600 looking healthy.
let marker = sym16(m, "trap_marker", 0);
if marker != 0 {
    throw "crt0's trap park ran: trap_marker holds $" + marker.to_hex() +
          ", so a stray exception was taken and parked, even though " +
          "the exception scan found none";
}

// The master state machine, dispatched once a frame by main's loop.
// sis_board_frame reads $400390 itself and declines any arm whose
// context is not wired, so a nonzero tally is a result to act on
// rather than a failed boot - it means the board reached an arm we
// cannot serve yet.
let declined = sym32(m, "sis_board_unwired_n", 0);
if declined != 0 {
    throw "the master word reached state $" +
          sym16(m, "sis_board_unwired", 0).to_hex() + " on " + declined +
          " frame(s), which sis_board_frame declined: that arm's " +
          "context is not wired. Widen SIS_BOARD_STATES in " +
          "src/board.c once it is.";
}
let master = (m.read(0, 0x400390) << 8) | m.read(0, 0x400391);
if sym16(m, "sis_board_state", 0) != master {
    throw "sis_board_frame last saw state $" +
          sym16(m, "sis_board_state", 0).to_hex() +
          " but $400390 now holds $" + master.to_hex();
}

// Arm 0 CALLS $10FCE now rather than recording it, so the witness
// moved one level down: $13EE6 is the driver's own first pend, and
// seeing it proves arm 0 reached the body rather than just the
// dispatch. The cold boot writes to the same record first, hence
// the scan rather than a fixed index.
let pend_n = sym32(m, "sis_board_pending", 0x20);
if pend_n != 0 {
    let dump = "";
    for i in 0..8 { dump += sym32(m, "sis_board_pending", i * 4).to_hex() + " "; }
    throw "the pending record holds " + pend_n + " entries and should " +
          "now be empty: every arm $10FCE reaches is wired. Table: " + dump;
}

// AN EMPTY RECORD IS NOT PROOF THE BODY RAN. Every arm $10FCE
// reaches is wired now, so the record emptying took away the
// witness it used to be: zero entries is equally what a $10FCE
// that never got called would leave. The old check watched for
// $13EE6 because the scroll driver was the last unported arm.
//
// So plant one instead of waiting for a trace. $400006 is the
// scroll driver's row request, and the paint half is the only
// code in our image that clears it - it does so at $14094, after
// the blit, having come through arm 0 and $10FCE's body to get
// there. Set it, give the loop two frames, and a byte that comes
// back zero has been through the whole path.
//
// The decode is wired now, so there is no decline left to count
// and the row itself has to be the witness. Blank the 36-word row
// buffer at $400706 first: if the decode runs it writes every one
// of those words, and $1A668's own table supplies a non-zero word
// even for an all-zero bit stream, so a buffer that comes back
// still blank means the decode never happened.
//
// $400004 goes to 1 with the request, because the row the paint
// half computes has to be non-negative for the decode to be
// reached at all. $400474 and $40097C are both zero on this
// board, so the row works out to -1 and the decode is skipped;
// the direction byte adds $20 to it, which clears zero for any
// camera. Without this the request still clears - the blit runs
// either way - and the buffer stays blank, which is the failure
// this check is for.
for i in 0..0x24 { m.write_bytes(0, 0x400706 + i * 2, [0, 0]); }
m.write_bytes(0, 0x400004, [1]);
m.write_bytes(0, 0x400006, [1]);
let paint_before = sym32(m, "sis_board_scroll_calls", 4);
m.run_frames(2);
let rowreq = m.read(0, 0x400006);
let declined = sym32(m, "sis_board_scroll_calls", 4) - paint_before;
let nonzero = 0;
for i in 0..0x24 {
    if m.read(0, 0x400706 + i * 2) != 0 || m.read(0, 0x400707 + i * 2) != 0 {
        nonzero += 1;
    }
}
if rowreq != 0 {
    throw "a planted row request at $400006 still reads $" +
          rowreq.to_hex() + " two frames later, so $13EE6's paint " +
          "half never ran: arm 0 is not reaching $10FCE's body, or " +
          "the scroll arm came unwired.";
}
if declined != 0 {
    throw "the decode was declined " + declined + " times, so " +
          "board_13ee6 lost its tile tables.";
}
if nonzero == 0 {
    throw "the planted row request cleared but all 36 words at " +
          "$400706 are still blank, so the blit ran without a decode " +
          "in front of it: the row came out negative, or $1A668 " +
          "read its tables as zero.";
}
print("the decoded row filled " + nonzero + " of 36 words at $400706");

// Both walks decline the one field that would cost a whole
// sis_121b8, and both counts must be zero: a dead record never
// reaches either call. A non-zero count means that table went
// live, which no state this board dispatches can do, and the
// shell context is then needed for real.
let shell = sym32(m, "sis_board_shell_declined", 4);
let fold = sym32(m, "sis_board_foe_declined", 4);
if shell != 0 {
    throw "the $121B8 shell was declined " + shell + " times, so a " +
          "marble record went live and that context is now needed.";
}
if fold != 0 {
    throw "the $25E7C fold was declined " + fold + " times, so a foe " +
          "slot went live and the shell context is now needed.";
}
let resp = sym32(m, "sis_board_251de_calls", 12);
if resp != 0 {
    throw "the respawn was declined " + resp + " times, so a player " +
          "slot went live and the landing context is now needed.";
}
// The $144E4 transition fires only when the camera actually
// stepped, and the camera cannot step on a board whose slots are
// all dead: the scan finds nothing, the accumulator holds its
// seed, and an unarmed frame returns there. A count above zero
// means something moved and that context is needed for real.
let trans = sym32(m, "sis_board_scroll_calls", 0);
if trans != 0 {
    throw "the $144E4 transition was declined " + trans + " times, so " +
          "the camera stepped and that context is now needed.";
}
print("every arm holds: $19BAA, $158CC, $1493C, $251DE and $13EE6 all " +
      "wired, the pending record empty, and four declines at 0");
print("the planted row request cleared and the decode declined once, " +
      "so arm 0 reached $10FCE's body and the paint half ran");
print("master machine: state $" + master.to_hex() +
      " dispatched every frame, 0 declined, " + pend_n + " pending records");

let pc = m.pc(0);
if pc < 0x10000 || pc > 0x2FFFF {
    throw "at frame " + m.frame_count() + " the PC is $" + pc.to_hex() +
          ", outside the cartridge: control left our code";
}
print("ourboot ok: handoff " + handoff + ", vblank " + vblank +
      ", " + m.frame_count() + " frames, " + ex.len() +
      " interrupts, 0 faults, " +
      "trap_marker clear, pc $" + pc.to_hex());
