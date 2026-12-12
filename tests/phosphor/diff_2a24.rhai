// diff_2a24.rhai - board differential for BIOS $2A24, the blit-and-
// register entry the cartridge reaches as $100.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_2a24.rhai \
//     --machine marblemadness <roms>
//
// $11654 calls this six times, three per flavour, and it is the one
// BIOS entry in that routine that src/bios.h did not already cover.
//
// IT IS HALF STAGED AND HALF MODELLED, which is why both halves are
// pinned here. $2A24 does two things:
//
//   $2A3C  calls $2572, the word blitter -> STAGED. It renders out
//          of BIOS font tables into video RAM, which no port can
//          reproduce or read back, so bios_register records the
//          request and the board's BIOS performs it. This script
//          asserts the ARGUMENTS of that call, never video words.
//   $2A46+ registers the descriptor in the four BIOS slots ->
//          MODELLED. Those slots are the same table $2678
//          (bios_dereg) scans and $31D0 (bios_vinit) blanks, both
//          already modelled and both reachable from the cartridge,
//          so the cartridge DOES read this back and the port has to
//          reproduce it.
//
// THE SLOT LAYOUT, four entries each, index i:
//
//   $401F04 + i*4  the descriptor long
//   $401F1C + i    the taken flag, set to 2 (and the byte the
//                  search tests, so a non-zero byte means busy)
//   $401F14 + i*2  the destination word
//   $401F20 + i*2  the attribute word
//   $401F30 + i    a second flag, set to 1
//   $401F28 + i*2  a word, cleared
//
// THREE FACTS THE DISASSEMBLY SHOWS AND THE DECOMPILE DOES NOT.
// All three are pinned below.
//
//   1. THE BLIT COMES FIRST, unconditionally. $2A3C runs before the
//      slot search at $2A46, so a full table still blits and only
//      then answers 0. A port that checked for a free slot before
//      staging would be wrong.
//   2. ARGUMENTS 2 AND 3 ARE READ AS WORDS. Three longs are pushed,
//      but $2A2C reads $16(A7) and $2A30 reads $1A(A7) - the LOW
//      WORDS of the second and third longs. The high halves are
//      discarded, so $11654's `$3000 - shift` arrives as a word.
//   3. THE BLIT'S SECOND ARGUMENT IS SIGN-EXTENDED, the slot's is
//      not. $2A34 does ext.l on that word before pushing it for
//      $2572, while $2A88 stores the word itself. A destination
//      with bit 15 set therefore reaches $2572 as a negative long
//      and the slot as a bare word. Vector 5 pins exactly this.
//
// HOW IT RUNS. The staged half is observed by breaking AT $2572 and
// reading its arguments off the stack, then returning from it by
// hand so the modelled half can be asserted in the same run. Both
// techniques are established: diff_1ad54.rhai and diff_288f8.rhai
// read arguments at a break, and diff_11428.rhai steps over. The
// port stages this call rather than performing it, so not running
// $2572 is the port's contract rather than a convenience - and it
// also keeps an unbooted machine out of $2572's BIOS mode word and
// font tables.

import "mach" as h;

const STK = 0x401280;
const TRAP = 0x400160;

const TAB = 0x401F04;
const FLAGS = 0x401F1C;
const DEST = 0x401F14;
const ATTR = 0x401F20;
const ZERO = 0x401F28;
const LIVE = 0x401F30;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Clear all four slots and enter $2A24 with the three longs in
// place. Nothing else needs staging: $2A24 reads only the slots,
// and $2572 never runs.
fn enter(m, desc, dst, attr) {
    h::budget(m, 1);
    for j in 0..0x40 {
        h::poke8(m, 0x401F04 + j, 0);
    }
    h::arm_trap(m);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401280 + 4, desc);
    h::poke32(m, 0x401280 + 8, dst);
    h::poke32(m, 0x401280 + 12, attr);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x2A24);
}

// Return from the callee we are stopped at the entry of; the long
// at (a7) is the address its jsr pushed.
fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

// Break at the staged blit, check what it was asked for, and step
// back out. Answers nothing; throws on a mismatch.
fn blit_is(m, desc, arg, what) {
    m.run_until(0, 0x2572, 5);
    let sp = m.regs(0)["A7"];
    if h::rd32(m, sp + 4) != desc {
        throw what + ": blit descriptor is " + h::rd32(m, sp + 4) +
            " want " + desc;
    }
    if h::rd32(m, sp + 8) != arg {
        throw what + ": blit argument is " + h::rd32(m, sp + 8) +
            " want " + arg;
    }
    let ret = step_over(m);
    if ret != 0x2A42 {
        throw what + ": blit returns to " + ret + " want 2A42";
    }
}

// Finish the call and answer D0.
fn finish(m, label) {
    m.run_until(0, 0x400160, 5);
    h::check_clean(m, label);
    m.regs(0)["D0"]
}

// ---------------- 1: an empty table takes slot 0 ----------------

enter(m, 0x00401E00, 0x1800, 0x001E);
blit_is(m, 0x00401E00, 0x1800, "2a24 empty");
let got = finish(m, "2a24 empty");
want(got, 1, "2a24 answers 1 when a slot was free");
want(h::rd32(m, TAB), 0x00401E00, "2a24 slot 0 holds the descriptor");
want(m.read(0, FLAGS), 2, "2a24 slot 0 taken flag is 2");
want(h::rd16(m, DEST), 0x1800, "2a24 slot 0 holds the destination");
want(h::rd16(m, ATTR), 0x001E, "2a24 slot 0 holds the attribute");
want(m.read(0, LIVE), 1, "2a24 slot 0 second flag is 1");
want(h::rd16(m, ZERO), 0, "2a24 slot 0 clears its word");
vectors += 7;

// ---------------- 2: a busy slot 0 is skipped ----------------

// The search tests the flag byte for non-zero, so any value busies
// a slot - not just the 2 it writes.
enter(m, 0x00401E40, 0x3000, 0x0021);
h::poke8(m, FLAGS, 0x5A);
blit_is(m, 0x00401E40, 0x3000, "2a24 skip");
got = finish(m, "2a24 skip");
want(got, 1, "2a24 still answers 1 from slot 1");
want(m.read(0, FLAGS), 0x5A, "2a24 leaves the busy flag alone");
want(h::rd32(m, TAB), 0, "2a24 leaves the busy slot's long alone");
want(h::rd32(m, TAB + 4), 0x00401E40, "2a24 registers in slot 1");
want(m.read(0, FLAGS + 1), 2, "2a24 slot 1 taken flag is 2");
want(h::rd16(m, DEST + 2), 0x3000, "2a24 slot 1 destination");
want(h::rd16(m, ATTR + 2), 0x0021, "2a24 slot 1 attribute");
want(m.read(0, LIVE + 1), 1, "2a24 slot 1 second flag");
vectors += 8;

// ---------------- 3: the last slot ----------------

enter(m, 0x00401E80, 0x3C00, 0x001E);
h::poke8(m, FLAGS, 1);
h::poke8(m, FLAGS + 1, 1);
h::poke8(m, FLAGS + 2, 1);
blit_is(m, 0x00401E80, 0x3C00, "2a24 last");
got = finish(m, "2a24 last");
want(got, 1, "2a24 answers 1 from the fourth slot");
want(h::rd32(m, TAB + 12), 0x00401E80, "2a24 registers in slot 3");
want(m.read(0, FLAGS + 3), 2, "2a24 slot 3 taken flag");
vectors += 3;

// ---------------- 4: a full table still blits ----------------

// The blit is unconditional and comes first. A full table answers
// 0 with nothing registered, but the request was still made - the
// single most important fact for the port, which stages that
// request before it ever looks at the table.
enter(m, 0x00401EC0, 0x2000, 0x001E);
h::poke8(m, FLAGS, 1);
h::poke8(m, FLAGS + 1, 1);
h::poke8(m, FLAGS + 2, 1);
h::poke8(m, FLAGS + 3, 1);
blit_is(m, 0x00401EC0, 0x2000, "2a24 full");
got = finish(m, "2a24 full");
want(got, 0, "2a24 answers 0 when every slot is taken");
want(h::rd32(m, TAB), 0, "2a24 a full table registers nothing");
want(h::rd32(m, TAB + 4), 0, "2a24 nor in slot 1");
want(h::rd32(m, TAB + 8), 0, "2a24 nor in slot 2");
want(h::rd32(m, TAB + 12), 0, "2a24 nor in slot 3");
want(m.read(0, LIVE), 0, "2a24 a full table sets no second flag");
vectors += 6;

// ---------------- 5: words, and the sign-extension ----------------

// The second and third longs are read as their LOW WORDS, and the
// blit's copy of the second is sign-extended while the slot's is
// not. $FFFF reaches $2572 as $FFFFFFFF and the slot as $FFFF.
enter(m, 0x00401E00, 0x1234FFFF, 0xAAAA001E);
blit_is(m, 0x00401E00, 0xFFFFFFFF, "2a24 sext");
got = finish(m, "2a24 sext");
want(got, 1, "2a24 answers 1 for the sign-extension vector");
want(h::rd16(m, DEST), 0xFFFF, "2a24 stores the destination word bare");
want(h::rd16(m, ATTR), 0x001E, "2a24 takes only the attribute low word");
vectors += 3;

// A positive word with a high half that must be discarded.
enter(m, 0x00401E00, 0x99990800, 0x0000001E);
blit_is(m, 0x00401E00, 0x00000800, "2a24 trunc");
got = finish(m, "2a24 trunc");
want(got, 1, "2a24 answers 1 for the truncation vector");
want(h::rd16(m, DEST), 0x0800, "2a24 discards the destination high half");
vectors += 2;

print("diff_2a24 ok: " + vectors + " vectors");
