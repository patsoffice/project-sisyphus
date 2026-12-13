// diff_1a286.rhai - ROM-vs-C differential for $1A286, the
// motion-object reset, ported as sis_1a286. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a286.rhai \
//     --machine marblemadness <roms>
//
// It blanks the text layer, copies the fixed table, blits two
// descriptors, clears a pair of cells reached through the BIOS
// pointer table, waits one frame, and then writes 36 fixed
// words into motion-object RAM.
//
// THE 36 WRITES ARE FOUR PROGRESSIONS, not a table: the ROM
// spells every one out as an immediate move, but the values run
// $400 by $200, a constant $1401, $1 by $800, and 1 through 7 -
// with the LAST of those repeating 7 instead of reaching 8. J2
// walks all four and J3 sits on that repeat, which is the one
// place a loop written the obvious way goes wrong.
//
// TWO CELLS COME THROUGH THE BIOS POINTER TABLE. $1D8 and $1DC
// are not trampolines but pointers, holding $400008 and
// $40000A, and it is the words at those addresses that get
// cleared. J1 pins the destinations rather than the pointers.
//
// NOTHING CALLS THIS ROUTINE. It is unreachable in the ROM, so
// there is no caller to stage from and no frame in which it
// normally runs.
//
// TWO DELIBERATE DEVIATIONS, both forced by the routine itself:
//
//   - Interrupts are UNMASKED across the frame wait at $1A2DE.
//     The counter at $401FF8 is bumped by the VBLANK handler,
//     so with the usual masked fixture the wait never ends. The
//     mask goes back on the moment it is past.
//   - The run stops at the tail spin, not at a return. The tail
//     loops WHILE bit 0 of $F60001 is set, and on an idle board
//     that bit is set, so the routine never returns here. The
//     entry spin reads the same bit the other way round and
//     falls straight through.
//
// $1A41E and the two BIOS blits are stepped over; $28C7E runs,
// having its own differential and no side effect on any of this.

import "mach" as h;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn pop_over(m, entry) {
    m.run_until(0, entry, 200000);
    let sp = m.regs(0)["A7"];

    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
}

h::arm_trap(m);

// Stage every destination with a value the routine must
// overwrite, so a write that never happens shows up as $5A5A
// rather than as a zero that was already there.
for i in 0..8 {
    h::poke16(m, 0xA02100 + i * 2, 0x5A5A);
    h::poke16(m, 0xA02000 + i * 2, 0x5A5A);
    h::poke16(m, 0xA02080 + i * 2, 0x5A5A);
    h::poke16(m, 0xA02180 + i * 2, 0x5A5A);
}
for j in 0..4 {
    h::poke16(m, 0xA00A20 + j * 8, 0x5A5A);
}
h::poke16(m, 0x400008, 0x5A5A);
h::poke16(m, 0x40000A, 0x5A5A);

h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x1A286);

// J0: the entry spin falls through on an idle board, and the
// fixed-table copy and the two blits are reached in order.
m.run_until(0, 0x1A2A0, 200000);
pop_over(m, 0x1A41E);
pop_over(m, 0x142);
pop_over(m, 0x142);
m.run_until(0, 0x1A2DE, 200000);
h::check_clean(m, "j0");
vectors += 1;
print("j0 ok");

// J1: the two cells reached through the pointer table are
// cleared before the wait.
want(h::rd16(m, 0x400008), 0, "j1 the cell behind $1D8 is cleared");
want(h::rd16(m, 0x40000A), 0, "j1 and the one behind $1DC");
vectors += 1;
print("j1 ok");

// The frame wait, with the mask lifted only for its duration.
m.set_reg(0, "sr", 0x2000);
m.run_until(0, 0x1A2E2, 2000000);
m.set_reg(0, "sr", 0x2700);
m.run_until(0, [0x1A408, 0x1A412], 200000);
h::check_clean(m, "the body");

// J2: the three progressions that run clean.
for i in 0..8 {
    want(h::rd16(m, 0xA02100 + i * 2), 0x400 + 0x200 * i,
         "j2 $A02100 steps by $200");
    want(h::rd16(m, 0xA02000 + i * 2), 0x1401,
         "j2 $A02000 is a constant");
    want(h::rd16(m, 0xA02080 + i * 2), 0x800 * i + 1,
         "j2 $A02080 steps by $800");
}
for j in 0..4 {
    want(h::rd16(m, 0xA00A20 + j * 8), 0x1000 * j + 0x10,
         "j2 $A00A20 steps by $1000 on a stride of 8");
}
vectors += 1;
print("j2 ok");

// J3: the fourth one counts 1 through 7 and then REPEATS 7.
for i in 0..7 {
    want(h::rd16(m, 0xA02180 + i * 2), i + 1, "j3 $A02180 counts up");
}
want(h::rd16(m, 0xA02180 + 14), 7, "j3 and the last entry repeats 7");
vectors += 1;
print("j3 ok");

print("diff_1a286: " + vectors + " vectors ok");
