// diff_1ace0.rhai - ROM-vs-C differential for $1ACE0, the banked
// ROM checksum, ported as sis_1ace0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1ace0.rhai \
//     --machine marblemadness <roms>
//
// Four banks, and for each the bytes at $080004-$08007B and
// $0800E4-$081FFF are summed into one byte. The answer is 1 when
// that byte comes out $FB.
//
// WHAT THIS SCRIPT OWNS is the SHAPE: four passes, each preceded
// by a bank select, with the bank number counting 0 to 3. The
// arithmetic - the two ranges, the gap between them, the byte
// wrap - is owned by the host vectors, where the summed bytes
// can be chosen rather than being whatever the ROM holds. Here
// the window is read-only, so a vector over its real contents
// could only record what the board produced.
//
// J0 steps over each select and reads the bank number the caller
// pushed, which is the one thing about the pass structure a port
// can get wrong without the answer changing: summing the same
// bank four times gives a plausible byte too.

import "mach" as h;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

h::arm_trap(m);

// J0: four selects, numbered 0 to 3, stepped over so the summing
// runs against whatever bank is live. The answer is not asserted
// here for exactly that reason.
h::budget(m, 0);
h::poke32(m, 0x401280, 0x400160);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x1ACE0);

for k in 0..4 {
    m.run_until(0, 0x2FFB8, 4000000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let bank = h::rd32(m, sp + 4);

    want(bank, k, "j0 select " + k + " asks for bank " + k);
    want(ret, 0x1ACF4, "j0 select " + k + " returns past the jsr");
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
}
m.run_until(0, 0x400160, 4000000);
h::check_clean(m, "j0");
vectors += 1;
print("j0 ok");

// J1: a full run, selects and all. The answer has to be 0 or 1,
// and nothing in the window changes, so a second pass must agree
// with the first.
let a = h::plant(m, 0x401280, 0x1ACE0, "j1a", 4000000, []);
let b = h::plant(m, 0x401280, 0x1ACE0, "j1b", 4000000, []);

if a != 0 && a != 1 {
    throw "j1: the answer is neither 0 nor 1, it is $" + a.to_hex();
}
want(b, a, "j1 the checksum repeats");
print("the board's own image answers " + a);
vectors += 1;
print("j1 ok");

print("diff_1ace0: " + vectors + " vectors ok");
