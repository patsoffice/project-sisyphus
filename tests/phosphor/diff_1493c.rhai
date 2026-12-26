// diff_1493c.rhai - ROM-vs-C differential for $1493C, the actor
// table walk, ported as sis_actor_tick_all. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1493c.rhai \
//     --machine marblemadness <roms>
//
// WHAT THE ROUTINE OWNS IS ITS ARGUMENTS. $1493C has no state
// and no answer: it walks the four stride-$60 actor records from
// $401302 and hands each to $14966, four times, in order. So
// the only thing a port can get wrong is WHICH addresses it
// passes and HOW MANY times, which is what this pins.
//
// The technique is diff_10fce.rhai's: break at the callee's
// entry, read the argument the caller pushed at (a7+4) and the
// return address at (a7), then set a7 past both and pc to the
// return so the callee never runs. That keeps $14966's own work
// - which has its own differential - out of these vectors
// entirely, and it means the records need no staging at all.

import "mach" as h;

const ACTORS = 0x401302;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Break at $14966, read its pushed argument, then return by
// hand without running it.
fn through(m, ret_exp, what) {
    m.run_until(0, 0x14966, 20000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let arg = h::rd32(m, sp + 4);

    if ret != ret_exp {
        throw what + ": returns to $" + ret.to_hex() + " want $"
              + ret_exp.to_hex();
    }
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    arg
}

// STOCK SET ON PURPOSE (project-sisyphus-vg2n):
// it watches $14966, which $1493C reaches four
// times. Substituting the caller takes the callee's entry with it, so
// the inner address is never reached and the run hits the planted
// sentinel instead.
//
// This file is therefore NOT a check on the port, and the
// routine it names is substituted. tools/audit.py holds the
// marker to an issue so that stays visible.

h::arm_trap(m);
h::budget(m, 0);
h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x1493C);

// The four calls, each returning to the instruction after the
// jsr at $14950, with the record base advancing by $60.
for k in 0..4 {
    let arg = through(m, 0x14956, "call " + k);

    want(arg, ACTORS + k * 0x60, "call " + k + " passes record " + k);
    vectors += 1;
}

// A fifth call would mean the counter never reached 4, so run
// to the planted return and check the routine is done.
m.run_until(0, 0x400160, 20000);
h::check_clean(m, "1493c");
vectors += 1;
print("four calls, then rts");

print("diff_1493c: " + vectors + " vectors ok");
