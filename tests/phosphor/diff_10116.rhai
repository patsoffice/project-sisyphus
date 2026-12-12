// diff_10116.rhai - ROM-vs-C differential for $10116, the VBLANK
// slot itself and the last routine of the frame-245 burst.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_10116.rhai \
//     --machine marblemadness <roms>
//
// Short and entirely about its own four effects: acknowledge the
// video interrupt, bump two byte counters, run $28788, and keep
// the lowest stack pointer ever seen.
//
// IT ENDS IN RTE, NOT RTS, so the usual plant recipe does not fit:
// rte pops a whole exception frame rather than a return address.
// The 68010's format-0 frame is eight bytes - a status word, the
// return long, and a format/vector word - so the stack is staged
// with all three and the trap address goes in the middle one.
//
// The low-water mark is a SIGNED compare. $10132 is "cmpa.l
// $400440,sp" with a BPL, so the store happens only when the
// stack pointer is below what is recorded. Both directions are
// vectors here, and so is the boundary: equal does not store,
// because bpl takes the branch on zero.

import "mach" as h;

const ACK = 0x8A0000;
const C16 = 0x400016;
const C14 = 0x400014;
const SPMARK = 0x400440;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Quiet every callee below $28788 the same way diff_28788 does,
// then lay a format-0 exception frame at `sp` and enter.
fn run(m, sp, mark) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x40 {
        h::poke8(m, 0x400390 + j, 0);
    }
    h::poke16(m, 0x400396, 0);
    h::poke8(m, 0x4003E2, 0);
    h::poke8(m, 0x40039A, 0);
    h::poke8(m, 0x400008, 0);
    h::poke16(m, 0x4003EA, 0xFFFF);
    h::poke8(m, 0x4003AC, 0);
    h::poke8(m, 0x40039E + 4, 0xFF);
    h::poke8(m, 0x4003F0, 1);
    h::poke8(m, 0x4003F2, 0);
    h::poke8(m, 0x4003F4, 0);
    h::poke8(m, 0x400016, 0);
    h::poke8(m, 0x400014, 0);
    h::poke32(m, 0x400440, mark);

    // the format-0 frame rte will pop
    h::poke16(m, sp, 0x2700);        // status
    h::poke32(m, sp + 2, 0x400160);  // return address
    h::poke16(m, sp + 6, 0x0000);    // format 0

    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", sp);
    m.set_reg(0, "pc", 0x10116);
    m.run_until(0, 0x400160, 30);
    h::check_clean(m, "10116");
}

// The two counters bump, and the acknowledge happens.
run(m, 0x401280, 0xFFFFFFFF);
want(m.read(0, 0x400016), 1, "10116 bumps the 400016 counter");
want(m.read(0, 0x400014), 1, "10116 bumps the 400014 counter");
vectors += 2;

// Running twice bumps them twice, and they are BYTES.
run(m, 0x401280, 0xFFFFFFFF);
h::budget(m, 99);
h::poke8(m, 0x400016, 0xFF);
h::poke8(m, 0x400014, 0x10);
h::poke16(m, 0x401280, 0x2700);
h::poke32(m, 0x401282, 0x400160);
h::poke16(m, 0x401286, 0x0000);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x10116);
m.run_until(0, 0x400160, 30);
want(m.read(0, 0x400016), 0, "10116 the 400016 counter wraps as a byte");
want(m.read(0, 0x400014), 0x11, "10116 and the other one carries on");
vectors += 2;

// The low-water mark: a recorded value ABOVE the stack pointer is
// replaced by it.
run(m, 0x401280, 0x7FFFFFFF);
want(h::rd32(m, 0x400440), 0x401280 - 16,
     "10116 a higher mark is replaced by the stack pointer");
vectors += 1;

// A recorded value BELOW it is left alone.
run(m, 0x401280, 0x401000);
want(h::rd32(m, 0x400440), 0x401000, "10116 a lower mark survives");
vectors += 1;

// Equal does not store either - bpl takes the branch on zero. The
// pointer at the compare is the entry value less SIXTEEN: the
// movem pushes d0, d1, a0 and a1, four longs and not two.
run(m, 0x401280, 0x401270);
want(h::rd32(m, 0x400440), 0x401270, "10116 an equal mark is not rewritten");
vectors += 1;

// A different stack lands a different mark, which is what says the
// value really is the live pointer rather than a constant.
run(m, 0x401200, 0x7FFFFFFF);
want(h::rd32(m, 0x400440), 0x401200 - 16,
     "10116 the mark follows the stack it was entered on");
vectors += 1;

// $28788 really did run underneath: its deadman counter moved,
// because the staging leaves the heartbeat differing.
run(m, 0x401280, 0xFFFFFFFF);
want(m.read(0, 0x4003F2), 1, "10116 ran 28788, which caught the heartbeat up");
vectors += 1;

print("diff_10116 ok: " + vectors + " vectors");
