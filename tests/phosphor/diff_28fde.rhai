// diff_28fde.rhai - ROM-vs-C differential for $28FDE, the fixed
// text blit, ported as sis_28fde. Throws on mismatch.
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
// Both callees are BIOS and are stepped over: the port stages
// them rather than performing them, and what this owns is which
// calls happen with what.

import "mach" as h;

const DESC = 0x400434;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Break at `entry`, read three longs of arguments, return by
// hand without running it.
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

fn run(m, x, y) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, x);
    h::poke32(m, 0x401288, y);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x28FDE);
}

h::arm_trap(m);

// J0: the plain case. $255A takes the descriptor and the two
// positions, then the blitter takes the descriptor and $3400.
run(m, 5, 7);
let s = through(m, 0x13C);
let b = through(m, 0x142);
m.run_until(0, 0x400160, 20000);
h::check_clean(m, "j0");
want(s[0], DESC, "j0 the stage takes the fixed descriptor");
want(s[1], 5, "j0 and the x position");
want(s[2], 7, "j0 and the y position");
want(b[0], DESC, "j0 the blit takes the same descriptor");
want(b[1], 0x3400, "j0 with the fixed attribute");
vectors += 1;
print("j0 ok");

// J1: the arguments are the LOW WORDS of their longs and are
// sign extended, so a high half of $FFFF is ignored and a
// position of $FFFB arrives as -5 rather than $FFFB.
run(m, 0xFFFFFFFB, 0xFFFF0007);
let s2 = through(m, 0x13C);
through(m, 0x142);
m.run_until(0, 0x400160, 20000);
h::check_clean(m, "j1");
want(s2[1] & 0xFFFFFFFF, 0xFFFFFFFB, "j1 x sign-extends from the low word");
want(s2[2], 7, "j1 and the high half of y is ignored");
vectors += 1;
print("j1 ok");

print("diff_28fde: " + vectors + " vectors ok");
