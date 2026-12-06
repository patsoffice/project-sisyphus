// boot_600f.rhai - shared header stanza for every
// tests/phosphor script: boot, run 600 frames, and assert
// the 68010 left the reset vector. Throws on mismatch so
// the runner exits non-zero.
//
// Usage:
//   phosphor-script run tests/phosphor/boot_600f.rhai --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. Frame budget
// overshoots power-on self test rather than sitting on its
// boundary. NOTE (spike mlm): today this boots whatever
// ROM set it is given (e.g. the real marble set) because
// the script runner enforces manifest CRCs on open and has
// no --bare, no bulk load, and no file read for a poke
// loop; modified sets now pass --no-verify, which landed
// upstream after the spike. Booting our flat test image
// still has no script path, so our cartridge coverage
// waits on the fixture ROM dir. The stanza itself - open,
// run, assert, throw - is final and proven.

let reset_pc = m.pc(0);
m.run_frames(600);

if m.frame_count() != 600 {
    throw "frame count stuck at " + m.frame_count();
}
let pc = m.pc(0);
if pc == reset_pc {
    throw "PC never left reset: " + pc;
}
print("boot ok: reset=" + reset_pc + " pc=" + pc + " frames=" + m.frame_count());
