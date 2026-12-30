// diff_1a286.rhai - ROM-vs-C differential for $1A286, the color
// palette test screen, ported as sis_paltest_screen. Throws on
// mismatch.
//
// Usage:
//   make check-phosphor-diff_1a286 MAME_ROMS=<roms>
//
// THE TWO STRINGS NAME THE SCREEN. The descriptors this blits
// hold text pointers at +2: $238F0 is "COLOR PALETTE TEST" and
// $23904 is "Press PLAYER 1 START". It clears the alpha layer,
// loads the palette, paints those two lines, clears a pair of
// cells reached through the BIOS pointer table, waits one
// frame, and then fills one motion-object bank with eight
// swatches.
//
// THE EIGHT OBJECTS ARE SWATCHES, which is what makes this a
// palette test and not a sprite test: the attribute stream
// steps $800 an object while y holds at $1401, so they differ
// in PALETTE BANK and nothing else. The four playfield words do
// the same in the pen field on a stride of 8. The ROM spells
// all 36 words out as immediates; J2 walks the progressions.
//
// J3 SITS ON THE SEQUENCE STREAM'S LAST ENTRY, which repeats 7
// instead of reaching 8. THAT IS THE LIST TERMINATOR, not an
// off-by-one: a mob entry whose sequence word points at itself
// ends the list, the rule $26E14 stops on, and sis_mobram's
// note records the same shape from a live read at attract frame
// 1100. A port that wrote i+1 throughout would leave the list
// running off the end of the bank.
//
// TWO CELLS COME THROUGH THE BIOS POINTER TABLE. $1D8 and $1DC
// are not trampolines but pointers, holding $400008 and
// $40000A, and it is the words at those addresses that get
// cleared. J1 pins the destinations rather than the pointers.
//
// NOTHING IN THE CARTRIDGE CALLS THIS. The BIOS reaches it
// through jump-table slot $1003C, guarded by `cmpi.w #$4EF9` on
// the slot exactly as the self-test hook is guarded, so there
// is no caller to stage from and the entry is planted.
//
// THE CALLEE BREAKPOINTS MOVE BETWEEN THE LEGS. Our port calls
// sis_palette_scatter by symbol, so Atari's patched entry at
// $1A41E is never executed on the ported leg and a breakpoint
// on it would wait for ever; the slot at $142 is reached on
// both, ours by way of bios_perform. $28C7E runs on both legs
// rather than being stepped over - it has its own differential
// and no effect on anything checked here.
//
// INTERRUPTS ARE UNMASKED ACROSS THE FRAME WAIT and the mask
// goes straight back on. The counter at $401FF8 is bumped by
// the VBLANK handler, so with the usual masked fixture the wait
// never ends. The body is read where it leaves the machine
// spinning in the tail: the tail holds WHILE bit 0 of $F60001
// is set, and on an idle board that bit is set, so the routine
// never returns. The entry spin reads the same bit the other
// way round and falls straight through.

import "mach" as h;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    mm
}

fn pop_over(m, entry) {
    m.run_until(0, entry, 200000);
    let sp = m.regs(0)["A7"];

    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
}

fn run_leg(m, ported, tag) {
    h::arm_trap(m);
    h::budget(m, 0);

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

    let entry = if ported {
        m.address(0, "sis_paltest_screen")
    } else {
        0x1A286
    };
    let palette = if ported {
        m.address(0, "sis_palette_scatter")
    } else {
        0x1A41E
    };

    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", entry);

    // J0: the entry spin falls through on an idle board, and the
    // palette load and the two blits are reached in order.
    pop_over(m, palette);
    pop_over(m, 0x142);
    pop_over(m, 0x142);

    // Still masked, so the two clears land and the CPU parks in the
    // frame wait it cannot leave. That is what puts J1 BEFORE the
    // wait on both legs without naming an address in either.
    m.run_frames(1);
    h::check_clean(m, tag + " j0");
    print(tag + " j0 ok");

    // J1: the two cells reached through the pointer table are
    // cleared before the wait.
    want(h::rd16(m, 0x400008), 0, tag + " j1 the cell behind $1D8 is cleared");
    want(h::rd16(m, 0x40000A), 0, tag + " j1 and the one behind $1DC");
    print(tag + " j1 ok");

    // The frame wait, with the mask lifted only for its duration,
    // and then the body - which leaves the machine in the tail spin.
    m.set_reg(0, "sr", 0x2000);
    m.run_frames(3);
    m.set_reg(0, "sr", 0x2700);
    h::check_clean(m, tag + " the body");

    // J2: the three progressions that run clean.
    for i in 0..8 {
        want(h::rd16(m, 0xA02100 + i * 2), 0x400 + 0x200 * i,
             tag + " j2 x steps by $200");
        want(h::rd16(m, 0xA02000 + i * 2), 0x1401,
             tag + " j2 y is a constant");
        want(h::rd16(m, 0xA02080 + i * 2), 0x800 * i + 1,
             tag + " j2 the attribute steps a palette bank");
    }
    for j in 0..4 {
        want(h::rd16(m, 0xA00A20 + j * 8), 0x1000 * j + 0x10,
             tag + " j2 the pen field steps by $1000 on a stride of 8");
    }
    print(tag + " j2 ok");

    // J3: the sequence stream counts 1 through 7 and then points
    // the last entry at ITSELF, which is what ends the list.
    for i in 0..7 {
        want(h::rd16(m, 0xA02180 + i * 2), i + 1,
             tag + " j3 the sequence chains forward");
    }
    want(h::rd16(m, 0xA02180 + 14), 7,
         tag + " j3 and the last entry points at itself");
    print(tag + " j3 ok");

    4
}

vectors += run_leg(leg(false), false, "rom");
vectors += run_leg(leg(true), true, "ours");

print("diff_1a286: " + vectors + " vectors ok over both images");
