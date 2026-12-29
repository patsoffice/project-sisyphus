// diff_2822e.rhai - ROM-vs-C differential for $2822E, the deadman's
// hang, ported as sis_deadman in src/sysctl.c. Throws on mismatch.
//
// Usage:
//   make check-phosphor-diff_2822e MAME_ROMS=<roms>
//
// THERE IS NOTHING TO COMPARE AGAINST ATARI'S COPY, so this file does
// not try. $2822E is `addq.b #1,D0` and a branch to itself: it never
// returns, so no caller can observe D0, and the only two things it
// does are things an ABSENCE proves. Both are checked here.
//
// NO PLANT AND NO ENTRY, because neither exists. Four bytes cannot
// hold a six-byte entry JMP, and with both callers substituted
// Atari's own `jsr`s at $25212 and $2885A never execute, so there is
// no shim and nothing in redirects.txt. The port is entered by its
// SYMBOL, which is why the ELF is loaded.
//
// BOTH CHECKS WERE TEETHED, and the second one has a trap in it.
// Making the port return instead of hanging fires the first: "the hang
// let go - pc $3248". The second fires only on a VOLATILE write -
// `*(volatile uint16_t *)0x880000u = 0` in the loop reports 769 pets.
//
// PUTTING sis_watchdog_pet() IN THE LOOP DOES NOT FIRE IT, and that is
// not a hole in this file. at_put16 is a plain store, and a plain store
// inside a loop with no exit is dead: nothing in the C abstract machine
// can ever read it, so GCC deletes it and sis_deadman stays two bytes
// of `bra` to itself. The compiler enforces the invariant this check
// describes; the check is here for the case where someone reaches the
// hardware through something volatile, which is the only way the pet
// can survive.

import "mach" as h;

const STACK = 0x401280;
const SENTINEL = 0x400160;
const WATCHDOG = 0x880000;
const SPIN = 20000;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");
h::arm_trap(m);

let sym = m.address(0, "sis_deadman");
if sym == () {
    throw "2822e: build/rom3.elf has no sis_deadman, so nothing here " +
          "can enter the port and an empty run would look like a pass";
}

// A RETURN ADDRESS THAT WOULD FAULT. h::arm_trap lays an ILLEGAL at
// the sentinel, so a routine that returns takes an exception rather
// than wandering off, and check_clean below sees it.
h::poke32(m, STACK, SENTINEL);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", STACK);
m.set_reg(0, "pc", sym);

// THE WATCHDOG IS THE POINT. Petting it from in here would stop the
// board resetting, which is the whole reason the routine exists, so
// the check is that nothing writes $880000 for the whole spin.
m.clear_watchpoints();
m.watch(WATCHDOG, "write");

let k = 0;
while k < SPIN {
    m.step();
    k += 1;
}

// 1: IT NEVER LEAVES. sis_deadman is a single `bra` to itself, so the
// PC is the entry on every cycle, not merely somewhere inside.
let pc = m.pc(0);
if pc != sym {
    throw "2822e: the hang let go - pc $" + pc.to_hex() + " after " +
          SPIN + " cycles, want $" + sym.to_hex();
}

// 2: AND IT NEVER PETS. A single write would keep the board alive.
let hits = m.hits();
if hits.len() != 0 {
    throw "2822e: the hang pet the watchdog " + hits.len() +
          " time(s), so the board would never reset";
}

h::check_clean(m, "2822e");
print("diff_2822e ok: " + SPIN + " cycles, the pc never left $" +
      sym.to_hex() + " and the watchdog was never pet");
