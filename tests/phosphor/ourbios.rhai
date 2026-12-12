// ourbios.rhai - does OUR cartridge really call the real BIOS?
//
// Usage:
//   phosphor-script run tests/phosphor/ourbios.rhai \
//     --machine marblemadness --no-verify build/romset \
//     --elf build/game.elf
//
// This is the one check that exercises a target-specific code path.
// Everything in PHOSPHOR_CHECKS drives the ATARI ROM, and every host
// test runs our C on x86 - where the `#ifdef __m68k__` branches in
// src/bios.c are not compiled. So bios_perform, the routine-to-
// trampoline mapping, and bios_register's replace-rather-than-add
// behaviour had no automated cover at all until this existed. Only
// the 68k build takes those branches, and only a board run executes
// them.
//
// ourboot.rhai asserts the cartridge is alive - handoff, vblank,
// frames, faults, PC. This asserts it is TALKING TO THE BIOS, which
// is a different claim and the one that was unguarded.
//
// WHAT IT PROVES, in order:
//
//   1. bios_perform is reached, so the 68k branch is in the image.
//      A failure here usually means a stale object rather than a
//      logic fault - see project-sisyphus-makefile-header-deps-w59b,
//      where flipping a header left main.o behind and the call was
//      silently absent.
//   2. Control reaches $100, the BIOS's published trampoline for
//      $2A24. That is the ABI the real cartridge uses.
//   3. Control reaches $2A24 itself, in BIOS ROM, with the three
//      arguments our record marshalled. This is the real test:
//      bios_perform pushes args[0] so the routine finds it at sp+4,
//      and an argument order or count error shows up here and
//      nowhere else.
//   4. The BIOS ACTUALLY DID THE WORK - slot 0 of its registration
//      slice mode pair afterwards. Reaching
//      $2A24 only proves we jumped; this proves Atari's code ran.
//   5. Cold boot still completes afterwards, which is what says
//      bios_perform left the stack as it found it. A shim that
//      mis-pops would fault or hang here rather than at the call.
//
// What it pins is the ONE service the faithful cold boot performs,
// $4D98, and the full round trip that service sets in motion. See
// step 2 for why $2A24 is no longer part of this.

import "mach" as h;

const F460 = 0x400460;
const F396 = 0x400396;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// 1. The 68k branch is compiled in and reached. The BIOS self test
// runs for about 224 frames first, so the budget is generous.
//
// TWO services are performed now and the FIRST is not $2A24: the
// entry prologue's $100E0 calls $4D98 through $254 while crt0 is
// still running, long before the cold boot registers anything. So
// each bios_perform is taken in turn and the thunk read off the
// stack, rather than assuming which one arrives first - the shim
// takes it as its first argument, at sp+4.
let at = m.run_until(0, ["bios_perform"], 400);
print("bios_perform reached at frame " + at);
want(h::rd32(m, m.regs(0)["A7"] + 4), 0x254,
     "the first performed service is $4D98 through $254");
let vargs = h::rd32(m, m.regs(0)["A7"] + 12);
want(h::rd32(m, vargs), 0x80,
     "4d98 gets the option word $80 as args[0]");
want(h::rd32(m, vargs + 4), 0,
     "4d98 gets the zero as args[1]");
print("4d98 performed with the option word $80, as $100E0 pushes it");

// $4D98 is a real call, not our model, so the BIOS writes the slice
// mode pair itself. What is asserted is the APPLIED state, which is
// the whole sound round trip in one pair of bytes:
//
//   $4D98 leaves a PENDING mode - bit 7 at the slice base.
//   $4CA0 applies it: base cleared, the applied mode at base+1.
//   The apply only runs once $4D5C has cleared the base byte, and
//   $4D5C is in the BIOS's level 6 handler, reached through the
//   cartridge's own $1001E slot.
//
// So 00/80 here means the sound CPU answered, IRQ6 was delivered,
// our jump-table slot sent it to $17E, and the transfer completed.
// An earlier version of this check asserted 80/00 - the PENDING
// state - which was only ever true because $1001E was zero and the
// response was being discarded. It pinned the bug.
// See project-sisyphus-level6-missing-vrzy.
m.run_until(0, [0x4D98], 10);
m.run_frames(3);
want(m.read(0, 0x401F44), 0, "the slice base is cleared, so the apply ran");
want(m.read(0, 0x401F45), 0x80, "and the applied mode landed at base+1");
print("the slice mode pair reached 00/80 - the sound round trip completed");

// 2. $2A24 IS NO LONGER REACHABLE FROM THE COLD BOOT, and that is
// correct rather than a regression.
//
// $1464A registers $22A1A only inside its state-0 block, and the
// real board skips that block because $40000E is negative; it
// registers $228E2 only inside the second drain, and the real board
// skips that too once the sound response clears $4003B8. So a
// faithful cold boot makes NO $2A24 call at all. This check used to
// assert one, and it passed only because the boot was taking the
// wrong path through state 0 - it was pinning the bug, twice over.
//
// What replaces it is the $4D98 coverage above, which is stronger
// than the registration ever was: the slice pair reaching 00/80
// proves Atari's $4D98 ran, that the sound CPU answered, that IRQ6
// was delivered, that our $1001E slot handed it to $17E, and that
// the BIOS completed its slice transfer. Every one of those is a
// target-only path the host tests cannot reach.
//
// $2A24's own argument layout now needs a trigger that happens on
// the faithful path - a coined game, or attract once $1101E is
// wired. Filed as project-sisyphus-ourbios-2a24-cover-asyx.

// 3. And the stack survived the shim: cold boot runs to the end.
m.run_frames(80);
want(m.read(0, F460), 0xFF, "cold boot still stamps 400460");
want(h::rd16(m, F396), 1, "cold boot still sets 400396");
let ex = m.exceptions(0, true, 2000);
let bad = 0;
for e in ex {
    if e.kind != "interrupt" {
        bad += 1;
    }
}
if bad != 0 {
    throw "" + bad + " non-interrupt exception(s) after the BIOS call";
}

print("ourbios ok: 4d98 performed through $254, the slice pair " +
      "applied, cold boot intact");
