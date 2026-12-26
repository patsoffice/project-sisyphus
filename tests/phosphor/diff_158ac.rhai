// diff_158ac.rhai - ROM-vs-C differential for the $158AC sound
// trigger, ported as sis_sound. Asserts the disable gate.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_158ac.rhai \
//     --machine marblemadness <roms>
//
// Scope, and why it is this narrow. The entry tests the disable
// byte at $4003B8 and, when it is clear, calls BIOS $4C6E, which
// polls the sound processor's busy bit at $F60001 and writes the
// id as a word to the latch at $FE0000. Two things that puts out
// of reach:
//
// - the latch is write-only. It reads $FFFF whatever was last
//   written, so no assertion can see the id arrive.
// - the open path's answer is timing-dependent. $4C6E gives up
//   after 256 polls and returns 0, and the sound processor is
//   running, so measured back to back the same call returned 1
//   for one id and 0 for the next. Asserting it would be a flaky
//   test, not a differential.
//
// So this pins the half that is deterministic: a set disable
// byte returns 0 and reaches no hardware at all. The staged id
// and the return on the open path stay host-tested, which is
// what sis_sound's doc comment describes: it stages the id at a
// caller-chosen latch and reports 1.
//
// One known simplification, left as it is rather than fixed:
// sis_sound reports 1 whenever the gate is open, where the ROM
// reports 0 if the sound processor never went ready. The C does
// not model the sound processor, so there is nothing for it to
// wait on; the difference is the staging convention, not a
// misreading.

import "mach" as h;

const DISABLE = 0x4003B8;

fn check(m, label, dis, id, want) {
    h::poke8(m, 0x4003B8, dis);
    let got = h::plant(m, 0x401280, 0x158AC, label, 60, [id]);
    if got != want {
        throw label + ": want " + want + " got " + got;
    }
    if m.read(0, 0x4003B8) != dis {
        throw label + ": the entry wrote its own disable byte";
    }
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $158AC is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// A set disable byte refuses, whatever the id.
check(m, "158ac-shut", 1, 0x3A, 0);
check(m, "158ac-shut-high", 1, 0x80, 0);
check(m, "158ac-shut-zero", 1, 0, 0);

// Any non-zero byte shuts it, not just 1: the ROM tests the
// whole byte rather than a bit.
check(m, "158ac-shut-ff", 0xFF, 0x3A, 0);
check(m, "158ac-shut-80", 0x80, 0x3A, 0);

print("158ac ok: the disable gate, 5 vectors");
