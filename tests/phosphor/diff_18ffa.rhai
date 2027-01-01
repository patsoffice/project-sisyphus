// diff_18ffa.rhai - ROM-vs-C differential for the $18FFA
// mini spawner, ported as sis_mini_spawn. Stages the nine
// stride-$28
// records at $401890 dead with id k in +$19, the seed
// $4003A6, a -1-filled queue at $4003BC, and a zeroed
// spawn table at $4001DC, calls the entry, then asserts
// the seed step, kinds, positions, facing, velocity,
// animation, publish, and spawn slots. Throws on
// mismatch.
//
// The positions, facings, velocities, animations, and the
// final seed below are tests/models/dchain_model.py W1
// vectors for seed 0x1234 against the live $24496 grid:
// the routine is deterministic over the staged fixture,
// so the ROM must reproduce them exactly. The queue shift
// reads the live $1F0E2 box table, so only the spawn
// slots (first-free takes, queue-independent) are
// asserted exactly there; the host test pins the exact
// queue order with a controlled box table. The +$20 low
// word folds the live $40097E cell, read first and
// computed below. $18FFA takes no arguments.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_18ffa.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every record byte
// and queue byte the routine reads. The entry table stays
// live ROM.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// Stage the nine records dead with id k in +$19.
fn stage_dead(m) {
    for k in 0..9 {
        let s = 0x401890 + k * 0x28;
        for o in [0x18, 0x1A, 0x1B, 0x25] {
            h::poke8(m, s + o, 0);
        }
        h::poke8(m, s + 0x19, k);
        h::poke32(m, s + 0x0C, 0);
        h::poke32(m, s + 0x10, 0);
    }
}

// Zero the spawn table the routine plants into.
fn stage_spawn(m) {
    for o in 0..0x1B2 {
        h::poke8(m, 0x4001DC + o, 0);
    }
    for o in 0..0x1F {
        h::poke8(m, 0x4003BC + o, 0xFF);
    }
}

// Call the $18FFA entry.
fn call_18ffa(m) {
    h::plant(m, 0x401280, 0x18FFA, "18ffa", 300, []);
}

h::arm_trap(m);

// F0: a live record returns before any write or RNG step.
stage_dead(m);
stage_spawn(m);
h::poke8(m, 0x401890 + 2 * 0x28 + 0x18, 1);
h::poke8(m, 0x401890 + 2 * 0x28 + 0x25, 0x99);
h::poke32(m, 0x401890 + 0x0C, 0x00BC0000);
h::poke16(m, 0x4003A6, 0x1234);
call_18ffa(m);
if h::rd16(m, 0x4003A6) != 0x1234 {
    throw "f0: want seed untouched";
}
if m.read(0, 0x401890 + 2 * 0x28 + 0x25) != 0x99 {
    throw "f0: want kind kept";
}
if h::rd32(m, 0x401890 + 0x0C) != 0x00BC0000 {
    throw "f0: want position kept";
}
if m.read(0, 0x4001DC) != 0 {
    throw "f0: want spawn kept";
}
print("f0 ok");

// F1: the full seed from 0x1234 with id k.
stage_dead(m);
stage_spawn(m);
h::poke16(m, 0x4003A6, 0x1234);
call_18ffa(m);
if h::rd16(m, 0x4003A6) != 0xDCE4 {
    throw "f1: want stepped seed";
}
let h97e = h::rd16(m, 0x40097E);
// Per-record x, y, kind, facing, velocities, anim,
// and +$20 high word from the W1 model vectors.
let want_x = [0x02DE, 0x02EE, 0x0322, 0x02DA, 0x02E6, 0x02F2, 0x0332, 0x031A, 0x0336];
let want_y = [0x033E, 0x030E, 0x02E2, 0x02EA, 0x032A, 0x02F6, 0x02FA, 0x02FE, 0x02EE];
let want_kind = [7, 7, 7, 8, 8, 8, 9, 9, 9];
let want_face = [0x0E, 0x0F, 0x02, 0x08, 0x08, 0x08, 0x00, 0x00, 0x10];
let want_v0 = [0x0000B340, 0x0000ECC0, 0x0000B340, 0xFFFC0000, 0xFFFC0000, 0xFFFC0000, 0x00040000, 0x00040000, 0x00000000];
let want_v1 = [0xFFFF4CC0, 0xFFFF9E00, 0x0000B340, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000];
// THE NINE MINIS NAME FOUR OF OUR LISTS. These were Atari's $21F72,
// $219EA, $21D4E and $21F06; the port reads the C arrays, so a cursor
// into Atari's copy points where nothing looks, and the ELF is what
// knows where the linker put ours.
let face7 = m.address(0, "sis_mini_face7");
let face8_left = m.address(0, "sis_mini_face8_left");
let face9_right = m.address(0, "sis_mini_face9_right");
let face9_still = m.address(0, "sis_mini_face9_still");
let want_anim = [face7, face7, face7, face8_left, face8_left, face8_left,
                 face9_right, face9_right, face9_still];
let want_hi = [0x00E8, 0x00A8, 0x0048, 0x0098, 0x00CC, 0x008C, 0x0050, 0x006C, 0x0040];
for k in 0..9 {
    let s = 0x401890 + k * 0x28;
    if m.read(0, s + 0x18) != 1 {
        throw "f1: want status live";
    }
    if m.read(0, s + 0x1A) != 0 {
        throw "f1: want mode zero";
    }
    if m.read(0, s + 0x1B) != 0 {
        throw "f1: want flag zero";
    }
    if m.read(0, s + 0x25) != want_kind[k] {
        throw "f1: want kind third";
    }
    if m.read(0, s + 0x26) != want_face[k] {
        throw "f1: want facing";
    }
    if h::rd16(m, s + 0x0C) != want_x[k] {
        throw "f1: want x word";
    }
    if h::rd16(m, s + 0x10) != want_y[k] {
        throw "f1: want y word";
    }
    if h::rd32(m, s) != want_v0[k] {
        throw "f1: want vel0";
    }
    if h::rd32(m, s + 4) != want_v1[k] {
        throw "f1: want vel1";
    }
    if h::rd32(m, s + 0x14) != 0x3F6E0000 {
        throw "f1: want fixed long";
    }
    if h::rd32(m, s + 0x1C) != want_anim[k] {
        throw "f1: want anim";
    }
    let avg = (want_x[k] + want_y[k]) / 2;
    let lo = (0x3F6E + h97e + 0x54 - avg) % 0x10000;
    if h::rd32(m, s + 0x20) != want_hi[k] * 0x10000 + lo {
        throw "f1: want pack";
    }
    if m.read(0, 0x4001DC + k * 0x0E) != want_kind[k] {
        throw "f1: want spawn kind";
    }
    if m.read(0, 0x4001DC + k * 0x0E + 1) != k {
        throw "f1: want spawn id";
    }
}
if m.read(0, 0x4003BC) == 0xFF {
    throw "f1: want queue taken";
}
if h::rd16(m, 0x400690) != 0x0336 {
    throw "f1: want g690";
}
if h::rd16(m, 0x400692) != 0x02EE {
    throw "f1: want g692";
}
print("f1 ok");

// F2: A STATUS OF 2 DOES NOT BLOCK THE SPAWN. $19006 is
// `cmpi.b #1`, not `tst.b`, so only a status of exactly 1
// holds the spawner off and anything else is a free record
// to be filled in. F0 stages its blocker at 1, where the two
// readings agree, so a port testing "nonzero" passed the row:
// MEASURED, and this case is what fails it.
//
// The seed and the whole fixture are F1's, so the nine
// records must come out F1's way again, blocker and all.
stage_dead(m);
stage_spawn(m);
h::poke8(m, 0x401890 + 2 * 0x28 + 0x18, 2);
h::poke16(m, 0x4003A6, 0x1234);
call_18ffa(m);
if h::rd16(m, 0x4003A6) != 0xDCE4 {
    throw "f2: a status of 2 held the spawner off";
}
for k in 0..9 {
    let s = 0x401890 + k * 0x28;
    if m.read(0, s + 0x18) != 1 {
        throw "f2: want status live";
    }
    if m.read(0, s + 0x25) != want_kind[k] {
        throw "f2: want kind third";
    }
    if h::rd16(m, s + 0x0C) != want_x[k] {
        throw "f2: want x word";
    }
    if h::rd16(m, s + 0x10) != want_y[k] {
        throw "f2: want y word";
    }
}
print("f2 ok");

print("18ffa ok: 3 vectors");
