// diff_11428.rhai - board differential for $11428, the clear-down
// sequence the setup and master machines both call.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_11428.rhai \
//     --machine marblemadness <roms>
//
// WHAT $11428 IS, and therefore what there is to pin. Nine
// instructions, six calls, no arithmetic of its own:
//
//   $11428  jsr $28DEA      wait a frame
//   $1142E  jsr $121A6      clear the palette
//   $11434  jsr $12174      clear the playfield
//   $1143A  jsr $28580      bring up the text descriptors
//   $11440  clr.l -(SP)
//   $11442  jsr $28C7E      blank the text from the pushed row
//   $11448  jsr $28CA6      reset the object list
//   $1144E  addq.l #4,SP
//   $11450  rts
//
// Its whole contribution is the ORDER of those six calls, the zero
// long pushed for $28C7E, and the stack discipline around it. The
// callees have their own coverage; re-running them here would prove
// nothing this script is responsible for.
//
// WHY IT STEPS OVER EVERY CALLEE INSTEAD OF RUNNING THEM. This is
// project-sisyphus-fjs6's wall, hit twice in nine instructions:
//
//   $28DEA clears $400016 and spins on it until the VBLANK handler
//     sets it. Under h::plant's sr of $2700 that handler cannot
//     run, so the spin never ends.
//   $28CA6 ends in the same wait, after a display build that
//     chases tables only a booted machine has.
//
// fjs6 records the way through: break AT the callee and work off
// the stack rather than letting it run. diff_1ad54.rhai and
// diff_288f8.rhai already read arguments that way. This script
// takes the next step and RETURNS from each callee by hand - the
// return address is the long at (a7) on entry - which turns the
// sequence itself into the observable.
//
// That makes the proof exact rather than approximate. Each
// step-over answers the address the jsr pushed, so asserting those
// six values in order pins that the six calls sit at exactly
// $11428, $1142E, $11434, $1143A, $11442 and $11448, go to exactly
// those six targets, and have nothing between them. A reordered,
// extra or missing call cannot survive it.
//
// ONE-SIDED FACTS. Two things here are visible on the board and
// not in the C, and src/machine.c's sis_11428 says so:
//
//   The single clr.l at $11440 serves $28C7E and is STILL on the
//   stack across $28CA6 - $1144E pops it only after both calls
//   return. The C passes a row argument to sis_28c7e and nothing
//   to sis_28ca6, so the sharing is invisible there. Asserted
//   below at the $28CA6 break.
//
//   The frame wait is a spin on $400016 in the ROM and a
//   sis_frame_wait tick on the host. Neither side can see the
//   other's mechanism; what both agree on is that the wait comes
//   FIRST, before any clear, which the first break pins.

import "mach" as h;

const STK = 0x401280;
const TRAP = 0x400160;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Enter $11428 with a return address that lands in the trap cell,
// interrupts masked, and nothing else staged: this script never
// lets a callee run, so none of their fixtures matter.
fn enter(m) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x11428);
}

// Return from the callee we are stopped at the entry of, and
// answer the address it would have returned to. On entry the long
// at (a7) is that address, put there by the jsr.
fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

// Run to a callee's entry and step straight back out, checking
// where the jsr that reached it was.
fn through(m, callee, ret, what) {
    m.run_until(0, callee, 5);
    let got = step_over(m);
    if got != ret {
        throw what + ": returns to " + got + " want " + ret;
    }
}

// ---------------- the sequence ----------------

enter(m);

// 1. The frame wait comes before every clear.
through(m, 0x28DEA, 0x1142E, "11428 waits a frame first");
vectors += 1;

// 2. The palette clear.
through(m, 0x121A6, 0x11434, "11428 clears the palette second");
vectors += 1;

// 3. The playfield clear.
through(m, 0x12174, 0x1143A, "11428 clears the playfield third");
vectors += 1;

// 4. The text descriptors.
through(m, 0x28580, 0x11440, "11428 brings up the descriptors fourth");
vectors += 1;

// 5. The text blank, with the row $11440 pushed for it. On entry
// (a7) is the return address and (a7+4) is that pushed long.
m.run_until(0, 0x28C7E, 5);
let sp = m.regs(0)["A7"];
want(h::rd32(m, sp + 4), 0, "11428 blanks the text from row 0");
want(step_over(m), 0x11448, "11428 blanks the text fifth");
vectors += 2;

// 6. The object-list reset. The pushed long has NOT been popped
// yet - $1144E does that after this call returns - so it is still
// sitting above this callee's return address.
m.run_until(0, 0x28CA6, 5);
sp = m.regs(0)["A7"];
want(h::rd32(m, sp + 4), 0,
     "11428 holds the pushed long across the list reset");
want(step_over(m), 0x1144E, "11428 resets the object list sixth");
vectors += 2;

// The tail: $1144E pops the long and $11450 returns, so the stack
// comes back four bytes above where it started - the trap address
// consumed and nothing left behind.
m.run_until(0, 0x400160, 5);
h::check_clean(m, "11428 tail");
want(m.regs(0)["A7"], 0x401284, "11428 balances the stack on return");
vectors += 2;

print("diff_11428 ok: " + vectors + " vectors");
