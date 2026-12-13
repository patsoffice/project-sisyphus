// diff_17230.rhai - ROM-vs-C differential for $17230, the ghost
// table walk, ported as sis_ghostall. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_17230.rhai \
//     --machine marblemadness <roms>
//
// The ghost-side twin of $1493C: no state and no answer, just
// the seven stride-$42 records from $401482 handed to $1725A in
// order. So the only thing a port can get wrong is WHICH
// addresses it passes and HOW MANY times.
//
// Same technique as diff_1493c.rhai and diff_10fce.rhai: break
// at the callee's entry, read the argument the caller pushed at
// (a7+4) and the return address at (a7), then return by hand so
// the callee never runs. $1725A has its own differential, and
// keeping it out of this one means the records need no staging.

import "mach" as h;

const RECS = 0x401482;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn through(m, ret_exp, what) {
    m.run_until(0, 0x1725A, 20000);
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

h::arm_trap(m);
h::budget(m, 0);
h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x17230);

// Seven calls, each returning to the instruction after the jsr
// at $17244, with the record base advancing by $42.
for k in 0..7 {
    let arg = through(m, 0x1724A, "call " + k);

    want(arg, RECS + k * 0x42, "call " + k + " passes record " + k);
    vectors += 1;
}

// An eighth call would mean the counter never reached 7, so run
// to the planted return and check the routine is done.
m.run_until(0, 0x400160, 20000);
h::check_clean(m, "17230");
vectors += 1;
print("seven calls, then rts");

print("diff_17230: " + vectors + " vectors ok");
