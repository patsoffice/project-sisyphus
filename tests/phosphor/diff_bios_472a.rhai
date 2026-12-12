// diff_bios_472a.rhai - ROM-vs-C differential for the three BIOS
// services $28972 reaches through $1CC: $3F78, $3FC6 and $472A.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_bios_472a.rhai \
//     --machine marblemadness <roms>
//
// Like diff_bios_401f.rhai this pins BIOS code rather than
// cartridge code, and for the same reason: their whole effect is in
// the shared work RAM the cartridge reads back, and their ANSWERS
// gate cartridge behaviour, so the port has to model them rather
// than merely witness them.
//
// All three lean on $3F3E, which diff_bios_401f.rhai already pins.
// It answers 0 when the descriptor byte is $E0 or over and
// otherwise (byte & 3) + 1, so the staging below picks a cost by
// choosing that byte.
//
// $3F78 converts credits into units and reports a budget:
//
//   cost 0                     -> answers 24 and touches nothing
//   otherwise, while credits >= cost: move one cost's worth from
//     $401FF7 into $401FF5, then clamp $401FF5 at 25 and answer
//     ($401FF5 * 12) / cost.
//
//   The loop test is a cmp.w with BCS, so it is UNSIGNED, and the
//   clamp is a cmpi.b with BLS, so 25 itself is left alone.
//
// $3FC6 asks whether n players can start, and spends if they can.
//   n * cost of zero answers 1 without spending. Otherwise it takes
//   $3F78's budget and compares it against n * 12 with a SIGNED
//   blt; a budget that is short answers 0 and spends nothing.
//
// $472A is the service the cartridge actually calls. An argument of
// 0 is handed to $3F78 and its answer returned. Above 2 it refuses
// with 0 - $4740 is a cmp.l with BCC, unsigned. Otherwise it spends
// through $3FC6, picks mode 3 for two players and 1 for one, calls
// $43D6, and then writes through the address $43D6 answered MINUS
// FOUR: the tick count into that long, and zero into the two longs
// above it. Answers 1.

import "mach" as h;

const CTL = 0x401FFC;
const DESC = 0x401E00;
const CRED = 0x401FF7;
const SPARE = 0x401FF5;
const TICKS = 0x401FF8;
const STAMP = 0x401F82;
const FLAGS = 0x401F81;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Stage the descriptor so $3F3E answers `cost`, plus the credit
// and spare bytes. cost 1..4 comes from a byte of 0..3; cost 0
// needs a byte of $E0 or more. The check byte is the one's
// complement, which is what $3F3E demands.
fn stage(m, cost, cred, spare) {
    h::budget(m, 1);
    for j in 0..0x20 {
        h::poke8(m, 0x401E00 + j, 0);
    }
    h::poke32(m, 0x401FFC, 0x401E00);
    let v = 0xE0;
    if cost > 0 {
        v = cost - 1;
    }
    h::poke8(m, 0x401E00 + 0x0A, v);
    h::poke8(m, 0x401E00 + 0x0B, 0xFF - v);
    h::poke8(m, 0x401FF7, cred);
    h::poke8(m, 0x401FF5, spare);
    h::arm_trap(m);
}

// ---------------- $3F78 ----------------

// A cost of zero short-circuits to 24 and moves nothing.
stage(m, 0, 7, 3);
let got = h::plant(m, 0x401280, 0x3F78, "3f78 free", 30, []);
want(got, 24, "3f78 a cost of 0 answers 24");
want(m.read(0, 0x401FF7), 7, "3f78 a cost of 0 leaves the credits");
want(m.read(0, 0x401FF5), 3, "3f78 a cost of 0 leaves the spare");
vectors += 3;

// Cost 1: every credit moves across, and the budget is units * 12.
stage(m, 1, 5, 0);
got = h::plant(m, 0x401280, 0x3F78, "3f78 cost1", 30, []);
want(m.read(0, 0x401FF7), 0, "3f78 cost 1 drains the credits");
want(m.read(0, 0x401FF5), 5, "3f78 cost 1 moves them to the spare");
want(got, 60, "3f78 cost 1 budget is 5 * 12");
vectors += 3;

// Cost 2 with 5 credits: two whole costs move, one credit is left
// behind because the loop test is >= and 1 is short.
stage(m, 2, 5, 0);
got = h::plant(m, 0x401280, 0x3F78, "3f78 cost2", 30, []);
want(m.read(0, 0x401FF7), 1, "3f78 cost 2 leaves the odd credit");
want(m.read(0, 0x401FF5), 4, "3f78 cost 2 moved four");
want(got, 24, "3f78 cost 2 budget is 4 * 12 / 2");
vectors += 3;

// The spare clamps at 25, and 25 itself is not clamped away.
stage(m, 1, 30, 0);
got = h::plant(m, 0x401280, 0x3F78, "3f78 clamp", 30, []);
want(m.read(0, 0x401FF5), 25, "3f78 clamps the spare at 25");
want(got, 300, "3f78 the clamped spare sets the budget");
vectors += 2;

stage(m, 1, 25, 0);
got = h::plant(m, 0x401280, 0x3F78, "3f78 clamp edge", 30, []);
want(m.read(0, 0x401FF5), 25, "3f78 leaves exactly 25 alone");
vectors += 1;

// No credits at all: nothing moves and the budget is zero.
stage(m, 1, 0, 0);
got = h::plant(m, 0x401280, 0x3F78, "3f78 broke", 30, []);
want(got, 0, "3f78 no credits is a budget of 0");
vectors += 1;

// ---------------- $3FC6 ----------------

// n of zero makes n * cost zero, which answers 1 without spending.
stage(m, 1, 4, 0);
got = h::plant(m, 0x401280, 0x3FC6, "3fc6 zero", 30, [0]);
want(got, 1, "3fc6 n of 0 answers 1");
want(m.read(0, 0x401FF7), 4, "3fc6 n of 0 spends nothing");
vectors += 2;

// One player with one credit at cost 1: affordable, and the spare
// comes back down by n * cost.
stage(m, 1, 1, 0);
got = h::plant(m, 0x401280, 0x3FC6, "3fc6 one", 30, [1]);
want(got, 1, "3fc6 one player with one credit answers 1");
want(m.read(0, 0x401FF5), 0, "3fc6 and spends the spare back down");
vectors += 2;

// Two players on one credit is short: answers 0 and spends
// nothing further, though $3F78 has already moved the credit.
stage(m, 1, 1, 0);
got = h::plant(m, 0x401280, 0x3FC6, "3fc6 short", 30, [2]);
want(got, 0, "3fc6 two players on one credit answers 0");
want(m.read(0, 0x401FF5), 1, "3fc6 a refusal leaves the spare up");
vectors += 2;

// Two players with two credits is affordable.
stage(m, 1, 2, 0);
got = h::plant(m, 0x401280, 0x3FC6, "3fc6 two", 30, [2]);
want(got, 1, "3fc6 two players with two credits answers 1");
want(m.read(0, 0x401FF5), 0, "3fc6 and spends both");
vectors += 2;

// ---------------- $472A ----------------

// Above two players it refuses outright.
stage(m, 1, 9, 0);
got = h::plant(m, 0x401280, 0x472A, "472a three", 30, [3]);
want(got, 0, "472a refuses three players");
vectors += 1;

// An argument of zero is handed to $3F78 and its answer returned.
stage(m, 1, 5, 0);
got = h::plant(m, 0x401280, 0x472A, "472a zero", 30, [0]);
want(got, 60, "472a an argument of 0 answers 3F78's budget");
vectors += 1;

// One player: affordable, and the three longs are written through
// the address $43D6 answered MINUS four.
stage(m, 1, 4, 0);
h::poke32(m, 0x401FF8, 0x11223344);
h::poke32(m, 0x401F82, 0);
h::poke8(m, 0x401F81, 0);
got = h::plant(m, 0x401280, 0x472A, "472a one", 30, [1]);
want(got, 1, "472a one player answers 1");
want(h::rd32(m, 0x401F82), 0x11223344, "472a writes the ticks at stamp");
want(h::rd32(m, 0x401F86), 0, "472a zeroes the long above it");
want(h::rd32(m, 0x401F8A), 0, "472a zeroes the one above that");
vectors += 4;

// Two players reaches the same writes by the other mode.
stage(m, 1, 4, 0);
h::poke32(m, 0x401FF8, 0x55667788);
h::poke32(m, 0x401F82, 0);
got = h::plant(m, 0x401280, 0x472A, "472a two", 30, [2]);
want(got, 1, "472a two players answers 1");
want(h::rd32(m, 0x401F82), 0x55667788, "472a two players writes the ticks");
vectors += 2;

// Unaffordable: $3FC6 refuses and $472A passes that on without
// touching the accounting longs.
stage(m, 4, 1, 0);
h::poke32(m, 0x401F82, 0x99999999);
got = h::plant(m, 0x401280, 0x472A, "472a broke", 30, [2]);
want(got, 0, "472a passes on a refusal");
want(h::rd32(m, 0x401F82), 0x99999999, "472a a refusal writes nothing");
vectors += 2;

print("diff_bios_472a ok: " + vectors + " vectors");
