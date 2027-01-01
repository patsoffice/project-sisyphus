// diff_253ec.rhai - ROM-vs-C differential for the $253EC slot
// driver. Plants a call with a staged slot, then asserts the gate,
// the oscillator and the mode bound. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_253ec.rhai <roms>
//
// TWO LEGS SINCE $253EC WAS SUBSTITUTED. The stock leg plants the
// ROM's own entry; the patched leg plants sis_player_step, because
// src/spawnpoint.c reaches the port as a C call and the entry JMP at
// $253EC is executed by nothing. Every vector below runs on both.
//
// Call shape: movem.l of five registers then `moveal %sp@(24),%a2`,
// so the slot is the one long argument at sp+4. $253F4 through
// $25402 park three CALLEE ADDRESSES in registers - $1B9CC, $158AC
// and $121B8 - which is the compiler holding them across the switch
// rather than anything this half touches.
//
// THE STRUCTURAL HALF, as diff_26f3e is for its own switch. $253EC
// is a twelve-arm jump table on the slot's mode byte with one block
// in front of it; this pins the block and the bound, and the arms
// want their own vectors on top of this fixture.
//
// What it pins:
//
//   slot+$D8  the gate. Zero skips the whole oscillator and falls
//             straight to the dispatch at $2548C.
//   slot+$1A  the mode. $25416 through $2543A compare it against
//             2, 4, $A, $B and 7, and ANY of those also skips the
//             oscillator - five separate compares, not a range.
//   slot+$68  the accumulator, stepped by slot+$69 each call.
//             $25444 clamps it at 2 with a `ble`, so 2 itself is
//             under and only 3 trips; landing there forces $68 to
//             2 and flips $69 to -1. $2545A clamps at -22 with a
//             `bge`, so -22 is likewise under, and that end forces
//             $69 to 1. It is an oscillator with the direction
//             byte beside it.
//   slot+$70  bumped only when bit 0 of the accumulator is set,
//             and past 40 it becomes -1 AND clears the $D8 gate -
//             which is the only way this routine turns itself off.
//   the bound  $25492 and $2549E test the mode against 0 and 11
//             through an address register, signed, so a negative
//             mode or one above 11 returns without dispatching.
//
// The slot sits at $400800, clear of the stack at $401280 and of
// every cell the callees name.

import "mach" as h;
import "../../build/memmap" as mm;

const TRAP = 0x400160;
const STK = 0x401280;
const SLOT = 0x400800;

// The address a vector plants: the ROM's entry on the stock image,
// the port's own symbol on the patched one.
// WHICH COPY OF A FRAME LIST A LEG PARKS. Atari's leg writes the
// address in its own ROM and ours writes the C array's, so the expected
// value is the same CELL read from two different objects: the map for
// Atari's, the ELF for ours.
fn listaddr(m, ported, cell) {
    if !ported { return mm::at()[cell]; }
    m.address(0, cell)
}

fn port_sym(m, ported) {
    if ported { m.address(0, "sis_player_step") } else { 0x253EC }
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

fn clear_slot(m) {
    let i = 0;
    while i < 0x100 {
        h::poke8(m, 0x400800 + i, 0);
        i += 1;
    }
}

// One call with the slot staged, returning the four bytes this half
// touches so a vector can assert them together.
// Literals rather than the consts above: a top-level `const` is not
// visible inside a Rhai `fn`.
fn drive(m, ported, gate, mode, acc, dir, tick) {
    clear_slot(m);
    h::poke8(m, 0x400800 + 0xD8, gate);
    h::poke8(m, 0x400800 + 0x1A, mode);
    h::poke8(m, 0x400800 + 0x68, acc);
    h::poke8(m, 0x400800 + 0x69, dir);
    h::poke8(m, 0x400800 + 0x70, tick);
    h::plant(m, 0x401280, port_sym(m, ported), "253ec", 2000, [0x400800]);
    #{
        "acc": m.read(0, 0x400800 + 0x68),
        "dir": m.read(0, 0x400800 + 0x69),
        "tick": m.read(0, 0x400800 + 0x70),
        "gate": m.read(0, 0x400800 + 0xD8)
    }
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + ", want $" + exp.to_hex();
    }
}

// HOISTED ABOVE THE TWO-LEG LOOP: Rhai takes a function
// definition only at global level, and these used to sit
// between the vectors they serve.
// ---- arm 0, the one the attract chain runs through ----
//
// The twelve arms are reached through a PC-relative word table at
// $254BA: the mode doubles into an index, the word there is an offset
// from $254BA, and `jmp %pc@($254BA,%d0:w)` takes it. Decoding the
// twelve gives arm 0 at $256D2, and $2573A - one of the three calls
// to $17F66 in this routine - is inside it.
//
// Arm 0 forks. A guard chain of three tests either runs a one-shot
// TRANSITION that hands the slot to mode 8, or falls to a COMMON
// PATH of $253BC, $17F66 and $121B8 with the slot pushed to each.
// The common path is the one that reaches the attract chaser, so
// which way the guard falls is the whole question.
//
// The gate byte is staged clear throughout so the oscillator stays
// out of the way; mode 0 is not one of the five it skips.
fn arm0(m, ported, cb, m36, m58) {
    clear_slot(m);
    h::poke8(m, 0x400800 + 0x1A, 0);      // mode 0
    h::poke8(m, 0x400800 + 0xCB, cb);
    h::poke8(m, 0x400800 + 0x36, m36);
    h::poke8(m, 0x400800 + 0x58, m58);
    h::plant(m, 0x401280, port_sym(m, ported), "253ec arm0", 40000, [0x400800]);
    #{
        "mode": m.read(0, 0x400800 + 0x1A),
        "b56": m.read(0, 0x400800 + 0x56),
        "b57": m.read(0, 0x400800 + 0x57),
        "cb": m.read(0, 0x400800 + 0xCB),
        "d0": m.read(0, 0x400800 + 0xD0),
        "d1": m.read(0, 0x400800 + 0xD1),
        "cc": (m.read(0, 0x400800 + 0xCC) << 24) |
              (m.read(0, 0x400800 + 0xCD) << 16) |
              (m.read(0, 0x400800 + 0xCE) << 8) |
              m.read(0, 0x400800 + 0xCF)
    }
}

// ---- arms 1 and 5, the other two $17F66 calls ----
//
// Siblings. Both open with the same four calls - $25FC2, $253BC,
// $17F66 and $121B8, each handed the slot - then RE-READ THE MODE and
// bail unless it is still their own, because those four can change
// it. Both end with the same teardown: $15884, mode cleared, the
// +$5A long cleared, and $1C014.
//
// They differ only in the countdown between. Arm 5 decrements +$56
// and tears down when it reaches zero. Arm 1 runs two counters: +$57
// decrements if non-zero, and then +$57 against +$56 decides - at or
// above, +$56 goes UP and the arm returns; below, +$56 comes down and
// zero tears down. One counter chases the other.
fn arm15(m, ported, mode, b56, b57) {
    clear_slot(m);
    h::poke8(m, 0x400800 + 0x1A, mode);
    h::poke8(m, 0x400800 + 0x56, b56);
    h::poke8(m, 0x400800 + 0x57, b57);
    h::plant(m, 0x401280, port_sym(m, ported), "253ec arm15", 60000, [0x400800]);
    #{
        "mode": m.read(0, 0x400800 + 0x1A),
        "b56": m.read(0, 0x400800 + 0x56),
        "b57": m.read(0, 0x400800 + 0x57)
    }
}

for ported in [false, true] {
    let m = leg(ported);
    h::arm_trap(m);
    h::budget(m, 0);

    // G0: the gate clear. The oscillator is skipped whole, so the
    // accumulator keeps the value it was staged with.
    let r = drive(m, ported, 0, 0, 0x10, 1, 0);
    want(r.acc, 0x10, "g0 a clear $D8 leaves the accumulator");
    want(r.dir, 1, "g0 and the direction");

    // G1: the five modes that skip it, each its own compare in the ROM.
    for md in [2, 4, 0x0A, 0x0B, 7] {
        let s = drive(m, ported, 1, md, 0x10, 1, 0);
        want(s.acc, 0x10, "g1 mode $" + md.to_hex() + " skips the oscillator");
    }

    // G2: a mode outside that set, with the gate up, steps the
    // accumulator by the direction byte. The staged value has to be
    // INSIDE the -22..2 band: $10 is 16, which the clamp below snaps
    // straight back to 2, and reading that as "the step did not happen"
    // is the mistake this comment exists to stop.
    let a = drive(m, ported, 1, 0, 0xF6, 1, 0);
    want(a.acc, 0xF7, "g2 the accumulator steps by the direction");
    want(a.dir, 1, "g2 and the direction is unchanged mid-range");

    // G3: the high clamp. 2 is UNDER the `ble`, so stepping onto 2 is
    // left alone and only 3 trips the clamp.
    let b = drive(m, ported, 1, 0, 1, 1, 0);
    want(b.acc, 2, "g3 stepping onto 2 is under the clamp");
    want(b.dir, 1, "g3 so the direction still points up");
    let c = drive(m, ported, 1, 0, 2, 1, 0);
    want(c.acc, 2, "g3 stepping past 2 is forced back to 2");
    want(c.dir, 0xFF, "g3 and flips the direction to -1");

    // G4: the low clamp at -22, likewise inclusive.
    let d = drive(m, ported, 1, 0, 0xEB, 0xFF, 0);
    want(d.acc, 0xEA, "g4 stepping onto -22 is under the clamp");
    want(d.dir, 0xFF, "g4 so the direction still points down");
    let e = drive(m, ported, 1, 0, 0xEA, 0xFF, 0);
    want(e.acc, 0xEA, "g4 stepping past -22 is forced back");
    want(e.dir, 1, "g4 and flips the direction to 1");

    // G5: the tick, which moves only when the STEPPED accumulator is
    // odd. -10 steps to -9 and bumps it; -11 steps to -10 and does not.
    let f = drive(m, ported, 1, 0, 0xF6, 1, 5);
    want(f.tick, 6, "g5 an odd stepped accumulator bumps the tick");
    let g = drive(m, ported, 1, 0, 0xF5, 1, 5);
    want(g.tick, 5, "g5 an even one leaves it");

    // G6: past 40 the tick becomes -1 and takes the gate down with it -
    // the only way this routine turns itself off.
    let h2 = drive(m, ported, 1, 0, 0xF6, 1, 0x28);
    want(h2.tick, 0xFF, "g6 a tick past 40 is forced to -1");
    want(h2.gate, 0, "g6 and clears the $D8 gate");
    let i2 = drive(m, ported, 1, 0, 0xF6, 1, 0x27);
    want(i2.tick, 0x28, "g6 while 40 itself is under the `ble`");
    want(i2.gate, 1, "g6 and leaves the gate up");



    // A0: all three guards satisfied - the flag set, +$36 clear, and
    // +$58 at 0 - takes the transition.
    let t0 = arm0(m, ported, 1, 0, 0);
    want(t0.mode, 8, "a0 the transition hands the slot to mode 8");
    want(t0.b56, 9, "a0 and stamps +$56");
    want(t0.b57, 10, "a0 and +$57");
    want(t0.cb, 0, "a0 clearing its own flag, so it is one-shot");
    want(t0.cc, listaddr(m, ported, "sis_anim_mode8"),
         "a0 and parking the mode 8 list at +$CC");
    want(t0.d0, 0, "a0 with +$D0 cleared");
    want(t0.d1, 1, "a0 and +$D1 raised after the sound");

    // A1: +$58 of 52 and 53 are the other two the chain accepts, each
    // its own compare at $256E6 and $256F0.
    for v in [52, 53] {
        let s = arm0(m, ported, 1, 0, v);
        want(s.mode, 8, "a1 +$58 of " + v + " also transitions");
    }

    // A2: any other +$58 falls to the common path, which leaves the mode
    // alone. 51 and 54 bracket the accepted pair.
    for v in [51, 54, 1] {
        let s = arm0(m, ported, 1, 0, v);
        want(s.mode, 0, "a2 +$58 of " + v + " takes the common path");
        want(s.cb, 1, "a2 and leaves the flag up");
    }

    // A3: the other two guards, each on its own.
    let g1 = arm0(m, ported, 0, 0, 0);
    want(g1.mode, 0, "a3 a clear +$CB takes the common path");
    let g2 = arm0(m, ported, 1, 1, 0);
    want(g2.mode, 0, "a3 and so does a non-zero +$36");



    // B0: arm 5 counts +$56 down and holds the mode until it lands.
    let p = arm15(m, ported, 5, 3, 0);
    want(p.mode, 5, "b0 arm 5 keeps its mode while counting");
    want(p.b56, 2, "b0 and steps +$56 down");
    let q = arm15(m, ported, 5, 1, 0);
    want(q.mode, 0, "b0 and clears the mode when +$56 lands on zero");

    // B1: a +$56 already zero is NOT decremented - $257E4 tests before
    // stepping - so it tears down on the same call.
    let r2 = arm15(m, ported, 5, 0, 0);
    want(r2.mode, 0, "b1 arm 5 with +$56 at zero tears down at once");

    // B2: arm 1's chase. +$57 at or above +$56 sends +$56 UP, which is
    // the branch that makes this a chase rather than a countdown.
    let u = arm15(m, ported, 1, 2, 5);
    want(u.b57, 4, "b2 arm 1 steps +$57 down first");
    want(u.b56, 3, "b2 then +$57 over +$56 sends +$56 up");
    want(u.mode, 1, "b2 and the arm returns with its mode");

    // B3: below it, +$56 comes down instead, and zero tears down.
    let v2 = arm15(m, ported, 1, 4, 1);
    want(v2.b57, 0, "b3 +$57 steps down to zero");
    want(v2.b56, 3, "b3 and +$56 follows it down");
    want(v2.mode, 1, "b3 with the mode held");
    let w = arm15(m, ported, 1, 1, 0);
    want(w.mode, 0, "b3 and +$56 reaching zero clears the mode");
}

print("diff_253ec ok over both images: the $D8 gate, the five skipping modes, the " +
      "oscillator's two inclusive clamps with their direction flips, " +
      "the tick that turns the gate off past 40, arm 0's guard chain " +
      "forking between the mode-8 transition and the common path, and " +
      "arms 1 and 5 - the other two $17F66 calls - with arm 1's two " +
      "counters chasing and arm 5's one counting down");
