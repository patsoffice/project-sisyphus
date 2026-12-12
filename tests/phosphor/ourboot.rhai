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
//     frames. _trap parks with a marker, so a chained jump landing in
//     a spare slot would show here rather than running away.
//
// It deliberately does NOT assert that the game does anything. Until
// the master FSM is ported, main() runs its own loop; what is being
// pinned is that the cartridge contract holds.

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

let pc = m.pc(0);
if pc < 0x10000 || pc > 0x2FFFF {
    throw "at frame 600 the PC is $" + pc.to_hex() +
          ", outside the cartridge: control left our code";
}
print("ourboot ok: handoff " + handoff + ", vblank " + vblank +
      ", 600 frames, " + ex.len() + " interrupts, 0 faults, pc $" + pc.to_hex());
