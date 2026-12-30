// diff_19ff4.rhai - ROM-vs-C differential for $19FF4, the motion
// object obscuring test, ported as sis_obscure_screen. Throws on
// mismatch.
//
// Usage:
//   make check-phosphor-diff_19ff4 MAME_ROMS=<roms>
//
// THE TITLE IS ONE BLIT AND TWO LINES. $22A3E holds 'MOTION
// OBJECT' and CHAINS to $22A4A, 'OBSCURING TEST', through the
// link byte at +6 and the pointer at +8, so the blitter draws
// both from a single descriptor. Both sit inside sis_creditdesc,
// which is a ten-descriptor block rather than one record, so the
// port reaches the title as that cell plus $18.
//
// SEVEN OBJECTS, TWO OF THEM STEERABLE. Entries 0 and 1 take
// their position from the x and y the loop carries; 2 to 6 are
// fixed bars at attribute $04E0. Moving the pair over the bars
// is the test. J1 pins the steerable pair at the entry values,
// J2 the five bars, and J3 the terminator.
//
// ENTRY 6'S SEQUENCE WORD POINTS AT ITSELF and that ends the
// list, the same rule sis_paltest_screen writes and the one
// $26E14 stops on.
//
// NOTHING IN THE CARTRIDGE CALLS THIS. The BIOS arrives through
// jump-table slot $10036, guarded by `cmpi.w #$4EF9` on the
// slot, so the entry is planted on both images.
//
// THE CALLEE BREAKPOINTS MOVE BETWEEN THE LEGS, as in
// diff_1a286: ours calls sis_round_reset by symbol, so Atari's
// patched entry at $1A236 never runs there, while the slot at
// $142 is reached on both.
//
// IT NEVER RETURNS, which is not a problem to work around. The
// loop leaves only when bit 0 of sis_inport goes clear, and on
// an idle board that bit is set - the same bit the entry spin
// reads the other way round. So the body is read where the
// machine sits, one frame into the loop.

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

    // Stage all 28 words so a write that never lands reads $5A5A
    // rather than a zero that was already there.
    for i in 0..7 {
        h::poke16(m, 0xA02000 + i * 2, 0x5A5A);
        h::poke16(m, 0xA02080 + i * 2, 0x5A5A);
        h::poke16(m, 0xA02100 + i * 2, 0x5A5A);
        h::poke16(m, 0xA02180 + i * 2, 0x5A5A);
    }
    h::poke16(m, 0x400008, 0x5A5A);
    h::poke16(m, 0x40000A, 0x5A5A);

    // No direction asked for, so the pair stays where it starts.
    h::poke16(m, 0x400000, 0);

    let entry = if ported {
        m.address(0, "sis_obscure_screen")
    } else {
        0x19FF4
    };
    let reset = if ported {
        m.address(0, "sis_round_reset")
    } else {
        0x1A236
    };

    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", entry);

    // J0: the entry spin falls through and the round reset and
    // the two blits are reached in order.
    pop_over(m, reset);
    pop_over(m, 0x142);
    pop_over(m, 0x142);

    // Still masked, so the two cells land and the CPU parks in the
    // frame wait it cannot leave.
    m.run_frames(1);
    h::check_clean(m, tag + " j0");
    want(h::rd16(m, 0x400008), 0, tag + " j0 the cell behind $1D8 is cleared");
    want(h::rd16(m, 0x40000A), 0, tag + " j0 and the one behind $1DC");
    print(tag + " j0 ok");

    // One pass of the loop, with the mask lifted only for the wait.
    m.set_reg(0, "sr", 0x2000);
    m.run_frames(3);
    m.set_reg(0, "sr", 0x2700);
    h::check_clean(m, tag + " the body");

    // J1: the steerable pair, at the entry position of $80 by $80.
    // x is scaled by 32 and entry 0 sits eight short of entry 1;
    // y is scaled the same way with bit 0 forced on.
    want(h::rd16(m, 0xA02100), 0x0F00, tag + " j1 entry 0 x is (x-8)*32");
    want(h::rd16(m, 0xA02000), 0x1001, tag + " j1 entry 0 y is y*32 or 1");
    want(h::rd16(m, 0xA02080), 0x0001, tag + " j1 entry 0 attribute");
    want(h::rd16(m, 0xA02180), 0x0001, tag + " j1 entry 0 sequence");
    want(h::rd16(m, 0xA02102), 0x1000, tag + " j1 entry 1 x is x*32");
    want(h::rd16(m, 0xA02002), 0x1001, tag + " j1 entry 1 y matches entry 0");
    want(h::rd16(m, 0xA02082), 0x0003, tag + " j1 entry 1 attribute");
    want(h::rd16(m, 0xA02182), 0x0002, tag + " j1 entry 1 sequence");
    print(tag + " j1 ok");

    // J2: the five fixed bars they pass over, every one at the
    // same attribute and differing only in y.
    let ys = [0xFF05, 0x0505, 0x0B05, 0x1105, 0x1705];
    let xs = [0x1000, 0x1000, 0x9000, 0x1000, 0x1000];
    for k in 0..5 {
        want(h::rd16(m, 0xA02100 + (k + 2) * 2), xs[k],
             tag + " j2 bar " + k + " x");
        want(h::rd16(m, 0xA02000 + (k + 2) * 2), ys[k],
             tag + " j2 bar " + k + " y");
        want(h::rd16(m, 0xA02080 + (k + 2) * 2), 0x04E0,
             tag + " j2 bar " + k + " shares the attribute");
    }
    print(tag + " j2 ok");

    // J3: the sequence chains forward and then stops on itself.
    for i in 0..6 {
        want(h::rd16(m, 0xA02180 + i * 2), i + 1,
             tag + " j3 the sequence chains forward");
    }
    want(h::rd16(m, 0xA02180 + 12), 6,
         tag + " j3 and the last entry points at itself");
    print(tag + " j3 ok");

    4
}

vectors += run_leg(leg(false), false, "rom");
vectors += run_leg(leg(true), true, "ours");

print("diff_19ff4: " + vectors + " vectors ok over both images");
