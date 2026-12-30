// diff_26d8a.rhai - ROM-vs-C differential for $26D8A, the vertical
// scroll publish, ported as sis_yscroll_pub. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26d8a.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and
// every vector below passes with sis_yscroll_pub deleted.
//
// The routine advances sis_yscroll_live by a step, publishes it to
// the scroll register, and adds the same step to the y field of
// every sprite in the live bank.
//
// THREE THINGS A PORT GETS WRONG BY DEFAULT, one vector each:
//
//   the step is HALVED with `asr`, so an odd NEGATIVE speed rounds
//   toward minus infinity and not toward zero: -5 gives -3;
//
//   the sprite y is BITS 5 THROUGH 13, so the sum is masked to
//   $3FE0 and the flip bit at 15 and the low five bits are put back
//   from the original word - a y that overflows wraps inside its
//   own field and never carries into bit 14 or 15;
//
//   the walk stops at the SELF-REFERENCE, entry i whose seq is i,
//   and the entry is written BEFORE the test, so the terminator's
//   own y moves too.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

const STEP = 0x40000A;       // sis_scroll_step
const FLAG = 0x400004;       // sis_scroll_dir
const LIVE = 0x400002;       // sis_yscroll_live
const PAGE = 0x4003AE;       // sis_pageword_live
const VREG = 0x820000;       // sis_vreg_yscroll
const MOB  = 0xA02000;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Stage one bank. `ys` is the y words; the list terminates at index
// `term` by seeding seq[term] with term, every other seq being a
// value that is not its own index.
fn run(m, step, flag, live, page, ys, term) {
    h::budget(m, 0);
    h::arm_trap(m);
    h::poke8(m, 0x40000A, step);
    h::poke8(m, 0x400004, flag);
    h::poke16(m, 0x400002, live);
    h::poke16(m, 0x4003AE, page);
    let bank = 0xA02000 + ((page >> 3) & 1) * 0x200;
    // BOTH banks, not just the selected one: j6 asserts the other is
    // untouched, and a leftover from the previous vector reads
    // exactly like a routine that wrote the wrong bank.
    for b in 0..2 {
        for i in 0..64 {
            h::poke16(m, 0xA02000 + b * 0x200 + i * 2, 0);
            h::poke16(m, 0xA02000 + b * 0x200 + 0x180 + i * 2, 0xFFFF);
        }
    }
    for i in 0..ys.len() {
        h::poke16(m, bank + i * 2, ys[i]);
    }
    h::poke16(m, bank + 0x180 + term * 2, term);
    m.clear_watchpoints();
    m.watch(0x820000, "write");
    h::plant(m, 0x401280, 0x26D8A, "26d8a", 200, []);
    bank
}

// J0: the step is halved and added, and published to the register.
//
// THE REGISTER IS WRITE-ONLY on this board - reading $820000 answers
// -1 - so the publish is caught with a watchpoint and not a read. A
// port that updated the cell and never published would otherwise
// pass, which is the whole of what this vector is for.
run(m, 4, 0, 100, 0, [], 0);
want(h::rd16(m, LIVE), 102, "j0 the scroll advances by half the step");
let hits = m.hits();
if hits.len() != 1 {
    throw "j0 " + hits.len() + " writes to the scroll register, want 1";
}
want(hits[0].value, 102, "j0 and publishes what it stored");
want(hits[0].width, 2, "j0 as a word");
vectors += 3;
print("j0 ok");

// J1: a flag of $FF negates it.
run(m, 4, 0xFF, 100, 0, [], 0);
want(h::rd16(m, LIVE), 98, "j1 a flag of $FF scrolls the other way");
vectors += 1;
print("j1 ok");

// J2: THE HALVING IS ARITHMETIC. -5 as a byte is $FB; `asr.w #1`
// gives -3, where a C divide by two would give -2. The scroll shows
// the difference directly.
run(m, 0xFB, 0, 100, 0, [], 0);
want(h::rd16(m, LIVE), 97, "j2 an odd negative step rounds down");
vectors += 1;
print("j2 ok");

// J3: the sprite y moves by the same step, and ONLY bits 5..13.
// $8005 keeps its bit 15 and its low five bits.
let b3 = run(m, 4, 0, 0, 0, [0x8005], 0);
want(h::rd16(m, b3), 0x8045, "j3 the y field moves and the rest stands");
vectors += 1;
print("j3 ok");

// J4: a y at the top of its field WRAPS INSIDE IT. $3FE0 plus one
// step would carry into bit 14; the mask discards that.
let b4 = run(m, 4, 0, 0, 0, [0x3FE0], 0);
want(h::rd16(m, b4), 0x0020, "j4 the y wraps inside its own field");
vectors += 1;
print("j4 ok");

// J5: the walk stops at the self-reference, and the terminating
// entry is written before the test. Entry 1 terminates, so 0 and 1
// move and 2 does not.
let b5 = run(m, 4, 0, 0, 0, [0x0000, 0x0000, 0x0000], 1);
want(h::rd16(m, b5 + 0), 0x0040, "j5 entry 0 moves");
want(h::rd16(m, b5 + 2), 0x0040, "j5 the terminator moves too");
want(h::rd16(m, b5 + 4), 0x0000, "j5 and the walk stops there");
vectors += 3;
print("j5 ok");

// J6: bit 3 of the page word picks the bank. With it set, the
// second bank moves and the first is untouched.
let b6 = run(m, 4, 0, 0, 8, [0x0000], 0);
want(b6, 0xA02200, "j6 bit 3 selects the second bank");
want(h::rd16(m, 0xA02200), 0x0040, "j6 the second bank moves");
want(h::rd16(m, 0xA02000), 0x0000, "j6 and the first does not");
vectors += 3;
print("j6 ok");

print("diff_26d8a ok: " + vectors + " vectors");
