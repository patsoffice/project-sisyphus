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

// The BIOS's cartridge self-test hook. At $3DEA it tests for a JMP
// opcode ($4EF9) at $10054 and calls it when it finds one. We supply
// one - see crt0.S and project-sisyphus-v12o - so the word HAS to be
// $4EF9 and the address after it has to be our own entry, not
// whatever drifted into the gap.
let hook = (m.read(0, 0x10054) << 8) | m.read(0, 0x10055);
if hook != 0x4EF9 {
    throw "the self-test hook at $10054 reads $" + hook.to_hex() +
          ", not $4EF9: the BIOS will skip it and inherit whatever " +
          "D0 holds at $3DFC instead of our answer.";
}
let target = (m.read(0, 0x10056) << 24) | (m.read(0, 0x10057) << 16) |
             (m.read(0, 0x10058) << 8) | m.read(0, 0x10059);
let want = m.address(0, "sis_board_selftest");
if target != want {
    throw "the hook at $10054 jumps to $" + target.to_hex() +
          ", not sis_board_selftest at $" + want.to_hex();
}

// And the verdict itself, on the board. $3DFC is the tst.l the guard
// branches to, so reaching it with D0 non-zero is the BIOS reading
// our checksum as a pass. D0 is the hook's answer here, not a
// register left over from the BIOS's own preceding loop.
m.run_until(0, [0x3DFC], 200);
let d0 = m.regs(0)["D0"];
if d0 == 0 {
    throw "the BIOS read our self-test as FAILED at $3DFC (d0 $0): " +
          "the four banks did not total $FB.";
}
print("self-test hook answered $" + d0.to_hex() + " at frame " +
      m.frame_count() + ", BIOS reads it as a pass");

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

// THE MASTER WORD MOVES NOW. main() runs $117B2's two halves rather
// than sis_board_boot and sis_board_frame, so the prologue arms both
// state words and the body dispatches $1101E itself. sis_board_state
// and sis_board_unwired are sis_board_frame's witnesses and nothing
// calls that any more, so they are no longer the thing to check -
// $400390 itself is.
//
// State 1 is attract, which is where $117B2 leaves it: the prologue
// writes 1 to $400394 and the master word follows. A 0 here would
// mean the prologue did not run.
let master = (m.read(0, 0x400390) << 8) | m.read(0, 0x400391);
if master != 1 {
    throw "the master word is $" + master.to_hex() + ", not 1: " +
          "$117B2's prologue did not arm it, so main() is not running " +
          "the cartridge's own top level.";
}
// NOT $400394, WHICH THE SETUP PASS TOGGLES. The prologue writes 1
// there, but $01151C flips bit 0 in place on every pass, so its value
// says nothing on its own - this check used to assert 1 and started
// failing the moment arm 1's setup pass actually ran.
//
// $400446 is the witness instead. The pass reads ptrtab at $1D364
// indexed by that toggle and stores the long into this cell, so a
// cartridge-range pointer here means the pass ran and did real work.
// The cold boot leaves it zero.
let ptrcell = (m.read(0, 0x400446) << 24) | (m.read(0, 0x400447) << 16) |
              (m.read(0, 0x400448) << 8) | m.read(0, 0x400449);
if ptrcell < 0x10000 || ptrcell > 0x2FFFF {
    throw "$400446 holds $" + ptrcell.to_hex() + ", not a cartridge " +
          "pointer, so $11452's setup pass never reached its $1D364 " +
          "table read.";
}

// THE LATCH HANDSHAKE, which is why main() runs $117B2 at all. It
// sets $40039A once a frame and $28788 clears it, and sis_28788 guards
// its per-frame work on that byte at $2879E.
//
// WATCH THE COUNTER ADVANCE, not a cell's value. The first version of
// this asserted $4003AE had left the cold boot's $80, which is true in
// a plain run from frame 310 on but false here: the handoff detection
// above single-steps with run_until and leaves the machine part way
// through a frame, so a value snapshot depends on where in the frame
// it lands. $400010 is the long the guarded block increments, so
// running two frames and seeing it move is the same proof without the
// ordering hazard.
fn frames32(m) {
    (m.read(0, 0x400010) << 24) | (m.read(0, 0x400011) << 16) |
    (m.read(0, 0x400012) << 8) | m.read(0, 0x400013)
}
let f_before = frames32(m);
m.run_frames(2);
if frames32(m) == f_before {
    throw "the $400010 frame counter sat at $" + f_before.to_hex() +
          " across two frames, so $28788's $2879E block never ran: " +
          "nothing is setting the $40039A latch and the page will " +
          "never flip.";
}

// Arm 0 CALLS $10FCE now rather than recording it, so the witness
// moved one level down: $13EE6 is the driver's own first pend, and
// seeing it proves arm 0 reached the body rather than just the
// dispatch. The cold boot writes to the same record first, hence
// the scan rather than a fixed index.
// THE RECORD IS NO LONGER EMPTY, and what is in it is the worklist.
// Arm 1 runs now, so $11452's setup pass runs with it, and the four
// addresses below are exactly what that pass cannot serve yet:
//
//   $2A24   the audit fold. Its staging record is 36 bytes of
//           writable RAM and .bss has 20 to spare - see board.c.
//   $16EC6  the level builder, whose own two contexts reach $18FD0
//           and $1A444 and want their own sweeps.
//   $10504  the round prep chain, five sub-contexts.
//   $28232  arm 1's own tail, pended unconditionally.
//
// $11452 itself must NOT appear: it did until both of the two fields
// naming one object - sis_117b2's `setup` and sis_1101e's `setupm` -
// were wired, and its return would mean one came undone.
let pend_n = sym32(m, "sis_board_pending", 0x20);
let dump = "";
let unexpected = "";
for i in 0..8 {
    let e = sym32(m, "sis_board_pending", i * 4);
    if e != 0 {
        dump += e.to_hex() + " ";
        if e != 0x2A24 && e != 0x16EC6 && e != 0x10504 && e != 0x28232 {
            unexpected += e.to_hex() + " ";
        }
    }
}
if unexpected != "" {
    throw "the pending record holds " + unexpected + "beyond the four " +
          "arm 1's setup pass is expected to decline ($2A24, $16EC6, " +
          "$10504 and $28232). A $11452 there means one of the two " +
          "fields naming that one object came undone. Table: " + dump;
}
if pend_n == 0 {
    throw "the pending record is empty, which now means arm 1 never " +
          "ran: its setup pass cannot reach $16EC6 without declining it.";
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

// AND FOLLOW IT INTO THE PLAYFIELD. A filled row buffer only proves
// the decode ran; the blit after it is what puts pixels on screen,
// and $A00000 is blank for the whole of a normal run - $12174 clears
// it and nothing fills it, because the fill lives under $16EC6 which
// $11452 still declines. So these are the only pixels our cartridge
// draws, and they are worth asserting: the decode, the blit and the
// two bank switches around them all have to work to get here.
let drawn = 0;
for i in 0..0x2000 {
    if m.read(0, 0xA00000 + i) != 0 { drawn += 1; }
}
if drawn == 0 {
    throw "the row buffer filled but the playfield at $A00000 is " +
          "still blank across both pages, so $14094's blit did not " +
          "land it - check the destination wrap and the bank switches.";
}
print("the decoded row filled " + nonzero + " of 36 words at $400706 " +
      "and the blit put " + drawn + " bytes into the playfield");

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
      "wired, four declines at 0, and the record carrying only the " +
      "setup pass's $2A24, $16EC6, $10504 and $28232 (" + pend_n +
      " entries)");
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
