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
// IT RUNS BOTH IMAGES, and it has to. Stepping over a callee at its
// ROM address reads ATARI'S order; in build/romset-mod every one of
// the six is substituted too, so our sis_screen_blank calls the six C
// functions DIRECTLY and none of those ROM addresses is ever reached.
// A single-image version of this script therefore either compares
// Atari with Atari (the stock set) or never stops at all (the patched
// one). So the sequence is read twice, once per image, each leg
// collecting the same six subjects in the order it meets them, and
// the two lists are compared at the end. Reordering the C changes the
// patched leg's list; a misread of the ROM changes the stock leg's.
//
// ON THE PATCHED LEG THE BREAKPOINTS ARE ELF SYMBOLS, resolved out of
// build/rom3.elf, because that is where the calls go. Which symbol is
// which ROM routine is not this script's claim: src/rom3.c's shims
// say so and make audit enforces one routine to one port.
//
// ONE-SIDED FACTS. Two things here are visible on the board and
// not in the C, and src/blank.c's sis_screen_blank says so:
//
//   The single clr.l at $11440 serves $28C7E and is STILL on the
//   stack across $28CA6 - $1144E pops it only after both calls
//   return. The C passes a row argument to sis_alpha_clear and
//   nothing to sis_mob_reset, so the sharing is invisible there.
//   Asserted below at the $28CA6 break, on the stock leg only.
//
//   The frame wait is a spin on $400016 in the ROM and a
//   sis_frame_wait tick on the host. Neither side can see the
//   other's mechanism; what both agree on is that the wait comes
//   FIRST, before any clear, which the first break pins.

import "mach" as h;

const STK = 0x401280;
const TRAP = 0x400160;
const STOCK_SET = "build/romset-stock";
const SUB_SET = "build/romset-mod";
const ROM3_ELF = "build/rom3.elf";

// The six subjects in the order the ROM runs them, each with the ROM
// address the stock leg breaks at and the ROM3 symbol the patched leg
// breaks at. THE ORDER OF THIS LIST IS NOT ITSELF A CHECK: both legs
// collect what they actually meet and the comparison is between the
// two collections, so writing this list wrong makes both legs fail
// rather than agreeing with a wrong port.
const SUBJECTS = [
    #{ "name": "frame wait",       "at": 0x28DEA, "sym": "sis_frame_wait" },
    #{ "name": "palette clear",    "at": 0x121A6, "sym": "sis_palette_clear" },
    #{ "name": "playfield clear",  "at": 0x12174, "sym": "sis_tiles_clear" },
    #{ "name": "text descriptors", "at": 0x28580, "sym": "sis_text_init" },
    #{ "name": "text blank",       "at": 0x28C7E, "sym": "sis_alpha_clear" },
    #{ "name": "object reset",     "at": 0x28CA6, "sym": "sis_mob_reset" },
];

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

// ---------------- the stock leg ----------------

let m = open_lenient("marblemadness", STOCK_SET);

enter(m);

let stock_order = [];

// 1. The frame wait comes before every clear.
through(m, 0x28DEA, 0x1142E, "11428 waits a frame first");
stock_order.push("frame wait");
vectors += 1;

// 2. The palette clear.
through(m, 0x121A6, 0x11434, "11428 clears the palette second");
stock_order.push("palette clear");
vectors += 1;

// 3. The playfield clear.
through(m, 0x12174, 0x1143A, "11428 clears the playfield third");
stock_order.push("playfield clear");
vectors += 1;

// 4. The text descriptors.
through(m, 0x28580, 0x11440, "11428 brings up the descriptors fourth");
stock_order.push("text descriptors");
vectors += 1;

// 5. The text blank, with the row $11440 pushed for it. On entry
// (a7) is the return address and (a7+4) is that pushed long.
m.run_until(0, 0x28C7E, 5);
let sp = m.regs(0)["A7"];
want(h::rd32(m, sp + 4), 0, "11428 blanks the text from row 0");
want(step_over(m), 0x11448, "11428 blanks the text fifth");
stock_order.push("text blank");
vectors += 2;

// 6. The object-list reset. The pushed long has NOT been popped
// yet - $1144E does that after this call returns - so it is still
// sitting above this callee's return address.
m.run_until(0, 0x28CA6, 5);
sp = m.regs(0)["A7"];
want(h::rd32(m, sp + 4), 0,
     "11428 holds the pushed long across the list reset");
want(step_over(m), 0x1144E, "11428 resets the object list sixth");
stock_order.push("object reset");
vectors += 2;

// The tail: $1144E pops the long and $11450 returns, so the stack
// comes back four bytes above where it started - the trap address
// consumed and nothing left behind.
m.run_until(0, 0x400160, 5);
h::check_clean(m, "11428 tail");
want(m.regs(0)["A7"], 0x401284, "11428 balances the stack on return");
vectors += 2;

// ---------------- the patched leg ----------------

// Our image. Entering $11428 here lands on the entry patch, so the
// first instruction executed is the jmp into rom3_11428 and every
// call below it goes to a ROM3 symbol rather than a ROM address.
let p = open_lenient("marblemadness", SUB_SET);
p.load_elf(ROM3_ELF);

// WHICH SYMBOLS THE IMAGE ACTUALLY HAS, read before anything is
// asserted about them. A symbol that is not there would otherwise
// make run_until a no-op and the leg would collect nothing, which
// is the failure this turns into a named one.
let addrs = #{};
for sub in SUBJECTS {
    let a = ();
    try { a = p.address(0, sub.sym); } catch { a = (); }
    if a == () {
        throw "11428: build/rom3.elf has no " + sub.sym +
              ", so the patched leg cannot see the " + sub.name;
    }
    addrs[sub.sym] = a;
}
vectors += 1;

enter(p);

// IT STOPS AT WHICHEVER COMES NEXT, not at the one expected next.
// run_until takes a list, so the leg collects the calls the body
// ACTUALLY makes, in the order it makes them, and runs until the trap
// rather than for a fixed six. An EXTRA call therefore shows up as a
// seventh entry: a version of this loop that ran to each subject in
// turn passed a port with the text blank written twice, because the
// run to the object reset went straight through the second one.
// The trap is NOT in this list. h::arm_trap puts an illegal
// instruction there, and run_until over a list runs into it rather
// than stopping on it; the loop ends on the step-over that answers
// the trap instead, which is the same event read one instruction
// earlier.
let stops = [];
for sub in SUBJECTS { stops.push(addrs[sub.sym]); }

let by_addr = #{};
for sub in SUBJECTS { by_addr[`${addrs[sub.sym]}`] = sub.name; }

// Each callee is stepped over the same way: its return address is the
// long at (a7) on entry. On this leg the returns land inside
// rom3_11428 rather than at the ROM's own call sites, so what is
// asserted is that they RISE - one call after another in one body -
// rather than any particular value.
let sub_order = [];
let last_ret = 0;
let guard = 0;

loop {
    p.run_until(0, stops, 5);
    let pc = p.regs(0)["PC"];
    let name = by_addr[`${pc}`];
    if name == () {
        throw "11428 patched leg: stopped at " + pc +
              ", which is none of the six and not the trap";
    }

    // The row our side passes to the text blank, read HERE rather
    // than on a second entry. Re-entering would let the frame wait
    // run for real on the way down, and $400016 never comes back
    // under a masked sr: the spin is the wall this file's header
    // describes, and it swallowed the first version of this check.
    // The argument is the long above the return address because m68k
    // GCC passes arguments on the stack, same as the ROM's push.
    if name == "text blank" && sub_order.len() == 4 {
        want(h::rd32(p, p.regs(0)["A7"] + 4), 0,
             "11428 passes row 0 to the text blank");
        vectors += 1;
    }

    let ret = step_over(p);
    if ret <= last_ret {
        throw "11428 patched leg: the " + name +
              " returns to " + ret + ", not past " + last_ret;
    }
    last_ret = ret;
    sub_order.push(name);
    vectors += 1;

    // The body is over when a callee answers the trap address this
    // leg entered with: either the last call was a tail call, as
    // GCC makes the object reset, or the rts chain got there.
    if ret == TRAP { break; }

    guard += 1;
    if guard > 12 {
        throw "11428 patched leg: still calling after 12 steps";
    }
}

// ---------------- the two legs agree ----------------

if stock_order.len() != sub_order.len() {
    throw "11428: the stock leg saw " + stock_order.len() +
          " calls and ours saw " + sub_order.len();
}
for i in 0..stock_order.len() {
    if stock_order[i] != sub_order[i] {
        throw "11428: call " + (i + 1) + " is the " + stock_order[i] +
              " in the ROM and the " + sub_order[i] + " in ours";
    }
}
vectors += 1;

print("diff_11428 ok: " + vectors + " vectors - the six calls in " +
      "order on both images, the pushed long shared across the last " +
      "two on the board, the row argument, and a balanced stack");
