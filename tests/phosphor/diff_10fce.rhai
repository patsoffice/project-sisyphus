// diff_10fce.rhai - ROM-vs-C differential for $10FCE, the per-frame
// driver, ported as sis_10fce. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_10fce.rhai \
//     --machine marblemadness <roms>
//
// WHAT THIS ROUTINE OWNS IS ITS ORDER, AND NOTHING ELSE. $10FCE has
// no branches at all: eleven jsr's in a straight line with two
// addq.b on $4003F0 between them, then rts. There is no state to
// stage and no answer to check, so the only thing a differential
// can pin - and the only thing a port can get wrong - is WHICH
// calls happen, in WHAT order, and where the two heartbeat bumps
// land among them.
//
// So the observable is control flow itself, with the technique
// diff_1101e.rhai and diff_11428.rhai already use: break at each
// callee's entry, read the return address the jsr pushed at (a7),
// then set a7 += 4 and pc to it so the callee never runs. Asserting
// those eleven return addresses in order proves the sequence with
// nothing in between - and it works whether or not the callee is
// ported, which matters here because seven of the eleven are not.
//
// WHY THE HEARTBEAT BUMPS ARE ASSERTED SEPARATELY. $4003F0 is the
// cell $28788's deadman watches: it compares it against $4003F2 and
// reboots the board through sis_deadman after 21 frames with no
// change. $10FCE bumping it TWICE per call is therefore part of the
// machine's liveness, not an incidental store, and a port that
// dropped one or moved it outside the sequence would be a reboot
// twenty-one frames later rather than a visible failure. The frame
// pacer $28DEA bumps the same cell once per wait, which is where
// the rest of the cadence comes from.
//
// FOUR OF THE ELEVEN ARE PORTED - $158CC, $19BAA, $12FD0 and
// $28624 - and seven are not: $13EE6, $251DE, $189E2, $1493C,
// $17230, $1912C and $1844A. The port calls the four and records
// the seven through sis_pending, so this script's job is to pin the
// order they would run in, which is what makes that record
// checkable.

import "mach" as h;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Nothing to stage but the heartbeat and the stack: the routine
// reads no cell it does not write.
fn stage(m) {
    h::budget(m, 0);
    h::arm_trap(m);
    h::poke8(m, 0x4003F0, 0x10);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x10FCE);
}

fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

// Break at a callee, assert the return address the jsr pushed, step
// out. The return address IS the proof: it is the instruction after
// that particular jsr and no other.
fn through(m, callee, ret_exp, what) {
    m.run_until(0, [callee], 8);
    let ret = step_over(m);
    if ret != ret_exp {
        throw what + ": returned to $" + ret.to_hex() +
              " want $" + ret_exp.to_hex();
    }
}

stage(m);

// The first five, then the first heartbeat bump.
through(m, 0x13EE6, 0x10FD4, "10fce call 1 is 13EE6");
through(m, 0x251DE, 0x10FDA, "10fce call 2 is 251DE");
through(m, 0x189E2, 0x10FE0, "10fce call 3 is 189E2");
through(m, 0x158CC, 0x10FE6, "10fce call 4 is 158CC");
through(m, 0x1493C, 0x10FEC, "10fce call 5 is 1493C");
vectors += 5;

// $10FEC is the first addq.b, so the bump has not happened yet -
// the pc is sitting on it.
want(m.read(0, 0x4003F0), 0x10, "10fce heartbeat untouched before 10FEC");
vectors += 1;

through(m, 0x17230, 0x10FF8, "10fce call 6 is 17230");
want(m.read(0, 0x4003F0), 0x11, "10fce bumps the heartbeat at 10FEC");
vectors += 2;

through(m, 0x1912C, 0x10FFE, "10fce call 7 is 1912C");
through(m, 0x19BAA, 0x11004, "10fce call 8 is 19BAA");
through(m, 0x1844A, 0x1100A, "10fce call 9 is 1844A");
through(m, 0x12FD0, 0x11010, "10fce call 10 is 12FD0");
vectors += 4;

// $11010 is the second addq.b, again not yet taken.
want(m.read(0, 0x4003F0), 0x11, "10fce heartbeat still 11 before 11010");
vectors += 1;

through(m, 0x28624, 0x1101C, "10fce call 11 is 28624");
want(m.read(0, 0x4003F0), 0x12, "10fce bumps the heartbeat at 11010");
vectors += 2;

// $1101C is the rts, so the routine is done and the stack is back
// where staging put it.
want(m.regs(0)["A7"], 0x401280, "10fce leaves the stack balanced");
vectors += 1;

print("diff_10fce ok: " + vectors + " vectors");
