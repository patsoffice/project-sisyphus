// diff_11654.rhai - board differential for $11654, the loader tail
// the setup machine and the master machine both end in.
//
// BOTH LEGS, since $11654 is substituted. The stock set runs
// Atari's routine and the patched one runs sis_credits_page, and
// every vector below is asserted on each: what a break at a callee
// reads is the arguments the caller pushed, so the two images are
// compared through the same assertions rather than against each
// other.
//
// THE DELAY'S BREAKPOINT MOVES AND THE TWO BLITTERS' DO NOT.
// $28DB8 is sis_frame_hold in src/pace.c, so on the patched leg
// the paced delay is reached as C and the ROM entry is never
// executed; `delay_at` carries whichever address that leg should
// stop at. $2572 and $2A24 are the motherboard's and are never
// substituted, so their breaks stay at the BIOS entries on both.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_11654.rhai \
//     --machine marblemadness <roms>
//
// WHAT $11654 IS. Two block copies, then one of two three-copy
// flavors chosen by the word at $4003EA, then a byte at $4003EE
// saying which flavor ran. Everything it does is a call with
// computed arguments, so the arguments ARE the behaviour:
//
//   shift = ($400392 == 2) ? $2000 : 0
//   if shift == 0:  $2572($22A26, $1800)
//   $2572($22A32, $3000 - shift)
//   if $400392 == 3: return
//   flavor A, when $4003EA is -1 or >= $18:
//     $2A24($22A7A, $3800 - shift, $1E); $28DB8(10)
//     $2A24($22A86, $3000 - shift, $1E); $28DB8(10)
//     $2A24($22A92, $3C00 - shift, $1E); $4003EE = 2
//   flavor B, when $0C <= $4003EA < $18:
//     $2A24($22A56, $3800 - shift, $1E); $28DB8(10)
//     $2A24($22A62, $3000 - shift, $1E); $28DB8(10)
//     $2A24($22A6E, $3C00 - shift, $1E); $4003EE = 1
//   otherwise: neither flavor, and $4003EE is left alone.
//
// The two entries it calls are reached through plain JMP thunks -
// $142 to $2572 and $100 to $2A24 - so a break at the real entry
// sees the caller's own stack.
//
// WHY IT STEPS OVER EVERY CALLEE. project-sisyphus-fjs6's wall for
// the third time: $28DB8 paces frames through the $400016 spin, so
// a masked plant would hang in it. The same break-and-return used
// by diff_11428.rhai applies, and here it is not merely a way
// round the wall but the right shape for the test - $2572 is
// STAGED by the port and $2A24 has its own differential
// (diff_2a24.rhai), so what this routine owes is the arguments and
// the order, which is exactly what a break reads.
//
// FOUR FACTS WORTH THE VECTORS.
//
//   1. THE SHIFT SKIPS THE FIRST COPY ENTIRELY. $011680's BNE
//      means state 2 does not make the $22A26 call at all - it is
//      skipped, not shifted. Vector 2.
//   2. THE $4003EA TESTS ARE SIGNED WORD COMPARES, and -1 is
//      singled out BEFORE the range test. So -1 takes flavor A
//      while -2 takes neither: $0116BE catches -1 exactly, then
//      $0116C6's BGT sends anything below $18 - including every
//      other negative - to the flavor-B test, where $011738's BGT
//      against $0C drops it. Vectors 7 and 8.
//   3. FLAVOR B RE-TESTS $18 AND THAT TEST IS DEAD. $01173E-
//      $011742 checks `$18 <= $4003EA -> return`, but flavor B is
//      only reached when $18 > $4003EA already. It cannot fire.
//      Recorded here because a port that drops it is still right,
//      and one that keeps it is not wrong either.
//   4. THE FLAVOR BODIES NEVER POP. All five calls push and the
//      single LEA $2C(A7),A7 at $01172E clears all 44 bytes after
//      the last one, so the stack grows across the whole flavor.
//      The final vector asserts the balance on return.
//
// ONE SCHEDULING TRAP, not asserted but worth recording: $0116B6
// puts ADDQ.L #8,A7 BETWEEN the CMP.W at $0116B0 and the BEQ at
// $0116B8. That is safe only because ADDQ to an ADDRESS register
// leaves the condition codes alone. Reordering it onto a data
// register would break the state-3 branch.

import "mach" as h;

const STK = 0x401280;
const STATE = 0x400392;
const EA = 0x4003EA;
const EE = 0x4003EE;
const SENT = 0x5A;


fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Enter $11654 with the state word, the flavor word, and a
// sentinel in the byte it may or may not write.
fn enter(m, state, ea) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke16(m, 0x400392, state);
    h::poke16(m, 0x4003EA, ea);
    h::poke8(m, 0x4003EE, 0x5A);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x11654);
}

// Return from the callee we are stopped at the entry of. These
// callees do not pop their own arguments - the caller does - so
// popping only the return address is what their rts would do.
fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

// Break at the staged word blit and check what it was asked for.
fn blit_is(m, desc, arg, what) {
    m.run_until(0, 0x2572, 5);
    let sp = m.regs(0)["A7"];
    let d = h::rd32(m, sp + 4);
    let a = h::rd32(m, sp + 8);
    if d != desc {
        throw what + ": blit descriptor " + d + " want " + desc;
    }
    if a != arg {
        throw what + ": blit length " + a + " want " + arg;
    }
    step_over(m);
}

// Break at the blit-and-register entry and check all three.
fn reg_is(m, desc, dst, what) {
    m.run_until(0, 0x2A24, 5);
    let sp = m.regs(0)["A7"];
    let d = h::rd32(m, sp + 4);
    let t = h::rd32(m, sp + 8);
    let a = h::rd32(m, sp + 12);
    if d != desc {
        throw what + ": register descriptor " + d + " want " + desc;
    }
    if t != dst {
        throw what + ": register destination " + t + " want " + dst;
    }
    if a != 0x1E {
        throw what + ": register attribute " + a + " want 1E";
    }
    step_over(m);
}

// Break at the paced delay and check the frame count.
fn delay_is(m, at, n, what) {
    m.run_until(0, at, 5);
    let sp = m.regs(0)["A7"];
    let got = h::rd32(m, sp + 4);
    if got != n {
        throw what + ": delay of " + got + " want " + n;
    }
    step_over(m);
}

// Finish the call at the trap and confirm a clean board.
fn finish(m, label) {
    m.run_until(0, 0x400160, 5);
    h::check_clean(m, label);
}

// The two leading copies, which every path makes. Answers nothing.
fn lead(m, copy, shift, what) {
    if shift == 0 {
        blit_is(m, copy, 0x1800, what + " first");
    }
    blit_is(m, copy + 12, 0x3000 - shift, what + " second");
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported {
        mm.load_elf("build/rom3.elf");
    }
    mm
}

fn run_leg(m, DELAY, copy, push1, push12) {
    let vectors = 0;

    // ---------------- 1: flavor A, no shift ----------------

    enter(m, 0, 0xFFFF);
    lead(m, copy, 0, "11654 A");
    reg_is(m, push12, 0x3800, "11654 A one");
    delay_is(m, DELAY, 10, "11654 A one");
    reg_is(m, push12 + 12, 0x3000, "11654 A two");
    delay_is(m, DELAY, 10, "11654 A two");
    reg_is(m, push12 + 24, 0x3C00, "11654 A three");
    finish(m, "11654 A");
    want(m.read(0, 0x4003EE), 2, "11654 flavor A leaves 2 at 4003EE");
    want(m.regs(0)["A7"], 0x401284, "11654 balances the stack on return");
    vectors += 13;

    // ---------------- 2: state 2 skips the first copy ----------------

    // The shift does not move the first copy, it removes it: $011680
    // branches past the call entirely. Everything else drops by $2000.
    enter(m, 2, 0xFFFF);
    lead(m, copy, 0x2000, "11654 shifted");
    reg_is(m, push12, 0x1800, "11654 shifted one");
    delay_is(m, DELAY, 10, "11654 shifted one");
    reg_is(m, push12 + 12, 0x1000, "11654 shifted two");
    delay_is(m, DELAY, 10, "11654 shifted two");
    reg_is(m, push12 + 24, 0x1C00, "11654 shifted three");
    finish(m, "11654 shifted");
    want(m.read(0, 0x4003EE), 2, "11654 state 2 still takes flavor A");
    vectors += 11;

    // ---------------- 3: state 3 stops after the copies ----------------

    enter(m, 3, 0xFFFF);
    lead(m, copy, 0, "11654 state3");
    finish(m, "11654 state3");
    want(m.read(0, 0x4003EE), 0x5A, "11654 state 3 writes no flavor byte");
    vectors += 4;

    // ---------------- 4: flavor B ----------------

    enter(m, 0, 0x0C);
    lead(m, copy, 0, "11654 B");
    reg_is(m, push1, 0x3800, "11654 B one");
    delay_is(m, DELAY, 10, "11654 B one");
    reg_is(m, push1 + 12, 0x3000, "11654 B two");
    delay_is(m, DELAY, 10, "11654 B two");
    reg_is(m, push1 + 24, 0x3C00, "11654 B three");
    finish(m, "11654 B");
    want(m.read(0, 0x4003EE), 1, "11654 flavor B leaves 1 at 4003EE");
    vectors += 11;

    // $17 is the top of flavor B's range.
    enter(m, 0, 0x17);
    lead(m, copy, 0, "11654 B top");
    reg_is(m, push1, 0x3800, "11654 B top one");
    delay_is(m, DELAY, 10, "11654 B top one");
    reg_is(m, push1 + 12, 0x3000, "11654 B top two");
    delay_is(m, DELAY, 10, "11654 B top two");
    reg_is(m, push1 + 24, 0x3C00, "11654 B top three");
    finish(m, "11654 B top");
    want(m.read(0, 0x4003EE), 1, "11654 17 is still flavor B");
    vectors += 11;

    // ---------------- 5: the boundaries ----------------

    // $18 is the bottom of flavor A.
    enter(m, 0, 0x18);
    lead(m, copy, 0, "11654 A bottom");
    reg_is(m, push12, 0x3800, "11654 A bottom one");
    delay_is(m, DELAY, 10, "11654 A bottom one");
    reg_is(m, push12 + 12, 0x3000, "11654 A bottom two");
    delay_is(m, DELAY, 10, "11654 A bottom two");
    reg_is(m, push12 + 24, 0x3C00, "11654 A bottom three");
    finish(m, "11654 A bottom");
    want(m.read(0, 0x4003EE), 2, "11654 18 is flavor A");
    vectors += 11;

    // $0B is one below flavor B, so neither flavor runs. Reaching
    // the trap at all is itself the proof: a flavor body would have
    // entered $28DB8 and spun there until run_until gave up.
    enter(m, 0, 0x0B);
    lead(m, copy, 0, "11654 none");
    finish(m, "11654 none");
    want(m.read(0, 0x4003EE), 0x5A, "11654 0B takes neither flavor");
    vectors += 4;

    enter(m, 0, 0);
    lead(m, copy, 0, "11654 zero");
    finish(m, "11654 zero");
    want(m.read(0, 0x4003EE), 0x5A, "11654 zero takes neither flavor");
    vectors += 4;

    // ---------------- 6: -1 is singled out, -2 is not ----------------

    // $0116BE tests for -1 exactly and sends it to flavor A. Any
    // other negative falls to the range test, where $0C > it drops it.
    enter(m, 0, 0xFFFE);
    lead(m, copy, 0, "11654 minus2");
    finish(m, "11654 minus2");
    want(m.read(0, 0x4003EE), 0x5A, "11654 -2 takes neither flavor");
    vectors += 4;

    enter(m, 0, 0x8000);
    lead(m, copy, 0, "11654 minmax");
    finish(m, "11654 minmax");
    want(m.read(0, 0x4003EE), 0x5A,
         "11654 the most negative word takes neither flavor");
    vectors += 4;

    vectors
}

let counts = [];
for pass in 0..2 {
    let mm = leg(pass == 1);
    // On the patched leg the delay is our own symbol; on the stock one
    // it is still Atari's entry.
    let delay = if pass == 1 {
        mm.address(0, "sis_frame_hold")
    } else {
        0x28DB8
    };
    // THE DESCRIPTORS GO THE SAME WAY as the delay entry above. On the
    // patched leg the port hands the BIOS src/textdesc.c's records,
    // which hold the same fields and point at our copy of the same
    // text; `make check-desc` is what compares those fields, and this
    // only says which descriptor the leg passed. Resolved per leg
    // rather than per call so a missing symbol throws here instead of
    // quietly reading as Atari's address.
    let copy = if pass == 1 {
        mm.address(0, "sis_copyline")
    } else {
        0x00022A26
    };
    let push1 = if pass == 1 {
        mm.address(0, "sis_push1start")
    } else {
        0x00022A56
    };
    let push12 = if pass == 1 {
        mm.address(0, "sis_push12start")
    } else {
        0x00022A7A
    };
    counts.push(run_leg(mm, delay, copy, push1, push12));
}

if counts[0] != counts[1] {
    throw "the two legs asserted different numbers of vectors: " +
        counts[0] + " and " + counts[1];
}

print("diff_11654: " + counts[0] + " vectors on each of two legs");
