// diff_28fde.rhai - ROM-vs-C differential for $28FDE, the fixed
// text blit, ported as sis_blit_at. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28fde.rhai \
//     --machine marblemadness <roms>
//
// Fourteen instructions and the shape $28F62 already has: stage
// the two position words into the descriptor at $400434 through
// $255A, then hand that descriptor to the word blitter $2572
// with a fixed attribute of $3400.
//
// WHAT IT ADDS over $28F62 is that the descriptor and the
// attribute are both FIXED, and that its own two arguments
// arrive as the LOW WORDS of longs and are sign extended before
// being passed on. J1 drives a negative position so that
// extension is pinned rather than assumed.
//
// WHAT CHANGED WHEN IT WAS PORTED, and it is not just a second
// leg. This script used to break at $010C's sibling $13C, read
// the three longs the ROM pushes, and return by hand without
// running it. OUR PORT NEVER CALLS $13C: bios_desc writes the
// three descriptor bytes directly, as every other caller in
// src/text.c does, so that interception cannot happen on our
// leg and asserting the pushed longs would only ever describe
// Atari's calling sequence.
//
// SO THE DESCRIPTOR IS THE SUBJECT NOW. $13C is allowed to run
// on the ROM leg - it writes three bytes and nothing else - and
// both legs are then asked what landed at $400434. That is the
// observable the two share, and it is what a caller downstream
// would see. Only the blitter is still stepped over, because
// performing a blit reaches hardware.

import "mach" as h;

const DESC = 0x400434;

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

// Break at `entry`, read two longs of arguments, return by hand
// without running it.
fn step_over(m, entry) {
    m.run_until(0, entry, 20000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let a = h::rd32(m, sp + 4);
    let b = h::rd32(m, sp + 8);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    [a, b]
}

fn run(m, x, y) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, x);
    h::poke32(m, 0x401288, y);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x28FDE);
}

// Sentinels in all three bytes the descriptor's writer touches, so
// a port that wrote none of them fails rather than inheriting a
// previous vector's values.
fn arm(m) {
    h::poke8(m, global::DESC, 0xAA);
    h::poke8(m, global::DESC + 1, 0xBB);
    h::poke8(m, global::DESC + 6, 0xCC);
}

fn place(m, x, y, tag) {
    arm(m);
    run(m, x, y);
    let b = step_over(m, 0x142);
    m.run_until(0, 0x400160, 20000);
    h::check_clean(m, tag);
    want(b[0], global::DESC, tag + " the blit takes the fixed descriptor");
    want(b[1], 0x3400, tag + " with the fixed attribute");
    [h::rd8(m, global::DESC), h::rd8(m, global::DESC + 1),
     h::rd8(m, global::DESC + 6)]
}

fn run_leg(m, tag) {
    h::arm_trap(m);

    // J0: the plain case. Both positions land and the link byte is
    // cleared, which is the third thing $2566 writes.
    let d = place(m, 5, 7, tag + " j0");
    want(d[0], 5, tag + " j0 the column lands");
    want(d[1], 7, tag + " j0 the row lands");
    want(d[2], 0, tag + " j0 the link byte is cleared");
    print(tag + " j0 ok");

    // J1: the arguments are the LOW WORDS of their longs, so a high
    // half of $FFFF is ignored, and the descriptor keeps only the
    // low BYTE of each - a position of $FFFB arrives as $FB.
    let d1 = place(m, 0xFFFFFFFB, 0xFFFF0007, tag + " j1");
    want(d1[0], 0xFB, tag + " j1 the column narrows to its low byte");
    want(d1[1], 7, tag + " j1 and the high half of the row is ignored");
    print(tag + " j1 ok");

    // J2: a column whose low word is $0100 reaches the descriptor as
    // zero, which is the narrowing J1 only half shows.
    let d2 = place(m, 0x0100, 0x0200, tag + " j2");
    want(d2[0], 0, tag + " j2 $0100 narrows to zero");
    want(d2[1], 0, tag + " j2 $0200 narrows to zero");
    print(tag + " j2 ok");

    3
}

vectors += run_leg(leg(false), "rom");
vectors += run_leg(leg(true), "ours");

print("diff_28fde: " + vectors + " vectors ok over both images");
