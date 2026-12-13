// diff_1a236.rhai - ROM-vs-C differential for $1A236, the round
// reset, ported as sis_1a236. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a236.rhai \
//     --machine marblemadness <roms>
//
// Nineteen instructions: clear the state word at $400394 and
// $400662, set $400664 to 1, point $400474 at a long from the
// $2BE00 table, then run four calls in order.
//
// THE TABLE INDEX IS ALWAYS ZERO AND THE ROM COMPUTES IT ANYWAY.
// $1A24C re-reads $400394 - which $1A238 has just cleared - sign
// extends it, scales by four and adds $2BE00. So the index is
// dead, every time, and the port keeps the read rather than
// folding it to a constant. J1 shows it cannot be anything else
// by poking a nonzero value in first and watching it still land
// on entry zero.
//
// ONE ARGUMENT SERVES FOUR CALLS. $1A266 pushes a single zero
// and $1A280 pops it once, so the three calls after $28C7E see
// that same zero at their own sp+4. Stepping over each call
// lets this read the argument back and show it is the one long.
//
// The callees themselves are stepped over: all four are ported
// and have their own differentials, and running them here would
// bury what this routine does under what they do.

import "mach" as h;

const TABLE = 0x2BE00;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Break at a callee, read the argument the caller left at
// (a7+4), then return by hand without running it.
fn through(m, entry, what) {
    m.run_until(0, entry, 40000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let arg = h::rd32(m, sp + 4);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    arg
}

fn start(m) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1A236);
}

h::arm_trap(m);

// J0: the four cells and the four calls, in order.
h::poke16(m, 0x400394, 0x5A5A);
h::poke16(m, 0x400662, 0x5A5A);
h::poke16(m, 0x400664, 0x5A5A);
h::poke32(m, 0x400474, 0x5A5A5A5A);
start(m);
let a0 = through(m, 0x28C7E, "j0 first");
let a1 = through(m, 0x12174, "j0 second");
let a2 = through(m, 0x16F6C, "j0 third");
let a3 = through(m, 0x1A41E, "j0 fourth");
m.run_until(0, 0x400160, 40000);
h::check_clean(m, "j0");
want(h::rd16(m, 0x400394), 0, "j0 the state word clears");
want(h::rd16(m, 0x400662), 0, "j0 $400662 clears");
want(h::rd16(m, 0x400664), 1, "j0 $400664 takes 1");
want(h::rd32(m, 0x400474), h::rd32(m, TABLE), "j0 $400474 takes entry 0");
want(a0, 0, "j0 the pushed argument is zero");
want(a1, 0, "j0 and the second call sees the same long");
want(a2, 0, "j0 and the third");
want(a3, 0, "j0 and the fourth");
vectors += 1;
print("j0 ok");

// J1: a nonzero state word going in still lands on entry zero,
// because the clear happens before the read.
h::poke16(m, 0x400394, 3);
h::poke32(m, 0x400474, 0x5A5A5A5A);
start(m);
through(m, 0x28C7E, "j1 first");
through(m, 0x12174, "j1 second");
through(m, 0x16F6C, "j1 third");
through(m, 0x1A41E, "j1 fourth");
m.run_until(0, 0x400160, 40000);
h::check_clean(m, "j1");
want(h::rd32(m, 0x400474), h::rd32(m, TABLE),
     "j1 a nonzero state word still picks entry 0");
vectors += 1;
print("j1 ok");

print("diff_1a236: " + vectors + " vectors ok");
