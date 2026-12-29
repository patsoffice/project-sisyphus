// diff_1ace0.rhai - ROM-vs-C differential for $1ACE0, the cartridge's
// ROM self-test, ported as sis_board_selftest. Throws on mismatch.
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
//
// BOTH IMAGES RUN. The ported leg enters the same $1ACE0, which on
// romset-mod holds the entry patch into rom3_1ace0, and waits at
// sis_bank_read rather than $2FFB8 - substituting the caller took
// its callee's entry with it, so the ROM address is never reached
// there. J2 is the vector that compares the two answers, and it is
// the only one that can fail for a wrong sum.

import "mach" as h;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    mm
}

// J0: four selects, numbered 0 to 3, stepped over so the summing
// runs against whatever bank is live. The answer is not asserted
// here for exactly that reason.
fn j0(m, ported, tag) {
    h::arm_trap(m);
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1ACE0);

    let select = if ported { m.address(0, "sis_bank_read") } else { 0x2FFB8 };

    for k in 0..4 {
        m.run_until(0, select, 4000000);
        let sp = m.regs(0)["A7"];
        let ret = h::rd32(m, sp);
        let bank = h::rd32(m, sp + 4);

        want(bank, k, tag + " select " + k + " asks for bank " + k);
        // The ROM's return address is a constant; ours is wherever
        // GCC put the call, and it may legitimately differ per pass
        // if the outer loop is unrolled, so only the ROM is pinned.
        if !ported {
            want(ret, 0x1ACF4, tag + " select " + k + " returns past the jsr");
        }
        m.set_reg(0, "a7", sp + 4);
        m.set_reg(0, "pc", ret);
    }
    m.run_until(0, 0x400160, 4000000);
    h::check_clean(m, tag);
}

// J1: a full run, selects and all. The answer has to be 0 or 1,
// and nothing in the window changes, so a second pass must agree
// with the first.
fn j1(m, tag) {
    let a = h::plant(m, 0x401280, 0x1ACE0, tag + "a", 4000000, []);
    let b = h::plant(m, 0x401280, 0x1ACE0, tag + "b", 4000000, []);

    if a != 0 && a != 1 {
        throw tag + ": the answer is neither 0 nor 1, it is $" + a.to_hex();
    }
    want(b, a, tag + " the checksum repeats");
    a
}

let stock = leg(false);
j0(stock, false, "j0 rom");
vectors += 1;
print("j0 rom ok");

let mod = leg(true);
j0(mod, true, "j0 ours");
vectors += 1;
print("j0 ours ok");

let rom_answer = j1(leg(false), "j1 rom");
print("the board's own image answers " + rom_answer);
vectors += 1;
print("j1 rom ok");

let our_answer = j1(leg(true), "j1 ours");
print("our image answers " + our_answer);
vectors += 1;
print("j1 ours ok");

// J2: the differential proper. Same window, same four banks, same
// gap - so the same byte and the same verdict.
want(our_answer, rom_answer, "j2 the two images agree");
vectors += 1;
print("j2 ok");

print("diff_1ace0: " + vectors + " vectors ok");
