// diff_1725a.rhai - ROM-vs-C differential for $1725A, the acid
// record tick, ported as sis_acid_step. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1725a.rhai \
//     --machine marblemadness <roms>
//
// Shaped like $14966's tick and not identical to it. A dead
// record at +0x18 returns at once. Otherwise the counter at
// +0x24 bumps and is compared against the limit at +0x25, and
// on reaching it three things happen in order: the counter
// clears, a limit ABOVE 2 is clamped to 1, and the sequence
// pointer at +0x3A advances by one long. Landing on the
// $FFFFFFFF terminator reloads +0x3A from +0x3E, folds the
// velocity into the position, and runs the acid mover. The
// packer at the end runs for every live record either way.
//
// THE CLAMP IS THE ODD ONE. It rewrites the very limit the
// compare just used, so a record with a limit of 3 or more
// ticks slowly once and every frame after. J3 and J4 take it
// from both sides of 2, which is the value that stays.
//
// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and
// every vector below passes with sis_acid_step deleted.
//
// EVERYTHING IS STAGED INSIDE THE RESERVED $100. The sequence
// and its alternate head used to sit at $401F00 and $401F40,
// which is past the top of sis_work_free and inside the BIOS
// blitter's workspace. $1725A calls two ROM routines that this
// script cannot see into, so a sequence staged in scratch they
// touch would read as a port defect. All three blocks are now
// within $401E00-$401EFF, the span build/memmap_free.ld keeps
// for board scripts.
//
// No boot is needed or wanted: every cell read is poked first.

import "mach" as h;

const REC = 0x401E00;
const SEQ = 0x401E60;
const ALT = 0x401EA0;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// A live record with a sequence that does NOT terminate unless a
// case says so, and an alternate head at +0x3E to reload from.
fn stage(m, rec, seq, alt, limit, count) {
    for k in 0..0x44 {
        h::poke8(m, rec + k, 0);
    }
    h::poke8(m, rec + 0x18, 1);
    h::poke8(m, rec + 0x24, count);
    h::poke8(m, rec + 0x25, limit);
    h::poke32(m, rec + 0x3A, seq);
    h::poke32(m, rec + 0x3E, alt);
    for k in 0..8 {
        h::poke32(m, seq + k * 4, 0x1000 + k);
        h::poke32(m, alt + k * 4, 0x2000 + k);
    }
}

fn call_1725a(m, rec, label) {
    h::plant(m, 0x401280, 0x1725A, label, 200000, [rec])
}

// Plant the call and STOP at a ROM callee on the way in, leaving the
// machine there. Two of this routine's effects are only visible from
// inside: the acid mover overwrites the very cursor the reload just
// wrote, and the packer leaves no trace in the record at all. Returns
// true if `stop` was reached before the trap.
fn plant_until(m, rec, stop) {
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, rec);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1725A);
    let ok = true;
    try { m.run_until(0, [stop, 0x400160], 60); } catch { ok = false; }
    ok && m.regs(0)["PC"] == stop
}

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// J0: a dead record returns before the counter moves.
stage(m, REC, SEQ, ALT, 3, 7);
h::poke8(m, REC + 0x18, 0);
call_1725a(m, REC, "j0");
want(h::rd16(m, REC + 0x24) / 0x100, 7, "j0 a dead record does not tick");
vectors += 1;
print("j0 ok");

// J1: under the limit, so only the counter moves.
stage(m, REC, SEQ, ALT, 5, 1);
call_1725a(m, REC, "j1");
want(h::rd16(m, REC + 0x24) / 0x100, 2, "j1 the counter bumps");
want(h::rd32(m, REC + 0x3A), SEQ, "j1 the pointer stays put");
vectors += 1;
print("j1 ok");

// J2: reaching the limit clears the counter and advances the
// pointer by one long.
stage(m, REC, SEQ, ALT, 2, 1);
call_1725a(m, REC, "j2");
want(h::rd16(m, REC + 0x24) / 0x100, 0, "j2 the counter clears");
want(h::rd32(m, REC + 0x3A), SEQ + 4, "j2 the pointer advances");
vectors += 1;
print("j2 ok");

// J3: a limit above 2 is clamped to 1 on the way through, so
// the record ticks every frame from here on.
stage(m, REC, SEQ, ALT, 3, 3);
call_1725a(m, REC, "j3");
want(h::rd16(m, REC + 0x24) & 0xFF, 1, "j3 a limit over 2 clamps to 1");
vectors += 1;
print("j3 ok");

// J4: a limit of exactly 2 is NOT clamped, which J3 alone would
// not separate from a clamp at 2 and above.
stage(m, REC, SEQ, ALT, 2, 1);
call_1725a(m, REC, "j4");
want(h::rd16(m, REC + 0x24) & 0xFF, 2, "j4 a limit of 2 is kept");
vectors += 1;
print("j4 ok");

// J5: the advanced entry is the terminator, so the pointer
// reloads from +0x3E and the velocity folds into the position.
stage(m, REC, SEQ, ALT, 2, 1);
h::poke32(m, SEQ + 4, 0xFFFFFFFF);
h::poke32(m, REC, 0x10000);
h::poke32(m, REC + 0x0C, 0x40000);
call_1725a(m, REC, "j5");
// Not +0x3A: $1725A reloads it from +0x3E, but the acid mover
// it then calls advances that same cell to a ROM sequence of its
// own, so the reload is not observable from out here. The fold
// is, and only the terminator branch performs it.
want(h::rd32(m, REC + 0x0C), 0x50000, "j5 the velocity folds in");
if h::rd32(m, REC + 0x3A) == SEQ + 4 {
    throw "j5: the pointer was not reloaded at all";
}
vectors += 1;
print("j5 ok");

// J6: BOTH AXES, which J5 alone cannot see. It folds +$00 into
// +$0C and asserts only that, so a port folding +$00 into both
// axes, or swapping the pair, passed it. Here the two deltas
// differ and so do the two starting positions, and both results
// are asserted.
stage(m, REC, SEQ, ALT, 2, 1);
h::poke32(m, SEQ + 4, 0xFFFFFFFF);
h::poke32(m, REC + 0x00, 0x10000);
h::poke32(m, REC + 0x04, 0x30000);
h::poke32(m, REC + 0x0C, 0x40000);
h::poke32(m, REC + 0x10, 0x90000);
call_1725a(m, REC, "j6");
want(h::rd32(m, REC + 0x0C), 0x50000, "j6 vel_x folds into pos_x");
want(h::rd32(m, REC + 0x10), 0xC0000, "j6 vel_y folds into pos_y");
vectors += 1;
print("j6 ok");

// J7: THE COMPARES ARE SIGNED. $17274 is `bgt` and $17280 `ble`,
// so a limit of $80 is -128: it orders BELOW a counter of 0, so
// the tick advances, and it is NOT above 2, so the clamp leaves
// it alone. Read unsigned, 128 would be above the counter (no
// advance) and above 2 (clamped to 1), so this vector separates
// the two readings in both places at once.
stage(m, REC, SEQ, ALT, 0x80, 0xFF);
call_1725a(m, REC, "j7");
want(h::rd16(m, REC + 0x24) & 0xFF, 0x80,
     "j7 a limit of $80 is negative and is not clamped");
want(h::rd32(m, REC + 0x3A), SEQ + 4,
     "j7 a negative limit advances the cursor");
vectors += 1;
print("j7 ok");

// J8: THE TERMINATOR BRANCH REACHES THE MOVER. What this vector
// asserts is now the stop itself and nothing more, and the reason is
// worth the space, because it caught a legal optimization looking
// exactly like a regression.
//
// IT USED TO READ THE RELOAD FROM INSIDE. $1725A reloads the cursor
// from anim_start before calling the mover, the mover advances that
// same cell to a sequence of its own, and so by the time the call
// returns the reloaded value is gone - which is why this stopped mid
// call to read it in the one window it was visible.
//
// THAT STORE NO LONGER HAPPENS, AND THE PORT IS STILL RIGHT. Once
// $1D242 became ours, gcc could see what Atari's compiler could not:
// sis_acid_move writes rec->anim unconditionally before anything reads
// it, so the reload in sis_acid_step is a dead store, and gcc deleted
// it. The store was ALWAYS dead in the complete chain - Atari's $1D242
// overwrites the cell too - so nothing about the final state changed,
// and the chain agrees on the board at 200 probes across its four
// routines. Only the intermediate is gone, and this project compares
// state rather than instruction order.
//
// WHAT IS LEFT IS STILL FALSIFIABLE. A port that never advanced the
// cursor, or never tested for the terminator, does not take this
// branch at all and plant_until returns false. What it can no longer
// prove is that the mover stamps the cursor; diff_1d242's r0 proves
// that, by asserting the link after a complete call.
//
// IT STOPS AT OUR SYMBOL, as J9 below does. This named $1D1EC by
// address while the walker was still Atari's; sis_acid_walk is
// substituted now, so sis_acid_step calls it directly and that address
// is never reached. Both stops in this file are our own symbols now.
stage(m, REC, SEQ, ALT, 2, 1);
h::poke32(m, SEQ + 4, 0xFFFFFFFF);
if !plant_until(m, REC, m.address(0, "sis_acid_walk")) {
    throw "j8: the mover was never reached, so the terminator branch " +
        "did not run at all";
}

vectors += 1;
print("j8 ok");

// J9: THE PACKER RUNS FOR A POOL THAT DID NOT ADVANCE. The header has
// always said so and nothing checked it: moving the call inside the
// `reached the limit` arm passed all eight vectors, because the packer
// writes nothing this script stages. A limit above the counter, so the
// advance is skipped, and the stop proves the tail call still happens.
//
// IT STOPS AT OUR SYMBOL AND NOT AT $1778E. This breakpointed the ROM
// entry, which worked only while the packer was Atari's. sis_project is
// substituted now, so sis_acid_step calls it as a plain C call and that
// address is never reached; the stop would miss and this vector would
// report the packer skipped. J8 above took the same
// change when the walker was ported, which its own comment predicted.
stage(m, REC, SEQ, ALT, 5, 1);
if !plant_until(m, REC, m.address(0, "sis_project")) {
    throw "j9: the packer was skipped on a live pool that did not tick";
}
vectors += 1;
print("j9 ok");

print("diff_1725a: " + vectors + " vectors ok");
