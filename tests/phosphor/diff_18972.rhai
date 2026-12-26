// diff_18972.rhai - ROM-vs-C differential for $18972, the
// isometric pack, ported as sis_enemy_project. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_18972.rhai \
//     --machine marblemadness <roms>
//
// A LEAF, AND PURE ARITHMETIC. It takes one record, scales the
// signed bytes at +4 and +5 left by three into $400690 and
// $400692, and packs a screen point into the long at +0x0C:
//
//     high word = (y<<3) - (x<<3) + $88
//     low word  = $40097E + rec[6] + $54 - (((y<<3)+(x<<3))>>1)
//
// which is the usual isometric transform, the halved sum being
// the depth. Both scaled values are left behind in those two
// cells, so each case has three observables rather than one.
//
// THE THREE THINGS A PORT GETS WRONG HERE are the sign of the
// byte scale, the arithmetic shift on the SUM, and the mask.
// J1 and J3 take the first two by making x and then both axes
// negative; J4 drives the low word negative so the final
// andi.l to $FFFF has something to cut.
//
// No boot is needed or wanted: every cell read is poked first.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared against
// Atari's rather than against itself (project-sisyphus-8mvb).
// This file predates the port and ran against the STOCK romset,
// where the entry patch is absent: as committed it compared
// Atari with Atari, and its five vectors passed for that reason.
let m = open_lenient("marblemadness", "build/romset-mod");

const REC = 0x401E00;
const G690 = 0x400690;
const G692 = 0x400692;
const H97E = 0x40097E;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn stage(m, rec, h97e, x, y, d, depth) {
    for k in 0..0x14 {
        h::poke8(m, rec + k, 0);
    }
    h::poke8(m, rec + 4, x & 0xFF);
    h::poke8(m, rec + 5, y & 0xFF);
    h::poke16(m, rec + 6, d & 0xFFFF);
    h::poke16(m, h97e, depth & 0xFFFF);
    h::poke32(m, rec + 0x0C, 0x5A5A5A5A);
}

fn call_18972(m, rec, label) {
    h::plant(m, 0x401280, 0x18972, label, 20000, [rec])
}

h::arm_trap(m);

// J0: x of 1 and y of 2 scale to 8 and $10, so the high word is
// $10 - 8 + $88 and the low word $54 - (($18)>>1).
stage(m, REC, H97E, 1, 2, 0, 0);
call_18972(m, REC, "j0");
want(h::rd16(m, G690), 8, "j0 x scales by 8");
want(h::rd16(m, G692), 0x10, "j0 y scales by 8");
want(h::rd32(m, REC + 0x0C), 0x00900048, "j0 the packed point");
vectors += 1;
print("j0 ok");

// J1: an x of -1 sign-extends to -8, which a zero extension
// would make $7F8 instead.
stage(m, REC, H97E, -1, 0, 0, 0);
call_18972(m, REC, "j1");
want(h::rd16(m, G690), 0xFFF8, "j1 x sign-extends");
want(h::rd32(m, REC + 0x0C), 0x00900058, "j1 the packed point");
vectors += 1;
print("j1 ok");

// J2: the depth word and the record's own +6 both land in the
// low word, so neither can be dropped.
stage(m, REC, H97E, 1, 2, 0x10, 0x100);
call_18972(m, REC, "j2");
want(h::rd32(m, REC + 0x0C), 0x00900158, "j2 depth and +6 both count");
vectors += 1;
print("j2 ok");

// J3: both axes negative, so the halved SUM is negative and the
// shift has to be arithmetic. A logical one would make the low
// word enormous.
stage(m, REC, H97E, -1, -1, 0, 0);
call_18972(m, REC, "j3");
want(h::rd32(m, REC + 0x0C), 0x0088005C, "j3 the sum shifts signed");
vectors += 1;
print("j3 ok");

// J4: a +6 of -$100 drives the low word under zero, so the
// final mask to $FFFF is what keeps the high word intact.
stage(m, REC, H97E, 1, 2, 0xFF00, 0);
call_18972(m, REC, "j4");
want(h::rd32(m, REC + 0x0C), 0x0090FF48, "j4 the low word is masked");
vectors += 1;
print("j4 ok");

print("diff_18972: " + vectors + " vectors ok");
