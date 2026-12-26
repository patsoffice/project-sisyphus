// diff_19976.rhai - ROM-vs-C differential for the $19976 heading
// step, ported as sis_mini_step. Stages a scratch record, calls the
// entry for every heading and both kinds, and asserts all four longs
// it writes. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_19976.rhai \
//     --machine marblemadness <roms>
//
// The entry reads the facing byte at +$26, sign-extends it, doubles
// it and indexes two word tables: $244B6 for the x step and $244D6
// for the y. Each word is sign-extended to a long and shifted left 8.
//
// THE POSITION AND THE VELOCITY DISAGREE ON PURPOSE, and that is the
// whole reason this file has more than one vector per heading. The
// full step is added to pos_x and pos_y at $199AE and $199B4, BEFORE
// the kind is tested; only the copy that lands in vel_x and vel_y is
// quartered, and only for kind 7. A port that quarters once and uses
// the result for both moves a kind 7 creature at a quarter speed and
// still passes any vector that reads velocity alone.
//
// The tables are read live rather than copied here, so these
// expectations come from whatever the ROM holds.

import "mach" as h;


// A long as the board holds it, signed.
fn s32(v) {
    if v >= 0x80000000 { v - 0x100000000 } else { v }
}

// One table word, sign-extended and shifted left 8: the step the
// routine builds before it decides what to do with it.
fn step(m, tab, facing) {
    let w = h::rd16(m, tab + facing * 2);
    let s = if w >= 0x8000 { w - 0x10000 } else { w };
    s * 0x100
}

// Clear the scratch record, then set the facing, the kind and a
// starting position.
fn stage(m, facing, kind, px, py) {
    for i in 0..0x28 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x26, facing);
    h::poke8(m, 0x400900 + 0x25, kind);
    h::poke32(m, 0x400900 + 0x0C, px);
    h::poke32(m, 0x400900 + 0x10, py);
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// One call, with every long it writes checked.
fn one(m, label, facing, kind, px, py) {
    let dx = step(m, 0x244B6, facing);
    let dy = step(m, 0x244D6, facing);

    stage(m, facing, kind, px, py);
    h::plant(m, 0x401280, 0x19976, label, 30, [0x400900]);

    // $199AE and $199B4: the FULL step, whatever the kind.
    want(s32(h::rd32(m, 0x400900 + 0x0C)), px + dx, label + " pos_x");
    want(s32(h::rd32(m, 0x400900 + 0x10)), py + dy, label + " pos_y");

    // $199C0 to $199CE: quartered for kind 7 and not otherwise. The
    // shift is arithmetic, which a negative heading is what tests.
    let vx = if kind == 7 { dx / 4 } else { dx };
    let vy = if kind == 7 { dy / 4 } else { dy };
    want(s32(h::rd32(m, 0x400900 + 0x00)), vx, label + " vel_x");
    want(s32(h::rd32(m, 0x400900 + 0x04)), vy, label + " vel_y");

    // The facing is read and never written.
    want(m.read(0, 0x400900 + 0x26), facing, label + " facing kept");
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $19976 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps
// it true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

let vectors = 0;

// S0: every heading at kind 8, where the step is not quartered and
// velocity and position move by the same amount. Eight of the
// sixteen have a negative component, which is what makes the
// sign-extension of the table word observable: read unsigned,
// heading 5's x becomes $FE78 rather than -392 and the position
// runs the wrong way by a long.
for f in 0..16 {
    one(m, "19976-k8-f" + f, f, 8, 0x8000, 0x9000);
    vectors += 1;
}
print("s0 ok: 16 headings, kind 8");

// S1: the same sixteen at kind 7, where the velocity is quartered
// and the position still is not. Half of these quarter a negative
// long, so a logical shift answers differently.
for f in 0..16 {
    one(m, "19976-k7-f" + f, f, 7, 0x8000, 0x9000);
    vectors += 1;
}
print("s1 ok: 16 headings, kind 7");

// S2: the kinds either side of 7, since $199B8 is a byte compare
// against 7 exactly and not a range.
one(m, "19976-k6", 1, 6, 0x8000, 0x9000);
one(m, "19976-k9", 1, 9, 0x8000, 0x9000);
vectors += 2;
print("s2 ok: 6 and 9 are not quartered");

// S3: the step ADDS to the position rather than replacing it, which
// a second call from where the first left off is what shows. Heading
// 0 is the only one whose y step is zero, so this also pins that a
// zero step leaves the axis alone rather than clearing it.
stage(m, 0, 8, 0x8000, 0x9000);
h::plant(m, 0x401280, 0x19976, "19976-twice-a", 30, [0x400900]);
h::plant(m, 0x401280, 0x19976, "19976-twice-b", 30, [0x400900]);
want(s32(h::rd32(m, 0x400900 + 0x0C)), 0x8000 + step(m, 0x244B6, 0) * 2,
     "19976-twice: pos_x advanced by two steps");
want(s32(h::rd32(m, 0x400900 + 0x10)), 0x9000,
     "19976-twice: pos_y untouched by a zero step");
vectors += 1;
print("s3 ok: the step accumulates");

// S4: a negative starting position, so the add carries across zero
// rather than staying in the positive half.
one(m, "19976-negpos", 8, 8, 0 - 0x4000, 0 - 0x5000);
vectors += 1;
print("s4 ok: a negative position");

print("diff_19976: " + vectors + " vectors ok");
