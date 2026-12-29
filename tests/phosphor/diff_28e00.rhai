// diff_28e00.rhai - ROM-vs-C differential for $28E00, the
// service-and-blit pair, ported as sis_hex_place. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28e00.rhai \
//     --machine marblemadness <roms>
//
// Nineteen instructions: hand the BIOS service at $010C three
// longs, then call $28FDE with two positions. Four arguments
// go in and all four are used.
//
// THE FIRST IS PASSED ON WHOLE as a long, while the other three
// arrive as the LOW WORDS of their longs and are sign extended
// on the way out. J1 drives high halves into all four to show
// which of them survive.
//
// The stack offsets in the listing are all four past what the
// argument numbers suggest, because $28E00 saves D2 before it
// reads any of them.
//
// STEPPING $010C OVER IS MANDATORY, not a convenience. $3A08
// compares a WORD at 22(sp) against 1 to choose a space over a
// '0' for the positions left once the value runs out, and
// $28E1A pushes only three longs - so that flag is read from
// the caller's own saved D2. Our stack holds something else
// there by construction, so the FORMATTED TEXT can never agree
// between the two images and only the arguments can.
//
// AND THE SECOND CALLEE MOVES ON THE PORTED LEG. Our port calls
// sis_blit_at as an ordinary C call inside one translation
// unit, so the patched entry at $28FDE is never executed there
// and a breakpoint on it would wait for ever. Substituting a
// caller takes its callee's entry with it; the breakpoint
// follows the symbol instead.
//
// AND THAT CALL IS A TAIL CALL, which changes what the
// breakpoint means. GCC shuffles the two positions into
// sis_hex_place's own frame and ends on `jmp sis_blit_at`, so
// the stack top at the symbol is the SENTINEL rather than a
// return into the caller - the routine is already finished.
// Stepping over it the way the ROM leg does would set the PC to
// the sentinel and then execute it, which faults. finish()
// below is what makes both legs end the same way.

import "mach" as h;

const CELL = 0x400436;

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

fn through(m, entry) {
    m.run_until(0, entry, 20000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let a = h::rd32(m, sp + 4);
    let b = h::rd32(m, sp + 8);
    let c = h::rd32(m, sp + 12);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    [a, b, c]
}

// Run to the sentinel, unless the tail call already left us on
// it. On the ROM leg there is always an rts still to come; on
// ours there may not be.
fn finish(m, tag) {
    if m.pc(0) != 0x400160 {
        m.run_until(0, 0x400160, 20000);
    }
    h::check_clean(m, tag);
}

fn run(m, a1, a2, a3, a4) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, a1);
    h::poke32(m, 0x401288, a2);
    h::poke32(m, 0x40128C, a3);
    h::poke32(m, 0x401290, a4);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x28E00);
}

fn run_leg(m, ported, tag) {
    h::arm_trap(m);

    let blit = if ported { m.address(0, "sis_blit_at") } else { 0x28FDE };

    // J0: the plain case. The service takes the first argument
    // whole, the cell at $400436, and the second sign extended; the
    // blit takes the third and fourth.
    h::poke32(m, global::CELL, 0x12345678);
    run(m, 0x11112222, 7, 5, 9);
    let s = through(m, 0x10C);
    let b = through(m, blit);
    finish(m, tag + " j0");
    want(s[0], 0x11112222, tag + " j0 the service takes argument one whole");
    want(s[1], 0x12345678, tag + " j0 and the $400436 cell");
    want(s[2], 7, tag + " j0 and argument two");
    want(b[0], 5, tag + " j0 the blit takes argument three");
    want(b[1], 9, tag + " j0 and argument four");
    print(tag + " j0 ok");

    // J1: high halves. The first survives whole, while the other
    // three are taken as low words and sign extended.
    h::poke32(m, global::CELL, 0);
    run(m, 0xAAAABBBB, 0xFFFF0007, 0xFFFFFFFB, 0x1234FFF9);
    let s2 = through(m, 0x10C);
    let b2 = through(m, blit);
    finish(m, tag + " j1");
    want(s2[0], 0xAAAABBBB, tag + " j1 argument one keeps its high half");
    want(s2[2], 7, tag + " j1 argument two loses its high half");
    want(b2[0] & 0xFFFFFFFF, 0xFFFFFFFB, tag + " j1 argument three sign-extends");
    want(b2[1] & 0xFFFFFFFF, 0xFFFFFFF9, tag + " j1 argument four too");
    print(tag + " j1 ok");

    // J2: the formatter's destination follows the descriptor's own
    // text pointer, so moving that cell moves where it writes. A
    // port that used SIS_BLITDESC_ADDR + 2 as the destination
    // instead of reading through it would pass J0 and fail here.
    h::poke32(m, global::CELL, 0x00401F80);
    run(m, 1, 2, 3, 4);
    let s3 = through(m, 0x10C);
    through(m, blit);
    finish(m, tag + " j2");
    want(s3[1], 0x00401F80, tag + " j2 the destination is read through the cell");
    print(tag + " j2 ok");

    3
}

vectors += run_leg(leg(false), false, "rom");
vectors += run_leg(leg(true), true, "ours");

print("diff_28e00: " + vectors + " vectors ok over both images");
