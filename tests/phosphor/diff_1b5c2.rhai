// diff_1b5c2.rhai - ROM-vs-C differential for the $1B5C2 wall
// bounce, ported as sis_bounce in src/heightfield.c. Stages the
// support-scan cells to fire one condition at a time, calls the
// entry, and asserts both velocity longs, both flags and both
// position longs. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1b5c2.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS build/romset-mod ITSELF rather than taking the machine
// --machine binds, which is the stock set: $1B5C2 is substituted,
// so the plant at that address reaches the entry patch and our C.
//
// SIXTEEN CONDITIONS, NOT EIGHT ARMS. Each of the eight arms fires
// on either of two compound conditions, and the second of each
// pair reads a DIFFERENT height cell from the first: bit 0's
// primary reads sis_height4 and its alternate sis_height6. Every
// vector below zeroes all twenty cells first and then sets only
// what its own condition needs, so a port that read the wrong
// height, the wrong direction code or the wrong mask bit finds a
// zero and does not fire. That is what makes sixteen fire vectors
// cover the crossings rather than needing sixteen more.
//
// THIS USED TO COVER ONE ARM. The dormant form staged the first
// condition, falsified each of its four terms in turn, and left
// the other fifteen to "test_slots.c's bounce vectors", which went
// to old-ports/ with the rest. Seven of the eight arms could have
// been written backwards and it would have passed.
//
// THE FLAGS AT $400666 AND $400668 LATCH: the entry sets them and
// never clears, so every case clears them first. The cue at the
// end is not watched here; it goes out on either flag being set
// and sis_sound_request has its own differential.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const SLOT = 0x400900;
const FLAGX = 0x400666;
const FLAGY = 0x400668;
const RESETX = 0x400684;
const RESETY = 0x400688;
const POS = 0x5A5A5A5A;
const NEG = 0xFFFF0000;
const PLUS = 0x00010000;

// Clear every cell the entry reads, then stage the reset longs the
// bounce copies over the position.
fn clear(m) {
    for i in 0..0x50 {
        h::poke8(m, 0x400660 + i, 0);
    }
    for i in 0..0x20 {
        h::poke16(m, 0x400696 + i * 2, 0);
    }
    h::poke32(m, 0x400684, 0x11112222);
    h::poke32(m, 0x400688, 0x33334444);
}

// `pokes` is a list of [address, width, value]; width 1 is a byte
// and anything else a word.
fn stage(m, pokes) {
    for pk in pokes {
        if pk[1] == 1 {
            h::poke8(m, pk[0], pk[2]);
        } else {
            h::poke16(m, pk[0], pk[2]);
        }
    }
}

fn enter(m, label, vx, vy) {
    h::poke32(m, 0x400900, vx);
    h::poke32(m, 0x400900 + 4, vy);
    h::poke32(m, 0x400900 + 0x0C, 0x5A5A5A5A);
    h::poke32(m, 0x400900 + 0x10, 0x5A5A5A5A);
    m.clear_watchpoints();
    m.watch(0xFE0000, "write");
    h::plant(m, 0x401280, 0x1B5C2, label, 60, [0x400900]);
}

// Both velocities, both flags and both positions, against what the
// condition should have done. A velocity that did not change must
// leave its flag clear and its position alone, which is the other
// half of the tail.
fn settled(m, label, vx0, vy0, want_vx, want_vy) {
    let gx = h::rd32(m, 0x400900);
    if gx != want_vx {
        throw label + ": +0 want " + want_vx + " got " + gx;
    }
    let gy = h::rd32(m, 0x400900 + 4);
    if gy != want_vy {
        throw label + ": +4 want " + want_vy + " got " + gy;
    }
    if want_vx != vx0 {
        if m.read(0, 0x400666) != 1 {
            throw label + ": the x flag was not stamped";
        }
        if h::rd32(m, 0x400900 + 0x0C) != 0x11112222 {
            throw label + ": the x reset long was not copied";
        }
    } else {
        if m.read(0, 0x400666) != 0 {
            throw label + ": the x flag was stamped with no change";
        }
        if h::rd32(m, 0x400900 + 0x0C) != 0x5A5A5A5A {
            throw label + ": the x position moved with no change";
        }
    }
    if want_vy != vy0 {
        if m.read(0, 0x400668) != 1 {
            throw label + ": the y flag was not stamped";
        }
        if h::rd32(m, 0x400900 + 0x10) != 0x33334444 {
            throw label + ": the y reset long was not copied";
        }
    } else {
        if m.read(0, 0x400668) != 0 {
            throw label + ": the y flag was stamped with no change";
        }
        if h::rd32(m, 0x400900 + 0x10) != 0x5A5A5A5A {
            throw label + ": the y position moved with no change";
        }
    }
}

h::arm_trap(m);

let vectors = 0;

// THE SIXTEEN CONDITIONS. `height` is the cell that condition's own
// height test reads, which the table repeats so each vector can be
// run a second time with it one below the threshold; `pokes` always
// sets it to 4, the lowest value that fires.
//
// A direction code of 1 or 2 is sis_support_scan's lower side and 3
// or 4 its higher one, which is why each primary stages a 1 and
// each alternate a 3. The tile pairs stage prev less current: a 1,
// a -1, or a 2 for the alternates that want only "changed".
let VEC = [
    #{ "name": "a1-dir0", "height": 0x400674,
       "pokes": [[0x40066C, 1, 1], [0x40069E, 2, 0], [0x400674, 2, 4]],
       "vx": NEG, "vy": PLUS, "want_vx": PLUS, "want_vy": PLUS },
    #{ "name": "a1-dir2", "height": 0x400678,
       "pokes": [[0x400670, 1, 3], [0x40069A, 2, 1], [0x400696, 2, 0],
                 [0x400678, 2, 4]],
       "vx": NEG, "vy": PLUS, "want_vx": PLUS, "want_vy": PLUS },
    #{ "name": "a2-dir1", "height": 0x400676,
       "pokes": [[0x40066E, 1, 1], [0x4006A0, 2, 5], [0x400676, 2, 4]],
       "vx": NEG, "vy": PLUS, "want_vx": NEG, "want_vy": NEG },
    #{ "name": "a2-dir3", "height": 0x40067A,
       "pokes": [[0x400672, 1, 3], [0x40069C, 2, 0], [0x400698, 2, 1],
                 [0x40067A, 2, 4]],
       "vx": NEG, "vy": PLUS, "want_vx": NEG, "want_vy": NEG },
    #{ "name": "a3-dir2", "height": 0x400678,
       "pokes": [[0x400670, 1, 1], [0x40069E, 2, 5], [0x400678, 2, 4]],
       "vx": PLUS, "vy": PLUS, "want_vx": NEG, "want_vy": PLUS },
    #{ "name": "a3-dir0", "height": 0x400674,
       "pokes": [[0x40066C, 1, 3], [0x40069A, 2, 0], [0x400696, 2, 1],
                 [0x400674, 2, 4]],
       "vx": PLUS, "vy": PLUS, "want_vx": NEG, "want_vy": PLUS },
    #{ "name": "a4-dir3", "height": 0x40067A,
       "pokes": [[0x400672, 1, 1], [0x4006A0, 2, 0], [0x40067A, 2, 4]],
       "vx": PLUS, "vy": NEG, "want_vx": PLUS, "want_vy": PLUS },
    #{ "name": "a4-dir1", "height": 0x400676,
       "pokes": [[0x40066E, 1, 3], [0x40069C, 2, 1], [0x400698, 2, 0],
                 [0x400676, 2, 4]],
       "vx": PLUS, "vy": NEG, "want_vx": PLUS, "want_vy": PLUS },
    #{ "name": "a5-bit0", "height": 0x40067C,
       "pokes": [[0x40066A, 1, 0x01], [0x40069E, 2, 0], [0x4006A0, 2, 5],
                 [0x40067C, 2, 4]],
       "vx": NEG, "vy": PLUS, "want_vx": PLUS, "want_vy": NEG },
    #{ "name": "a5-bit6", "height": 0x400680,
       "pokes": [[0x40066A, 1, 0x40], [0x40069A, 2, 2], [0x400696, 2, 0],
                 [0x40069C, 2, 2], [0x400698, 2, 0], [0x400680, 2, 4]],
       "vx": NEG, "vy": PLUS, "want_vx": PLUS, "want_vy": NEG },
    #{ "name": "a6-bit1", "height": 0x40067E,
       "pokes": [[0x40066A, 1, 0x02], [0x40069E, 2, 5], [0x4006A0, 2, 5],
                 [0x40067E, 2, 4]],
       "vx": PLUS, "vy": PLUS, "want_vx": NEG, "want_vy": NEG },
    #{ "name": "a6-bit7", "height": 0x400682,
       "pokes": [[0x40066A, 1, 0x80], [0x40069A, 2, 2], [0x400696, 2, 0],
                 [0x40069C, 2, 2], [0x400698, 2, 0], [0x400682, 2, 4]],
       "vx": PLUS, "vy": PLUS, "want_vx": NEG, "want_vy": NEG },
    #{ "name": "a7-bit2", "height": 0x400680,
       "pokes": [[0x40066A, 1, 0x04], [0x40069E, 2, 5], [0x4006A0, 2, 0],
                 [0x400680, 2, 4]],
       "vx": PLUS, "vy": NEG, "want_vx": NEG, "want_vy": PLUS },
    #{ "name": "a7-bit4", "height": 0x40067C,
       "pokes": [[0x40066A, 1, 0x10], [0x40069A, 2, 2], [0x400696, 2, 0],
                 [0x40069C, 2, 2], [0x400698, 2, 0], [0x40067C, 2, 4]],
       "vx": PLUS, "vy": NEG, "want_vx": NEG, "want_vy": PLUS },
    #{ "name": "a8-bit3", "height": 0x400682,
       "pokes": [[0x40066A, 1, 0x08], [0x40069E, 2, 0], [0x4006A0, 2, 0],
                 [0x400682, 2, 4]],
       "vx": NEG, "vy": NEG, "want_vx": PLUS, "want_vy": PLUS },
    #{ "name": "a8-bit5", "height": 0x40067E,
       "pokes": [[0x40066A, 1, 0x20], [0x40069A, 2, 2], [0x400696, 2, 0],
                 [0x40069C, 2, 2], [0x400698, 2, 0], [0x40067E, 2, 4]],
       "vx": NEG, "vy": NEG, "want_vx": PLUS, "want_vy": PLUS },
];

for v in VEC {
    // The condition fires at a height of exactly 4.
    clear(m);
    stage(m, v.pokes);
    enter(m, v.name, v.vx, v.vy);
    settled(m, v.name, v.vx, v.vy, v.want_vx, v.want_vy);
    vectors += 1;

    // AND NOT AT 3, which is the whole of the height test: $1B630
    // and its fifteen siblings put 4 in D0 and compare the cell
    // against it, so a port that wrote the comparison the other way
    // round fires here and nowhere else.
    clear(m);
    stage(m, v.pokes);
    h::poke16(m, v.height, 3);
    enter(m, v.name + "-h3", v.vx, v.vy);
    settled(m, v.name + "-h3", v.vx, v.vy, v.vx, v.vy);
    vectors += 1;
}

print("1b5c2 ok: " + vectors + " condition vectors");

// A SUB-CELL POSITION OF EXACTLY 4 FIRES NEITHER SIDE. Arm 1 wants
// sis_sub_x below 4 and arm 3 above it, and both are strict, so the
// value between them belongs to no arm. Each of these would fire if
// its own test were written with an equality.
clear(m);
stage(m, [[0x40066C, 1, 1], [0x40069E, 2, 4], [0x400674, 2, 4]]);
enter(m, "1b5c2-subx4-low", NEG, PLUS);
settled(m, "1b5c2-subx4-low", NEG, PLUS, NEG, PLUS);

clear(m);
stage(m, [[0x400670, 1, 1], [0x40069E, 2, 4], [0x400678, 2, 4]]);
enter(m, "1b5c2-subx4-high", PLUS, PLUS);
settled(m, "1b5c2-subx4-high", PLUS, PLUS, PLUS, PLUS);

clear(m);
stage(m, [[0x40066E, 1, 1], [0x4006A0, 2, 4], [0x400676, 2, 4]]);
enter(m, "1b5c2-suby4-high", NEG, PLUS);
settled(m, "1b5c2-suby4-high", NEG, PLUS, NEG, PLUS);

clear(m);
stage(m, [[0x400672, 1, 1], [0x4006A0, 2, 4], [0x40067A, 2, 4]]);
enter(m, "1b5c2-suby4-low", PLUS, NEG);
settled(m, "1b5c2-suby4-low", PLUS, NEG, PLUS, NEG);
vectors += 4;

// A DIRECTION CODE OF 3 OR 4 IS NOT THE LOWER SIDE, and 0 is no
// edge at all. Arm 1's primary wants 1 or 2 and nothing else, which
// $1B618's `beq` and $1B622's `bge` bound from both ends.
clear(m);
stage(m, [[0x40066C, 1, 2], [0x40069E, 2, 0], [0x400674, 2, 4]]);
enter(m, "1b5c2-dir0-2", NEG, PLUS);
settled(m, "1b5c2-dir0-2", NEG, PLUS, PLUS, PLUS);

clear(m);
stage(m, [[0x40066C, 1, 3], [0x40069E, 2, 0], [0x400674, 2, 4]]);
enter(m, "1b5c2-dir0-3", NEG, PLUS);
settled(m, "1b5c2-dir0-3", NEG, PLUS, NEG, PLUS);

clear(m);
stage(m, [[0x40066C, 1, 0], [0x40069E, 2, 0], [0x400674, 2, 4]]);
enter(m, "1b5c2-dir0-0", NEG, PLUS);
settled(m, "1b5c2-dir0-0", NEG, PLUS, NEG, PLUS);
vectors += 3;

// THE ALTERNATES' TILE TESTS. The four edge alternates want a step
// of exactly one in a named direction and the four diagonal ones
// want only that the tile changed, so a step of two fires the
// second group and not the first.
clear(m);
stage(m, [[0x400670, 1, 3], [0x40069A, 2, 2], [0x400696, 2, 0],
          [0x400678, 2, 4]]);
enter(m, "1b5c2-dx2-edge", NEG, PLUS);
settled(m, "1b5c2-dx2-edge", NEG, PLUS, NEG, PLUS);

clear(m);
stage(m, [[0x400670, 1, 3], [0x40069A, 2, 0], [0x400696, 2, 1],
          [0x400678, 2, 4]]);
enter(m, "1b5c2-dxm1-edge", NEG, PLUS);
settled(m, "1b5c2-dxm1-edge", NEG, PLUS, NEG, PLUS);

// And a diagonal alternate needs BOTH tiles to have changed: one
// axis alone leaves it alone.
clear(m);
stage(m, [[0x40066A, 1, 0x40], [0x40069A, 2, 2], [0x400696, 2, 0],
          [0x400680, 2, 4]]);
enter(m, "1b5c2-bit6-onetile", NEG, PLUS);
settled(m, "1b5c2-bit6-onetile", NEG, PLUS, NEG, PLUS);
vectors += 3;

// THE DIAGONAL PRIMARIES EXCLUDE ONE TILE STEP EACH, and the one
// each excludes is its own. Bit 0's primary stands down when the x
// tile stepped back one or the y tile stepped forward one, and
// fires at a step of two in either.
clear(m);
stage(m, [[0x40066A, 1, 0x01], [0x40069A, 2, 0], [0x400696, 2, 1],
          [0x40069E, 2, 0], [0x4006A0, 2, 5], [0x40067C, 2, 4]]);
enter(m, "1b5c2-bit0-dxm1", NEG, PLUS);
settled(m, "1b5c2-bit0-dxm1", NEG, PLUS, NEG, PLUS);

clear(m);
stage(m, [[0x40066A, 1, 0x01], [0x40069C, 2, 1], [0x400698, 2, 0],
          [0x40069E, 2, 0], [0x4006A0, 2, 5], [0x40067C, 2, 4]]);
enter(m, "1b5c2-bit0-dy1", NEG, PLUS);
settled(m, "1b5c2-bit0-dy1", NEG, PLUS, NEG, PLUS);
vectors += 2;

// A SIGN ALREADY RIGHT IS NOT A CHANGE. The arm fires, the absolute
// value answers what it was handed, and the tail then writes
// nothing at all: no flag, no position, no cue.
clear(m);
stage(m, [[0x40066C, 1, 1], [0x40069E, 2, 0], [0x400674, 2, 4]]);
enter(m, "1b5c2-already", PLUS, PLUS);
settled(m, "1b5c2-already", PLUS, PLUS, PLUS, PLUS);

// AND NOTHING STAGED FIRES NOTHING.
clear(m);
enter(m, "1b5c2-null", NEG, PLUS);
settled(m, "1b5c2-null", NEG, PLUS, NEG, PLUS);
vectors += 2;

print("1b5c2 ok: " + vectors + " vectors, each of the sixteen " +
      "conditions fired and held at its bound");
