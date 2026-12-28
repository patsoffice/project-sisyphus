// diff_10504.rhai - ROM CHARACTERIZATION for the round-prep half of
// $10504, $1050C to $10600. Not a differential any more, whatever the
// name says: $10504 is not substituted, so what this pins is what
// Atari's code does, against expectations read off the board's own
// ROM. That is worth keeping and is not a port check. Stages
// the round with garbage in every cell the prep clears, runs the
// entry, and asserts those cells, the $400408 address store and the
// $11AC2 gate with its 66-word extent. The quiet-round gate, the
// count byte and the frame count are NOT asserted here and never
// were: they are past $10600, which is where this stops.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_10504.rhai \
//     --machine marblemadness <roms>
//
// HOW FAR THIS CAN GO. $10504 cannot be planted whole. It waits
// on $28DEA, which spins until the VBLANK handler sets $400016,
// and that handler cannot run here: h::plant masks interrupts,
// and unmasking them on a machine that was never booted sends the
// handler into the Slapstic window at $842DD. Stepping over each
// wait by hand gets past that, but only as far as $10600 - the
// leaves after it ($12FD0 onwards) chase level pointers that are
// only valid on a booted machine, and they fault the same way.
//
// So this script covers the stretch from $1050C to $10600: every
// clear, the $400408 address store, and the $11AC2 gate. The rest
// of the prep - the quiet-round gate, the 68-step scroll
// schedule, the count byte and the slot-word loop - is pinned in
// the host suite instead, where the leaves are staged inert, and
// all of it is mutation-checked there.
//
// THE BOOT APPROACH NOW EXISTS AND THIS FILE STILL DOES NOT USE IT.
// h::plant_live boots first and leaves interrupts on, which releases
// the $28DEA spin and lets the real handler pet the watchdog;
// measured, $10504 then runs its full seven frames and reaches
// $1079C, the target this file could not get to.
//
// STOCK SET ON PURPOSE (project-sisyphus-54rm). What used to stop the
// extension was that $10504 was not substituted; it is now, as
// sis_round_start in src/round.c, so this file has stopped being a
// differential and says so rather than pretending. Everything below
// still pins what ATARI'S code does, read off the board's own ROM,
// which is worth keeping either way: a two-leg version replaces it
// rather than editing it, because the comparison point moves from
// $10600 to the routine's return and the staging has to survive a
// boot. That issue carries the design and the two traps, the VBLANK
// handler's writes landing inside a live plant and the tail's
// rand($100) moving with them.

import "mach" as h;

let vectors = 0;

// Garbage in every cell the prep clears, then the round inputs.
fn stage(m, menu, count, master) {
    h::budget(m, 60);
    h::poke8(m, 0x40075C, 0x5A);
    h::poke8(m, 0x40039C, 0x5A);
    h::poke16(m, 0x400000, 0x5A5A);
    h::poke16(m, 0x400002, 0x5A5A);
    h::poke8(m, 0x400006, 0x5A);
    h::poke8(m, 0x400008, 0x5A);
    h::poke8(m, 0x40000A, 0x5A);
    h::poke32(m, 0x400978, 0xA5A5A5A5);
    h::poke32(m, 0x400974, 0xA5A5A5A5);
    h::poke32(m, 0x400970, 0xA5A5A5A5);
    h::poke32(m, 0x400408, 0xA5A5A5A5);
    h::poke8(m, 0x40075E, 0x5A);
    h::poke8(m, 0x400762, 0x5A);
    h::poke16(m, 0x40045C, 0x5A5A);
    h::poke8(m, 0x400760, 0x5A);
    h::poke8(m, 0x40045E, 0x5A);
    h::poke8(m, 0x400460, 0x5A);
    h::poke16(m, 0x400768, 0x5A5A);
    h::poke8(m, 0x40076A, 0x5A);
    h::poke16(m, 0x400394, menu);
    h::poke16(m, 0x400396, count);
    h::poke16(m, 0x400390, master);
    h::arm_trap(m);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x10504);
}

// Return from the $28DEA we are stopped at, and answer the


// Every cell the prep writes, checked at $10600 - after the
// clears and before the first wait.
fn check_cells(m, tag) {
    for c in [[0x40075C, 0], [0x400006, 0], [0x400008, 0],
              [0x40000A, 0], [0x40075E, 1], [0x400762, 0],
              [0x400760, 0], [0x40045E, 0], [0x400460, 0xFF],
              [0x40076A, 0], [0x40039C, 0]] {
        let got = m.read(0, c[0]);
        if got != c[1] {
            throw tag + ": byte " + c[0] + " is " + got + " want " +
                c[1];
        }
    }
    if h::rd16(m, 0x40045C) != 0 {
        throw tag + ": $40045C not cleared";
    }
    if h::rd16(m, 0x400768) != 0xFFFF {
        throw tag + ": $400768 not set to -1";
    }
    if h::rd16(m, 0x400000) != 0 || h::rd16(m, 0x400002) != 0 {
        throw tag + ": the scroll words were not cleared at the top";
    }
    for a in [0x400970, 0x400974, 0x400978] {
        if h::rd32(m, a) != 0 {
            throw tag + ": long " + a + " not cleared";
        }
    }
    // $10578 stores the ADDRESS $40040C, not its contents.
    if h::rd32(m, 0x400408) != 0x40040C {
        throw tag + ": $400408 is " + h::rd32(m, 0x400408) +
            " want the address $40040C";
    }
}

// ONE RUN PER MENU WORD, checking everything the stretch to
// $10600 settles. There is a reason it is one run and not two
// loops: nothing pets the watchdog while the CPU is parked in a
// plant, it fires after about eight frames, and $880001 is I/O
// that write_bytes cannot reach - so the script has a budget of
// roughly eight runs for its whole length.
//
// A: every clear and the $400408 address store, which happen for
//    every menu word.
// B: the $11AC2 gate. $11AC2 copies 66 words from the ROM table
//    at $1D370 to $40076E, and $105BC calls it only when the menu
//    word is 2. The expected words are read off the board's own
//    ROM, so this pins the gate and the copy's extent without
//    naming any of the data.
for menu in [0, 1, 2, 3, 4, 5] {
    stage(m, menu, 1, 0);
    for k in 0..68 {
        h::poke16(m, 0x40076E + k * 2, 0x5A5A);
    }
    m.run_until(0, 0x10600, 60);
    check_cells(m, "m" + menu);
    vectors += 1;
    if menu == 2 {
        for k in 0..66 {
            let want = h::rd16(m, 0x1D370 + k * 2);
            let got = h::rd16(m, 0x40076E + k * 2);
            if got != want {
                throw "menu 2: word " + k + " of the $11AC2 copy " +
                    "is " + got + " want " + want;
            }
        }
        // 66 words and no more: $11ACE is a moveq of $41 with a
        // dbf at $11AD2, which runs 66 times.
        for k in 66..68 {
            if h::rd16(m, 0x40076E + k * 2) != 0x5A5A {
                throw "menu 2: the copy ran past 66 words, into " +
                    "word " + k;
            }
        }
    } else {
        if h::rd16(m, 0x40076E) != 0x5A5A {
            throw "menu " + menu + ": the $11AC2 copy ran, and " +
                "$105BC only calls it for menu 2";
        }
    }
    vectors += 1;
}

print("10504 ok: " + vectors + " vectors - the round clears on " +
      "six menu words, the $400408 address store, and the $11AC2 " +
      "gate with its 66-word extent");
