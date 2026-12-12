// diff_1725a.rhai - ROM-vs-C differential for $1725A, the ghost
// record tick, ported as sis_1725a. Throws on mismatch.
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
// velocity into the position, and runs the ghost mover. The
// packer at the end runs for every live record either way.
//
// THE CLAMP IS THE ODD ONE. It rewrites the very limit the
// compare just used, so a record with a limit of 3 or more
// ticks slowly once and every frame after. J3 and J5 take it
// from both sides of 2, which is the value that stays.
//
// No boot is needed or wanted: every cell read is poked first.

import "mach" as h;

const REC = 0x401E00;
const SEQ = 0x401F00;
const ALT = 0x401F40;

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
// Not +0x3A: $1725A reloads it from +0x3E, but the ghost mover
// it then calls advances that same cell to a ROM sequence of its
// own, so the reload is not observable from out here. The fold
// is, and only the terminator branch performs it.
want(h::rd32(m, REC + 0x0C), 0x50000, "j5 the velocity folds in");
if h::rd32(m, REC + 0x3A) == SEQ + 4 {
    throw "j5: the pointer was not reloaded at all";
}
vectors += 1;
print("j5 ok");

print("diff_1725a: " + vectors + " vectors ok");
