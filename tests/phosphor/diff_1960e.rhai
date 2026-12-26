// diff_1960e.rhai - ROM-vs-C differential for the $1960E wander,
// ported as sis_jitter. Stages an enemy slot, the RNG seed and
// the collision map, calls the entry, then asserts the facing,
// the velocity pair and the restored position. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1960e.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of two registers, so the one argument -
// the slot pointer - is at SP+$0C. The RNG entry is held in A3
// as the literal $13A98 and the seed is the word at $4003A6.
//
// What the entry does. A subtype of 7 at +$25 draws once with a
// bound of 5 and turns by that draw less 2, masked to four bits.
// Any other subtype draws with a bound of 2 and sets the facing
// to the draw times 8 - plus 4 when the velocity long at +0 is
// NON-zero, so a moving enemy gets the odd diagonals and a
// stopped one the axes - then draws again with a bound of 4 and,
// on a zero with subtype 9, stops outright: facing $10 and both
// velocity longs zeroed. Either way it tails into $19692.
//
// PORT BUG THIS SCRIPT PINS, fixed in src/slots.c: THE ROM HAS
// NO MODE TEST. $1961C goes straight to the subtype compare and
// nothing in the body looks at +$1A. The port wrapped the whole
// draw-and-choose block in "if (mode == 0)", so a non-zero mode
// skipped the draws and went straight to the retry. The mode
// gate is real but it lives in the CALLER, $194BA, which only
// routes mode 0 here - so this is unreachable through the game
// and a fidelity bug rather than a live one. J1 pins it by
// running every mode byte and requiring the draws to happen.
//
// How the draws are handled without modelling the generator.
// The script stages the seed, calls $13A98 itself with the same
// bounds in the same order to learn the draws, puts the seed
// back, and then calls $1960E - which redraws the same values,
// since the generator is a pure function of the $4003A6 word.
// The bound sequence differs by subtype (one 5, or a 2 then a
// 4), so the replay has to follow the same branch the entry
// will take.
//
// How the $19692 tail is handled. By equivalence, not by
// modelling: the script re-stages the slot with the facing the
// draws chose and the velocity the stop roll left, calls $19692
// directly, and requires the post-state to match what $1960E
// left. diff_19692.rhai is what pins $19692 itself.

import "mach" as h;

const SLOT = 0x400900;
const RNG = 0x4003A6;
const T789RECS = 0x401890;

fn s8(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

// st is [mode, sub, facing, v0, px, py].
fn stage(m, st, seed) {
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
    h::poke8(m, 0x400900 + 0x1A, st[0]);
    h::poke8(m, 0x400900 + 0x25, st[1]);
    h::poke8(m, 0x400900 + 0x26, st[2]);
    h::poke32(m, 0x400900, st[3]);
    h::poke32(m, 0x400900 + 4, 0x22220000);
    h::poke32(m, 0x400900 + 0x0C, (st[4] << 16) & 0xFFFFFFFF);
    h::poke32(m, 0x400900 + 0x10, (st[5] << 16) & 0xFFFFFFFF);
    h::poke16(m, 0x4003A6, seed);
    h::arm_trap(m);
}

// Learn the draws this state will make, then put the seed back.
fn replay(m, st, seed) {
    h::poke16(m, 0x4003A6, seed);
    let out = [];
    if (st[1] & 0xFF) == 7 {
        out.push(h::plant(m, 0x401280, 0x13A98, "1960e-r5", 6, [5]));
    } else {
        out.push(h::plant(m, 0x401280, 0x13A98, "1960e-r2", 6, [2]));
        out.push(h::plant(m, 0x401280, 0x13A98, "1960e-r4", 6, [4]));
    }
    h::poke16(m, 0x4003A6, seed);
    out
}

// The facing and velocity the draws leave, before the tail:
// [facing, v0, stopped].
fn choose(m, st, seed) {
    let d = replay(m, st, seed);
    if (st[1] & 0xFF) == 7 {
        return [((st[2] + d[0] - 2) & 0xF), st[3] & 0xFFFFFFFF, false];
    }
    let f = 0;
    if (st[3] & 0xFFFFFFFF) == 0 {
        f = (d[0] * 8) & 0xFF;
    } else {
        f = (d[0] * 8 + 4) & 0xFF;
    }
    if d[1] == 0 && (st[1] & 0xFF) == 9 {
        return [0x10, 0, true];
    }
    [f, st[3] & 0xFFFFFFFF, false]
}

fn check(m, label, st, seed) {
    let want = choose(m, st, seed);

    // What $19692 does from that chosen state.
    let eq = [st[0], st[1], want[0], want[1], st[4], st[5]];
    stage(m, eq, seed);
    if want[2] {
        h::poke32(m, 0x400900 + 4, 0);
    }
    h::plant(m, 0x401280, 0x19692, label + "-tail", 6, [0x400900]);
    let via = [m.read(0, 0x400900 + 0x26), h::rd32(m, 0x400900),
               h::rd32(m, 0x400900 + 4),
               h::rd32(m, 0x400900 + 0x0C),
               h::rd32(m, 0x400900 + 0x10)];

    stage(m, st, seed);
    h::plant(m, 0x401280, 0x1960E, label, 6, [0x400900]);
    let got = [m.read(0, 0x400900 + 0x26), h::rd32(m, 0x400900),
               h::rd32(m, 0x400900 + 4),
               h::rd32(m, 0x400900 + 0x0C),
               h::rd32(m, 0x400900 + 0x10)];

    let names = ["+$26", "+0", "+4", "+$0C", "+$10"];
    for i in 0..5 {
        if got[i] != via[i] {
            throw label + ": " + names[i] + " came back " + got[i] +
                " from $1960E but " + via[i] +
                " from $19692 on the chosen facing " + want[0] +
                " (state " + st + " seed " + seed + ")";
        }
    }
    // The position is restored whatever happens.
    if got[3] != ((st[4] << 16) & 0xFFFFFFFF) ||
        got[4] != ((st[5] << 16) & 0xFFFFFFFF) {
        throw label + ": the position was not restored";
    }
    [want[0], want[2], got[0]]
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $1960E is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// A cell inside the map window, found the way diff_19692.rhai
// finds it, so the tail has somewhere to succeed.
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
    h::plant(m, 0x401280, 0x1937C, "1960e-here", 6, [0x400900]) != 0
}

h::budget(m, 4);
let px = -1;
let py = -1;
for cy in 0..16 {
    if px >= 0 { break; }
    for cx in 0..16 {
        h::budget(m, 4);
        let x = 0x2C8 + cx * 8;
        let y = 0x2D0 + cy * 8;
        if !here(m, x, y) {
            px = x;
            py = y;
            break;
        }
    }
}
if px < 0 {
    throw "no in-grid cell came back open";
}

// J0: the subtype-7 turn, across seeds, so more than one draw
// value is seen.
let vectors = 0;
let turns = [];
for seed in [0x0001, 0x1234, 0x4321, 0x7FFF, 0xACE1, 0xFFFF] {
    for f in [0, 3, 7, 0x0F] {
        let r = check(m, "1960e-s7-" + seed + "-" + f,
                      [0, 7, f, 0, px, py], seed);
        if !turns.contains(r[0]) { turns.push(r[0]); }
        vectors += 1;
    }
}
if turns.len() < 3 {
    throw "the subtype-7 vectors chose only " + turns.len() +
        " distinct facings, so the draw is unproven";
}

// J1: THE MODE BYTE IS IGNORED. Every mode must behave exactly
// as mode 0 does from the same seed and state.
let base0 = check(m, "1960e-mode0", [0, 0, 0, 0, px, py], 0x1234);
for mode in [1, 2, 3, 0x7F, 0x80, 0xFF] {
    let r = check(m, "1960e-mode" + mode, [mode, 0, 0, 0, px, py],
                  0x1234);
    if r[0] != base0[0] {
        throw "mode " + mode + " chose facing " + r[0] +
            " where mode 0 chose " + base0[0] +
            ", so the mode is not ignored";
    }
    vectors += 1;
}
vectors += 1;

// J2: the axes-or-diagonals split. A stopped enemy takes the
// draw times 8; a moving one adds 4. From the same seed the two
// must differ by exactly 4.
for seed in [0x0001, 0x1234, 0x4321, 0xACE1] {
    let a = check(m, "1960e-still-" + seed, [0, 0, 0, 0, px, py],
                  seed);
    let b = check(m, "1960e-moving-" + seed,
                  [0, 0, 0, 0x10000, px, py], seed);
    if a[1] || b[1] {
        continue;
    }
    if ((b[0] - a[0]) & 0xFF) != 4 {
        throw "moving chose " + b[0] + " and still chose " + a[0] +
            " from seed " + seed + ", not 4 apart";
    }
    vectors += 2;
}

// J3: the subtype-9 stop roll. Across many seeds some draw of 4
// has to come back 0 and stop the enemy, and a subtype that is
// not 9 must never stop on that same seed.
let stops = 0;
let runs = 0;
for seed in 0..40 {
    let s = 0x1000 + seed * 0x137;
    let r9 = check(m, "1960e-s9-" + s, [0, 9, 0, 0, px, py], s);
    if r9[1] { stops += 1; } else { runs += 1; }
    let r0 = check(m, "1960e-s0-" + s, [0, 0, 0, 0, px, py], s);
    if r0[1] {
        throw "a subtype 0 stopped on seed " + s;
    }
    vectors += 2;
}
if stops == 0 {
    throw "no seed rolled the subtype-9 stop in 40 tries";
}
if runs == 0 {
    throw "every seed rolled the stop, so the non-stop path is " +
        "unproven";
}

print("1960e ok: " + vectors + " vectors, " + turns.len() +
      " subtype-7 facings, " + stops + " stops and " + runs +
      " runs over 40 seeds");
