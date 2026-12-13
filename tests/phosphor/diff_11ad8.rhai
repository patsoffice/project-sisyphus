// diff_11ad8.rhai - ROM-vs-C differential for $11AD8, the table
// hand-off, ported as sis_11ad8. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_11ad8.rhai \
//     --machine marblemadness <roms>
//
// The routine hands the BIOS service at $01B4 one stride-8
// entry of the $1EEA0 table at a time, from the index its
// argument gives up to 9. It has no state and no answer, so the
// observable is the argument pairs and how many of them there
// are, which is what this pins.
//
// THE COUNTER IS A BYTE compared against 10, and it starts from
// the argument. An index past 9 therefore does NOT clamp: it
// counts up through 255 and wraps before it reaches 10. J3 only
// shows the cheap half of that, an argument of exactly 10
// making no calls at all, because driving the wrap would mean
// stepping over 246 of them.
//
// Same technique as diff_1493c.rhai: break at the callee, read
// the two arguments the caller pushed, then return by hand so
// the BIOS routine never runs. The index is at (a7+4) and the
// table pointer at (a7+8), the ROM pushing the pointer first.

import "mach" as h;

const TAB = 0x1EEA0;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Start the routine with one long argument and step over every
// $01B4 call, returning how many there were.
// Rhai does not carry top-level consts into function scope, so
// the table base is passed in rather than read from TAB here.
fn run(m, tab, first, expect, label) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, first);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x11AD8);

    let n = 0;

    while n < expect {
        m.run_until(0, 0x1B4, 40000);
        let sp = m.regs(0)["A7"];
        let ret = h::rd32(m, sp);
        let idx = h::rd32(m, sp + 4);
        let ptr = h::rd32(m, sp + 8);

        want(ret, 0x11B08, label + " call " + n + " returns past the jsr");
        want(idx, first + n, label + " call " + n + " index");
        want(ptr, tab + (first + n) * 8, label + " call " + n + " pointer");
        m.set_reg(0, "a7", sp + 4);
        m.set_reg(0, "pc", ret);
        n += 1;
    }
    m.run_until(0, 0x400160, 40000);
    h::check_clean(m, label);
}

h::arm_trap(m);

// J0: from 0, so all ten entries go through in order.
run(m, TAB, 0, 10, "j0");
vectors += 1;
print("j0 ok");

// J1: from 7, so only the last three.
run(m, TAB, 7, 3, "j1");
vectors += 1;
print("j1 ok");

// J2: from 9, the single-entry case.
run(m, TAB, 9, 1, "j2");
vectors += 1;
print("j2 ok");

// J3: from 10, which matches the counter at once and calls
// nothing. The loop tests BEFORE the body, which this is the
// only case to show.
run(m, TAB, 10, 0, "j3");
vectors += 1;
print("j3 ok");

print("diff_11ad8: " + vectors + " vectors ok");
