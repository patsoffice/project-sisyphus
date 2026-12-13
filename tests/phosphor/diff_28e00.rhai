// diff_28e00.rhai - ROM-vs-C differential for $28E00, the
// service-and-blit pair, ported as sis_28e00. Throws on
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
// Both callees are stepped over: $010C is BIOS the port does
// not model, and $28FDE has its own differential.

import "mach" as h;

const CELL = 0x400436;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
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

h::arm_trap(m);

// J0: the plain case. The service takes the first argument
// whole, the cell at $400436, and the second sign extended; the
// blit takes the third and fourth.
h::poke32(m, CELL, 0x12345678);
run(m, 0x11112222, 7, 5, 9);
let s = through(m, 0x10C);
let b = through(m, 0x28FDE);
m.run_until(0, 0x400160, 20000);
h::check_clean(m, "j0");
want(s[0], 0x11112222, "j0 the service takes argument one whole");
want(s[1], 0x12345678, "j0 and the $400436 cell");
want(s[2], 7, "j0 and argument two");
want(b[0], 5, "j0 the blit takes argument three");
want(b[1], 9, "j0 and argument four");
vectors += 1;
print("j0 ok");

// J1: high halves. The first survives whole, while the other
// three are taken as low words and sign extended.
h::poke32(m, CELL, 0);
run(m, 0xAAAABBBB, 0xFFFF0007, 0xFFFFFFFB, 0x1234FFF9);
let s2 = through(m, 0x10C);
let b2 = through(m, 0x28FDE);
m.run_until(0, 0x400160, 20000);
h::check_clean(m, "j1");
want(s2[0], 0xAAAABBBB, "j1 argument one keeps its high half");
want(s2[2], 7, "j1 argument two loses its high half");
want(b2[0] & 0xFFFFFFFF, 0xFFFFFFFB, "j1 argument three sign-extends");
want(b2[1] & 0xFFFFFFFF, 0xFFFFFFF9, "j1 argument four too");
vectors += 1;
print("j1 ok");

print("diff_28e00: " + vectors + " vectors ok");
