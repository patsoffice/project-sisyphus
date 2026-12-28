// diff_160ae.rhai - ROM-vs-C differential for the $160AE waypoint
// cursor step, ported as sis_path_step. Stages a record's path and
// path_start longs
// longs plus the indexed byte, calls the entry, then asserts the
// new +0x6E. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_160ae.rhai \
//     --machine marblemadness <roms>
//
// The entry reads the byte at (+0x6E) + 2 + idx, then rebuilds
// +0x6E as +0x72 plus that byte times six. R0 mirrors
// tests/test_slots.c's recadv vector, staged at work-RAM
// addresses.
//
// IT RUNS BOTH LEGS NOW. Before the port it took whatever --machine
// bound, which is the stock set, so all six vectors compared Atari's
// routine with a reading of Atari's routine.
//
// THE STAGING IS NOT A MARBLE RECORD and does not need to be: the
// routine reaches +$6E and +$72 and nothing else, so any 124 bytes of
// work RAM with those two longs set is the same input. The real
// record is struct sis_marble_rec, whose path and path_start these
// are.
//
// The step is where this earns its place. $160BE reads the byte,
// $160C2 and $160C4 sign-extend it to a word and then to a long,
// and $160C6 multiplies with MULU.W, an unsigned word multiply
// that only looks at the low word. So a negative byte does not
// step backwards: -1 becomes $FFFF and steps forward by
// $5FFFA. R1 and R2 pin that, and the host vector cannot,
// because it only ever stages a positive byte.

import "mach" as h;

const SLOT = 0x400900;
const REC = 0x400A00;
const BASE = 0x400200;

fn check(m, label, idx, byte, want) {
    for i in 0..0x100 {
        h::poke8(m, 0x400900 + i, 0);
    }
    for i in 0..0x40 {
        h::poke8(m, 0x400A00 + i, 0);
    }
    h::poke32(m, 0x400900 + 0x72, 0x400200);
    h::poke32(m, 0x400900 + 0x6E, 0x400A00);
    h::poke8(m, 0x400A00 + 2 + idx, byte);
    h::plant(m, 0x401280, 0x160AE, label, 30, [0x400900, idx]);
    let got = h::rd32(m, 0x400900 + 0x6E);
    if got != want {
        throw label + ": +0x6E want " + want + " got " + got;
    }
    if h::rd32(m, 0x400900 + 0x72) != 0x400200 {
        throw label + ": +0x72 disturbed";
    }
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    h::arm_trap(mm);
    mm
}

for pass in 0..2 {
let m = leg(pass == 1);

// R0: the host vector's shape. Byte 12 at index 2 steps 72.
check(m, "160ae", 2, 12, 0x400200 + 72);

// R1: a negative byte steps forward by $FFFF times six, because
// the multiply is unsigned and word wide.
check(m, "160ae-neg", 2, 0xFF, 0x400200 + 0x5FFFA);

// R2: the sign bit boundary. $80 sign-extends to $FF80, so the
// step is $FF80 times six.
check(m, "160ae-sign", 2, 0x80, 0x400200 + 0xFF80 * 6);

// R3: $7F is the largest byte that steps as its own value.
check(m, "160ae-max", 2, 0x7F, 0x400200 + 0x7F * 6);

// R4: a zero byte parks +0x6E on +0x72 exactly.
check(m, "160ae-zero", 2, 0, 0x400200);

// R5: the index reaches a different byte, so the two are not
// confused with each other.
check(m, "160ae-idx", 5, 3, 0x400200 + 18);

// R6: index 0, the first link byte, which is the node's third. A port
// reading the node from its own start rather than from +2 answers with
// the stop coordinate instead and this is what separates them.
check(m, "160ae-idx0", 0, 9, 0x400200 + 54);
}

print("160ae ok: 7 vectors on each of two legs");
