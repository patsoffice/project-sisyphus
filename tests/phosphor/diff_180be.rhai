// diff_180be.rhai - ROM-vs-C differential for $180BE, the
// effort pick, ported as sis_180be. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_180be.rhai \
//     --machine marblemadness <roms>
//
// A leaf: add the absolute values of each player slot's +0xC6
// and +0xC7 bytes, and copy the LARGER total's pair out to
// $4006AA and $4006A8. Larger, not smaller: the branch goes to
// slot 1 when slot 0's total is LESS, which reads the opposite
// way round at a glance.
//
// THE COMPARE IS STRICT, so a tie keeps slot 0. J2 pins that,
// because `blt` and `ble` differ only there and both look right
// everywhere else.
//
// THE DESTINATIONS ARE CROSSED: +0xC6 goes to $4006AA and +0xC7
// to $4006A8, the higher source to the higher address and the
// lower to the lower, which reads backwards from the order they
// are written in. J0 uses two distinct values so swapping them
// would show.
//
// The bytes are SIGNED and their absolute values are what is
// summed, so a slot of -100 and +100 ties with one of +100 and
// -100. J3 takes that.

// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and every
// vector below passes with sis_effort_pick deleted.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

const S0 = 0x400018;
const S1 = 0x4000FA;
const OUTA = 0x4006AA;
const OUTB = 0x4006A8;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn pick(m, s0, s1, outa, outb, a6, a7, b6, b7, label) {
    h::poke8(m, s0 + 0xC6, a6 & 0xFF);
    h::poke8(m, s0 + 0xC7, a7 & 0xFF);
    h::poke8(m, s1 + 0xC6, b6 & 0xFF);
    h::poke8(m, s1 + 0xC7, b7 & 0xFF);
    h::poke8(m, outa, 0x5A);
    h::poke8(m, outb, 0x5A);
    h::plant(m, 0x401280, 0x180BE, label, 20000, []);
    // Both destinations are at even addresses, so each is the
    // high half of its own word.
    [h::rd16(m, outa) / 0x100, h::rd16(m, outb) / 0x100]
}

h::arm_trap(m);

// J0: slot 1 has the larger total, so its pair goes out.
let r0 = pick(m, S0, S1, OUTA, OUTB, 3, 4, 40, 41, "j0");
want(r0[0], 40, "j0 +0xC6 reaches $4006AA");
want(r0[1], 41, "j0 +0xC7 reaches $4006A8");
vectors += 1;
print("j0 ok");

// J1: slot 0 has the larger total, and its two bytes differ so
// the crossing of the destinations shows.
let r1 = pick(m, S0, S1, OUTA, OUTB, 40, 41, 7, 9, "j1");
want(r1[0], 40, "j1 slot 0 wins +0xC6");
want(r1[1], 41, "j1 and +0xC7");
vectors += 1;
print("j1 ok");

// J2: a tie keeps slot 0, the compare being strict.
let r2 = pick(m, S0, S1, OUTA, OUTB, 10, 20, 20, 10, "j2");
want(r2[0], 10, "j2 a tie keeps slot 0");
want(r2[1], 20, "j2 and its second byte");
vectors += 1;
print("j2 ok");

// J3: the bytes are signed and summed by absolute value, so
// these two slots tie and slot 0 keeps it.
let r3 = pick(m, S0, S1, OUTA, OUTB, 0x9C, 0x64, 0x64, 0x9C, "j3");
want(r3[0], 0x9C, "j3 absolute values tie");
vectors += 1;
print("j3 ok");

// J4: slot 1's bytes are negative but tiny in absolute terms,
// so slot 0 keeps it. A port comparing the raw bytes would see
// slot 1 as hugely negative and pick the other way.
let r4 = pick(m, S0, S1, OUTA, OUTB, 0x50, 0x51, 0xFE, 0xFF, "j4");
want(r4[0], 0x50, "j4 absolute values decide, not raw bytes");
want(r4[1], 0x51, "j4 and its second byte");
vectors += 1;
print("j4 ok");

print("diff_180be: " + vectors + " vectors ok");
