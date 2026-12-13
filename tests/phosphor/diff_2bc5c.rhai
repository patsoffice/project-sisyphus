// diff_2bc5c.rhai - ROM-vs-C differential for $2BC5C, the bank
// select sequencer, ported as sis_2bc5c. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_2bc5c.rhai \
//     --machine marblemadness <roms>
//
// One flag word in, one word out. It masks interrupts, reads
// the window at $080000 and $086984 in an order its flag bits
// choose, hands bits 2 and 3 to $2FF40 when bit 4 is set, reads
// $80080 plus bits 5 and 6, and unmasks on the way out.
//
// WHAT THIS CAN AND CANNOT WITNESS. Bits 0, 1 and 7 each add a
// read of a dead window and change nothing a CPU can see: no
// script, and no C port, can tell whether they happened. They
// are modeled because the ROM does them, and they are pinned
// nowhere. What is left is real and is what this file asserts:
// the argument handed to $2FF40, the one bit that decides
// whether it is called at all, D2 coming back intact, and the
// interrupt level on return.
//
// IT RETURNS AT LEVEL 0, NOT THE LEVEL IT WAS CALLED AT. The
// tail is a plain `move #$2000,SR`, so a caller at level 7 is
// handed back an unmasked machine. J0 enters at $2700 and
// checks for $2000, which is the opposite of what $2FFB8 does
// two routines along and easy to port the other way round.
//
// $2FF40's ARGUMENT IS BITS 2 AND 3 SHIFTED DOWN, not the flag
// word: J2 sets both so that a port passing the word, or
// shifting the wrong way, lands somewhere else.

import "mach" as h;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Enter at level 7 with D2 staged, run to the trap, and hand
// back the answer, D2 and the SR.
fn seq(m, flags, label) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, flags);
    m.set_reg(0, "d2", 0x5A5A5A5A);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x2BC5C);
    m.run_until(0, 0x400160, 20000);
    h::check_clean(m, label);
    [m.regs(0)["D0"] & 0xFFFF, m.regs(0)["D2"], m.regs(0)["SR"] & 0x0700]
}

// The same, stopping at $2FF40 to read the argument it was
// handed, then stepping over it.
fn seq_to_copy(m, flags, label) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, flags);
    m.set_reg(0, "d2", 0x5A5A5A5A);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x2BC5C);
    m.run_until(0, 0x2FF40, 20000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let arg = h::rd32(m, sp + 4);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    m.run_until(0, 0x400160, 20000);
    h::check_clean(m, label);
    arg
}

h::arm_trap(m);

// J0: no flags at all. The window is dead, so the answer is 0,
// and the two things that are real: D2 comes back and the
// machine comes back UNMASKED from a masked call.
let r0 = seq(m, 0, "j0");
want(r0[0], 0, "j0 a dead window answers 0");
want(r0[1], 0x5A5A5A5A, "j0 and D2 comes back intact");
want(r0[2], 0x0000, "j0 and it returns at level 0, not 7");
vectors += 1;
print("j0 ok");

// J1: bit 4 alone calls $2FF40 with 0, bits 2 and 3 being
// clear.
want(seq_to_copy(m, 0x10, "j1"), 0, "j1 bit 4 calls $2FF40 with 0");
vectors += 1;
print("j1 ok");

// J2: bits 2 and 3 become the argument, shifted down to 3. A
// port handing over the flag word would pass $1C.
want(seq_to_copy(m, 0x1C, "j2"), 3, "j2 bits 2 and 3 shift down");
vectors += 1;
print("j2 ok");

// J3: bit 2 alone is 1, which tells the shift from a mask.
want(seq_to_copy(m, 0x14, "j3"), 1, "j3 bit 2 alone is 1");
vectors += 1;
print("j3 ok");

// J4: the bits that only pick window addresses leave the answer
// and the register discipline alone, every one of them set.
let r4 = seq(m, 0xE3, "j4");
want(r4[0], 0, "j4 the read-only bits change no answer");
want(r4[1], 0x5A5A5A5A, "j4 and D2 still comes back");
want(r4[2], 0x0000, "j4 and the level still drops");
vectors += 1;
print("j4 ok");

print("diff_2bc5c: " + vectors + " vectors ok");
