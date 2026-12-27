// diff_158cc.rhai - ROM-vs-C differential for $158CC, the marble walk,
// ported as sis_marble_walk in src/marble.c. Plants the entry and
// records WHICH RECORD the dispatcher is handed on each call, then
// asserts the sequence. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_158cc.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS build/romset-mod ITSELF rather than taking the machine
// --machine binds, which is the stock set: the plant at $158CC has to
// reach the entry patch and our C.
//
// THE ARGUMENT SEQUENCE IS THE WHOLE ROUTINE. Fourteen instructions
// carrying a base, a stride and a count, and nothing else: what it can
// get wrong is which records it visits, how many, and in what order.
// So rather than staging state and reading it back, this stops at the
// DISPATCHER'S OWN ENTRY and reads the record pointer off the stack,
// which is where the m68k ABI puts it and where the $158F6 ab_sub row
// reads it too.
//
// THE DISPATCHER IS RETURNED FROM BY HAND, not neutered with a poke:
// at its entry the return address is at 0(SP) and the argument at
// 4(SP), so lifting the PC to the former and the stack past it is an
// `rts` this script performs. That keeps the walk's own loop intact
// while costing nothing per call, and it needs no write to our own
// code.
//
// WHAT THE OTHER GATES CANNOT SAY. ab_cycles has a row for this
// routine and it reports a ratio whatever the walk visits; there is no
// ab_sub row (the records are dead until frame 2032, which that row
// records at length) and no effects row would separate this routine's
// writes from the dispatcher's, there being none of its own. The
// sequence below is therefore the only check that can fail on a
// changed base, stride, count or direction.
//
// ONE MUTATION IT CANNOT SEE, AND IT WAS TRIED. Rewriting the port's
// do-while as a while visits the same two records in the same order,
// so the sequence is identical and nothing here fires; the cost gate
// cannot see it either, the entry compare being a handful of cycles
// against the dispatcher's 20,000. The difference is the loop's SHAPE
// and the port's comment says so rather than this pretending to check
// it. Five other breaks - stopping short, running long, starting at
// the second record, reversing the order, and handing over record 0
// twice - all fail here.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const STK = 0x401280;
const DONE = 0x400160;

let SYM = m.address(0, "sis_marble_dispatch");
if SYM == () {
    throw "sis_marble_dispatch is not in the image, so this proves nothing";
}

// Plant $158CC and collect the record pointer handed to each dispatch.
fn walk(m, sym) {
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x158CC);
    let seen = [];
    let guard = 0;
    while guard < 12 {
        guard += 1;
        let r = m.run_until(0, [sym, 0x400160], 4000);
        if r == () {
            throw "158cc: the walk did not finish in 4000 cycles";
        }
        if m.pc(0) == 0x400160 {
            return seen;
        }
        let sp = m.regs(0)["A7"];
        seen.push(h::rd32(m, sp + 4));
        // The dispatcher's own `rts`, performed here so its body costs
        // nothing and writes nothing.
        m.set_reg(0, "pc", h::rd32(m, sp));
        m.set_reg(0, "a7", sp + 4);
    }
    throw "158cc: more than 11 dispatches, so the walk does not end";
}

h::arm_trap(m);

let seen = walk(m, SYM);

// sis_marbrec is $4009A4, two records on a $7C stride, which recmap.h
// carries and $158D0, $158DA and $158EA each spell out.
if seen.len() != 2 {
    throw "158cc: dispatched " + seen.len() + " times, want 2: " + seen;
}
if seen[0] != 0x4009A4 {
    throw "158cc: first record " + seen[0] + " want 4197284 ($4009A4)";
}
if seen[1] != 0x400A20 {
    throw "158cc: second record " + seen[1] + " want 4197408 ($400A20)";
}

// AND THE STACK COMES BACK. $158F0 restores D2 and D3 and $158F4
// returns, so a walk that left the stack short would have trapped at
// the plant's return address rather than reaching it; arm_trap is what
// turns that into a failure rather than a wander.
if m.regs(0)["A7"] != 0x401284 {
    throw "158cc: returned with A7 at " + m.regs(0)["A7"] + " want 4199044";
}

print("158cc ok: 2 dispatches, $4009A4 then $400A20, and the stack back");
