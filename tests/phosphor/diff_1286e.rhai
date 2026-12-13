// diff_1286e.rhai - ROM-vs-C differential for $1286E, the
// velocity quarter-turn, ported as sis_1286e. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1286e.rhai \
//     --machine marblemadness <roms>
//
// Nine instructions and no branches: the two velocity longs at
// +0 and +4 are swapped AND negated, so (vx, vy) becomes
// (-vy, -vx). That is a quarter turn, not a reflection, and the
// two are easy to confuse: a port that only swapped, or only
// negated, would pass a case where one axis is zero. J1 and J3
// are chosen so neither shortcut survives.
//
// THE EDGE IS $80000000, which NEG.L leaves alone because its
// negation does not fit. J4 pins it, since a port computing in
// anything wider would produce $FFFFFFFF80000000 truncated to
// zero or trap on the overflow.
//
// No boot is needed or wanted: every cell read is poked first.

import "mach" as h;

const SLOT = 0x401E00;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn turn(m, slot, vx, vy, label) {
    h::poke32(m, slot, vx);
    h::poke32(m, slot + 4, vy);
    h::plant(m, 0x401280, 0x1286E, label, 20000, [slot]);
}

h::arm_trap(m);

// J0: the plain case, both axes set and distinct.
turn(m, SLOT, 1, 2, "j0");
want(h::rd32(m, SLOT), 0xFFFFFFFE, "j0 +0 takes minus the old +4");
want(h::rd32(m, SLOT + 4), 0xFFFFFFFF, "j0 +4 takes minus the old +0");
vectors += 1;
print("j0 ok");

// J1: one axis zero. A port that negated without swapping would
// leave +0 at zero here instead of moving the other axis in.
turn(m, SLOT, 5, 0, "j1");
want(h::rd32(m, SLOT), 0, "j1 +0 takes the zero from +4");
want(h::rd32(m, SLOT + 4), 0xFFFFFFFB, "j1 +4 takes minus 5");
vectors += 1;
print("j1 ok");

// J2: both zero, which must stay zero rather than wrap.
turn(m, SLOT, 0, 0, "j2");
want(h::rd32(m, SLOT), 0, "j2 +0 stays zero");
want(h::rd32(m, SLOT + 4), 0, "j2 +4 stays zero");
vectors += 1;
print("j2 ok");

// J3: both negative, so a port that swapped without negating
// would return them unchanged in the other order.
turn(m, SLOT, 0xFFFFFFFD, 0xFFFFFFFC, "j3");
want(h::rd32(m, SLOT), 4, "j3 +0 takes plus 4");
want(h::rd32(m, SLOT + 4), 3, "j3 +4 takes plus 3");
vectors += 1;
print("j3 ok");

// J4: $80000000 negates to itself on a 68010.
turn(m, SLOT, 0x80000000, 1, "j4");
want(h::rd32(m, SLOT), 0xFFFFFFFF, "j4 +0 takes minus 1");
want(h::rd32(m, SLOT + 4), 0x80000000, "j4 $80000000 negates to itself");
vectors += 1;
print("j4 ok");

print("diff_1286e: " + vectors + " vectors ok");
