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
//
// THE CALLEE IS sis_actor_tick AND NOT $14966. Our walk reaches it as
// a C call, so the ROM entry is executed by nothing and a vector that
// waits there runs to the planted sentinel; that is what this file did
// for as long as it ran on the stock set.
//
// THE RETURN ADDRESS IS NO LONGER A CONSTANT, and what replaces it is
// a stronger fact. Atari's four `jsr`s all returned to $14956 because
// its walk is a loop; ours is a loop too, so the four returns are
// EQUAL to each other without naming an address Atari chose. A port
// that unrolled the walk would pass the argument checks and fail that
// one.

import "mach" as h;

// THE PATCHED IMAGE, AND NOT THE ONE ON THE COMMAND LINE. check-phosphor
// runs this with --machine marblemadness $(MAME_ROMS), which is Atari's
// stock set, so a script that never opens a romset compares Atari with
// the model and says nothing about our port. This line was missing when
// $13D38 was ported: its differential passed green with a deliberate bug
// in the port, which is how the omission came to light.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const ACTORS = 0x401302;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Break at $14966, read its pushed argument, then return by
// hand without running it.
fn through(m, what) {
    let tick = m.address(0, "sis_actor_tick");

    if tick == () {
        throw what + ": build/rom3.elf has no sis_actor_tick, so this " +
              "vector would wait at an address nothing enters";
    }
    m.run_until(0, tick, 20000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let arg = h::rd32(m, sp + 4);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    [arg, ret]
}

h::arm_trap(m);
h::budget(m, 0);
h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x1493C);

// The four calls, each returning to the one call site our loop has,
// with the record base advancing by $60.
let rets = [];

for k in 0..4 {
    let r = through(m, "call " + k);

    want(r[0], ACTORS + k * 0x60, "call " + k + " passes record " + k);
    rets.push(r[1]);
    vectors += 1;
}

for k in 1..4 {
    want(rets[k], rets[0],
         "call " + k + " returns to the same site as call 0");
    vectors += 1;
}

// A fifth call would mean the counter never reached 4, so run
// to the planted return and check the routine is done.
m.run_until(0, 0x400160, 20000);
h::check_clean(m, "1493c");
vectors += 1;
print("four calls, then rts");

print("diff_1493c: " + vectors + " vectors ok");
