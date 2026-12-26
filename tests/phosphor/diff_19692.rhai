// diff_19692.rhai - ROM-vs-C differential for the $19692
// twelve-try placement search, ported as sis_retry12. Stages an
// enemy slot and the collision map, calls the entry, then asserts
// the facing index, the velocity pair and that the position was
// restored. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_19692.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of five registers, so the one argument -
// the slot pointer - is at SP+$18. No hardcoded addresses of its
// own: the two callees own them, which is why the port's
// sis_foe fields are all consumed below this level.
//
// NOT RNG-dependent. This bead was on the deferred list as one
// of the random-draw differentials; it is not. The only draws in
// this family are in $1960E.
//
// What the entry does. A facing index of $10 means already
// stopped, and returns at once. Otherwise step the position with
// $19976 and test it with $1937C. If the cell is open, restore
// the saved position and return with the facing untouched.
// Otherwise retry: restore the position, turn the facing by 1
// when the subtype at +$25 is 7 and by 4 otherwise, masked to
// four bits, step and test again. Only every fourth try actually
// turns unless the subtype is 7 - the (b & 3) gate - so a
// non-7 enemy gets three idle spins between turns and reaches
// only three new directions in its twelve tries. After twelve,
// set the facing to $10 and zero both velocity longs.
//
// The position is restored on EVERY exit path, including the
// twelve-miss one, so the probing leaves no trace in +$0C or
// +$10.
//
// How the blocked answers are obtained. Rather than modelling
// $19976 and $1937C - which have their own differentials,
// diff_19976.rhai and diff_1937c.rhai - the script stages the
// slot, calls those two directly for each candidate facing, and
// records whether that cell comes back blocked. The retry loop
// is then modelled from the board's own answers. It also
// calibrates: it throws unless the staged map gives at least one
// open and one blocked direction, so no vector can pass by
// never reaching a branch.
//
// The map window is narrow - diff_1937c.rhai measures 119 of 256
// in-grid cells open, with everything off-grid solid - so the
// slot sits in the middle of it at $308, $310.

import "mach" as h;

const SLOT = 0x400900;
const T789RECS = 0x401890;

// Clear the nine acid records so only the solid map decides,
// then stage the enemy.
fn stage(m, px, py, facing, sub) {
    h::budget(m, 4);
    for i in 0..9 {
        let rec = 0x401890 + i * 0x28;
        for j in 0..0x28 {
            h::poke8(m, rec + j, 0);
        }
    }
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    // The position longs are 16.16: $1937C reads the WORD at
    // +$0C, which is the long's high half, and $19976 adds
    // table words times $100, so a step of $40000 moves the
    // integer position by 4. px and py are integer positions.
    h::poke32(m, 0x400900 + 0x0C, (px << 16) & 0xFFFFFFFF);
    h::poke32(m, 0x400900 + 0x10, (py << 16) & 0xFFFFFFFF);
    h::poke8(m, 0x400900 + 0x26, facing);
    h::poke8(m, 0x400900 + 0x25, sub);
    h::poke32(m, 0x400900, 0x11110000);
    h::poke32(m, 0x400900 + 4, 0x22220000);
    h::arm_trap(m);
}

// Step and test one facing, exactly as the entry does, and hand
// back the velocity $19976 left as well as the verdict.
// $19976 writes +0 and +4 from the same step products it adds to
// the position, so the velocity the call ends with is the
// WINNING facing's step, not whatever was staged.
fn probe(m, px, py, facing, sub) {
    stage(m, px, py, facing, sub);
    h::plant(m, 0x401280, 0x19976, "19692-step", 6, [0x400900]);
    let hit = h::plant(m, 0x401280, 0x1937C, "19692-test", 6,
                       [0x400900]) != 0;
    [hit, h::rd32(m, 0x400900), h::rd32(m, 0x400900 + 4)]
}

fn blocked(m, px, py, facing, sub) {
    probe(m, px, py, facing, sub)[0]
}

// [facing, v0, v4]
fn model(m, px, py, facing, sub) {
    if (facing & 0xFF) == 0x10 {
        // Already stopped: the entry returns before stepping, so
        // the staged velocity survives untouched.
        return [0x10, 0x11110000, 0x22220000];
    }
    let c = if (sub & 0xFF) == 7 { 1 } else { 4 };
    let first = probe(m, px, py, facing, sub);
    if !first[0] {
        return [facing & 0xFF, first[1], first[2]];
    }
    let f = facing & 0xFF;
    let b = 0;
    loop {
        if (sub & 0xFF) == 7 || (b & 3) == 0 {
            f = (c + f) & 0xF;
            let r = probe(m, px, py, f, sub);
            if !r[0] {
                return [f, r[1], r[2]];
            }
        }
        b += 1;
        if b == 12 {
            return [0x10, 0, 0];
        }
    }
}

fn check(m, label, px, py, facing, sub) {
    let want = model(m, px, py, facing, sub);
    stage(m, px, py, facing, sub);
    h::plant(m, 0x401280, 0x19692, label, 6, [0x400900]);

    let g26 = m.read(0, 0x400900 + 0x26);
    if g26 != want[0] {
        throw label + ": +$26 want " + want[0] + " got " + g26;
    }
    if h::rd32(m, 0x400900) != want[1] ||
        h::rd32(m, 0x400900 + 4) != want[2] {
        throw label + ": velocity want " + want[1] + "/" + want[2] +
            " got " + h::rd32(m, 0x400900) + "/" +
            h::rd32(m, 0x400900 + 4);
    }
    // The position is restored on every path.
    if h::rd32(m, 0x400900 + 0x0C) != ((px << 16) & 0xFFFFFFFF) ||
        h::rd32(m, 0x400900 + 0x10) != ((py << 16) & 0xFFFFFFFF) {
        throw label + ": the position was not restored, " +
            h::rd32(m, 0x400900 + 0x0C) + "/" +
            h::rd32(m, 0x400900 + 0x10);
    }
    want
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $19692 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// The step table at $244B6 and $244D6 holds 16.16 velocities -
// plus or minus $40000, $3B000, $2CD00, $18800 and 0 - and
// $1937C reads the position's LOW WORD. So facings 4 and 12,
// whose x step is 0, and facings 0 and 8, whose step of
// plus or minus $40000 leaves the low word alone, all test the
// SAME cell the enemy is standing on. Which cells a facing
// reaches is therefore not obvious from the table, and the
// script finds a usable cell by measuring instead of deriving.
//
// Step one: sweep the in-grid band for a cell that is itself
// open, since a facing whose step leaves the low word unchanged
// tests that cell.
fn here(m, px, py) {
    for i in 0..9 {
        let rec = 0x401890 + i * 0x28;
        for j in 0..0x28 {
            h::poke8(m, rec + j, 0);
        }
    }
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke32(m, 0x400900 + 0x0C, (px << 16) & 0xFFFFFFFF);
    h::poke32(m, 0x400900 + 0x10, (py << 16) & 0xFFFFFFFF);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x1937C, "19692-here", 6, [0x400900]) != 0
}

h::budget(m, 4);
let px = -1;
let py = -1;
for cy in 0..16 {
    if px >= 0 { break; }
    for cx in 0..16 {
        let x = 0x2C8 + cx * 8;
        let y = 0x2D0 + cy * 8;
        h::budget(m, 4);
        if !here(m, x, y) {
            px = x;
            py = y;
            break;
        }
    }
}
if px < 0 {
    throw "no in-grid cell came back open, so the map is full";
}

// Step two: that cell has to give both answers across the
// sixteen facings, or the vectors below would only walk one
// branch.
let opens = 0;
let shuts = 0;
for f in 0..16 {
    if blocked(m, px, py, f, 0) { shuts += 1; } else { opens += 1; }
}
if opens == 0 || shuts == 0 {
    throw "the cell at " + px + "," + py + " gave " + opens +
        " open and " + shuts +
        " blocked directions, so a branch is unreachable";
}

// R0: a facing of $10 is already stopped and returns at once,
// with the velocity untouched.
let r = check(m, "19692-stopped", px, py, 0x10, 0);
if r[1] != 0x11110000 {
    throw "a stopped enemy lost its velocity";
}
let vectors = 1;

// R1: every facing index, for both the subtype-7 ladder and the
// coarse one. The model follows the board's own blocked answers,
// so this walks whatever mix the map gives.
let stops = 0;
let turns = 0;
for sub in [0, 7] {
    for f in 0..16 {
        let s = check(m, "19692-f" + f + "s" + sub, px, py,
                      f, sub);
        if s[0] == 0x10 { stops += 1; } else { turns += 1; }
        vectors += 1;
    }
}
if turns == 0 {
    throw "no facing found an open cell, so the success path is " +
        "unproven";
}

// R2: off the grid everything is solid, so all twelve tries miss
// and the enemy stops with both velocities zeroed. That is the
// only way to reach the twelve-miss path deterministically.
let o = check(m, "19692-offgrid", 0, 0, 0, 0);
if o[0] != 0x10 || o[1] != 0 || o[2] != 0 {
    throw "an off-grid enemy did not stop: " + o;
}
let o7 = check(m, "19692-offgrid7", 0, 0, 0, 7);
if o7[0] != 0x10 {
    throw "an off-grid subtype-7 enemy did not stop";
}
vectors += 2;

// R3: the turn step. From a BLOCKED start the entry has to
// turn, and the facing it lands on says by how much: 4 for an
// ordinary enemy and 1 for a subtype 7. The cell used above has
// most directions open on the first try, so it never turns -
// find one where facing 0 is blocked but something is open.
h::budget(m, 4);
let bx = -1;
let by = -1;
for cy in 0..16 {
    if bx >= 0 { break; }
    for cx in 0..16 {
        let x = 0x2C8 + cx * 8;
        let y = 0x2D0 + cy * 8;
        h::budget(m, 4);
        if blocked(m, x, y, 0, 0) {
            let any = false;
            for f in 1..16 {
                if !blocked(m, x, y, f, 7) { any = true; break; }
            }
            if any {
                bx = x;
                by = y;
                break;
            }
        }
    }
}
if bx < 0 {
    throw "no cell had a blocked facing 0 with an open " +
        "neighbour, so the turn step cannot be pinned";
}

// An ordinary enemy turns by 4, so whatever it lands on differs
// from the start by a multiple of 4 - or it gives up at $10.
let fine_odd = 0;
for f in 0..16 {
    let a = check(m, "19692-turn0-" + f, bx, by, f, 0);
    if a[0] != 0x10 && ((a[0] - f) & 0xF) % 4 != 0 {
        throw "the coarse ladder went from " + f + " to " + a[0] +
            ", which is not a multiple of 4 away";
    }
    let b = check(m, "19692-turn7-" + f, bx, by, f, 7);
    if b[0] != 0x10 && ((b[0] - f) & 0xF) % 4 != 0 {
        fine_odd += 1;
    }
    vectors += 2;
}
if fine_odd == 0 {
    throw "no subtype-7 vector landed off a multiple of 4, so " +
        "the step of 1 is unproven";
}

// R4: a few other cells in the window, so the answer is not tied
// to one position.
for d in [-32, -16, 16, 32] {
    check(m, "19692-at" + d, px + d, py, 0, 0);
    check(m, "19692-aty" + d, px, py + d, 0, 7);
    vectors += 2;
}

print("19692 ok: " + vectors + " vectors at the measured cell " +
      px + "," + py + " (" + opens + " open, " + shuts +
      " blocked), turn cell " + bx + "," + by + " with " +
      fine_odd + " fine turns off the coarse ladder");
