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
//      table at $401F04 holds the descriptor afterwards. Reaching
//      $2A24 only proves we jumped; this proves Atari's code ran.
//   5. Cold boot still completes afterwards, which is what says
//      bios_perform left the stack as it found it. A shim that
//      mis-pops would fault or hang here rather than at the call.
//
// The descriptors are $22A1A and $228E2, which board.c hands to
// bios_register and which live inside the extracted data run, so
// they are real Atari descriptors rather than fixture values.

import "mach" as h;

// Both descriptors board.c wires. Which one the cold boot reaches
// depends on the path it takes, so the check accepts either and
// asserts the ABI rather than the route - see step 2.
const DESC0 = 0x00022A1A;
const DESC1 = 0x000228E2;
const BIOS_TAB = 0x401F04;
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

// $4D98 is a real call, not our model, so the BIOS leaves the
// pending mode byte itself: bit 7 set at the slice base, the next
// byte cleared. Under the model those were our writes.
m.run_until(0, [0x4D98], 10);
m.run_frames(1);
want(m.read(0, 0x401F44), 0x80, "the BIOS left the pending mode at $401F44");
want(m.read(0, 0x401F45), 0, "the BIOS cleared $401F45");
print("the BIOS wrote the slice mode pair - Atari's $4D98 ran, not ours");

// 2. The published trampoline for $2A24. Step to the next perform
// that targets it.
//
// WHICH DESCRIPTOR IS NOT PINNED, DELIBERATELY. It used to be
// $22A1A, and that assertion was only ever reachable because the
// boot was taking the WRONG path: $1464A's state-0 block registers
// $22A1A, and the real board SKIPS state 0 - $40000E is negative
// there. The drain registers $228E2 and the real board skips that
// too, so on the faithful path the cold boot registers NEITHER.
// Pinning either one pins a path the board does not take, which is
// how this check passed for so long while the cold boot was
// parked in a wait it should never have entered. See
// project-sisyphus-main-loop-never-runs-qwjx.
//
// What is worth pinning is the ABI, which is the same whichever
// descriptor arrives: the argument layout, the stack discipline
// through the shim, and the BIOS doing the registration itself.
let more = true;
while more {
    m.run_until(0, ["bios_perform"], 400);
    if h::rd32(m, m.regs(0)["A7"] + 4) == 0x100 { more = false; }
}
m.run_until(0, [0x100], 10);
want(m.regs(0)["PC"], 0x100, "the $100 trampoline is entered");

// 3. The BIOS routine, with our marshalled arguments. $2A24 reads
// the descriptor as a long at sp+4 and the destination and attribute
// as the LOW WORDS of the longs at sp+8 and sp+12.
m.run_until(0, [0x2A24], 10);
let sp = m.regs(0)["A7"];
let ret = h::rd32(m, sp);
let desc = h::rd32(m, sp + 4);
if desc != DESC0 && desc != DESC1 {
    throw "2a24 got $" + desc.to_hex() + " at sp+4, which is neither " +
          "descriptor board.c wires ($22A1A or $228E2): the argument " +
          "layout or the shim's stack discipline is wrong";
}
want(h::rd32(m, sp + 8), 0x3400, "2a24 gets the destination at sp+8");
want(h::rd32(m, sp + 12), 0x28, "2a24 gets the attribute at sp+12");
print("2a24 entered with ($" + desc.to_hex() + ", $3400, $28)");

// 4. Let Atari's code run and check it did the registration itself.
// Our C does NOT model the slot on this target, so a descriptor in
// the table can only have come from the BIOS.
m.run_until(0, [ret], 10);
want(h::rd32(m, BIOS_TAB), desc,
     "the BIOS registered the descriptor it was given in slot 0");
print("the BIOS filled $401F04 - Atari's code ran, not ours");

// 5. And the stack survived the shim: cold boot runs to the end.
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

print("ourbios ok: bios_perform -> $100 -> $2A24, slot filled by the " +
      "BIOS, cold boot intact");
