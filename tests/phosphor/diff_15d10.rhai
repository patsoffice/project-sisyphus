// diff_15d10.rhai - ROM-vs-C differential for the $15D10
// nearest-node search, ported as sis_nearest. Stages a stride-6
// node table and the record's position, calls the entry, then
// asserts the node address it parks at +$6E. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15d10.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. Without this every vector below
// compares the ROM against the rhai model and says nothing at
// all about sis_nearest. NAME THE EDIT: drop the open and the
// whole file passes with the port deleted.
//
// The entry walks stride-6 nodes from +$72, stopping at a node
// whose first or second byte is -1, and parks the closest node's
// address at +$6E. The score is the same octagonal one $15C46
// uses: the larger axis weighted by $10 and the smaller masked
// to 12 bits and weighted by 6, compared unsigned. Here the
// running best starts at $400 rather than $800.
//
// The terminator is EITHER byte at -1, not both: $15D36 and
// $15D3E test them separately and the loop continues only while
// both differ from -1. N4 pins that by putting a half terminator
// ahead of a node that would otherwise win, and showing the walk
// never reaches it.
//
// D6 IS PINNED TO ZERO, AND THAT IS WHAT MAKES THE NO-WINNER
// CASE ASSERTABLE. $15D30 seeds the best at $400 and $15DA6 is
// the only write to D6, inside the "closer than best" arm, so a
// call where nothing wins reaches $15DAC with D6 still holding
// whatever the CALLER left there, and stores that. Measured on
// the board: with an immediate terminator and D6 $DEADBEEF the
// ROM parks $DEADBEEF, with $12345678 it parks $12345678, and
// the same for a table whose nodes all lose to the seed; a
// control with one node in range parks the node instead. So the
// arm is real and it is the caller's register. sis_nearest
// writes 0 there, which C has to choose something for, and
// setting D6 to 0 here makes the two agree on that arm as well
// instead of leaving it uncompared. N7 and N8 below are that
// case, and they fail if the port writes anything but 0.
//
// PLAY NEVER REACHES IT, which is why pinning costs nothing
// real: 24 calls across 3000 frames of attract and 122 across
// the full-playthrough movie (6 through $160D4, 116 through
// $15DB6) all took the winner arm. See project-sisyphus-wa3p.

import "mach" as h;

const SLOT = 0x400900;
const TAB = 0x400B00;

fn s16(v) {
    if v > 0x7FFF { return v - 0x10000; }
    v
}

fn s8(v) {
    if v > 0x7F { return v - 0x100; }
    v
}

fn score(px, py, wx, wy) {
    let dx = (px - wx) & 0xFFFF;
    if s16(dx) < 0 { dx = (-s16(dx)) & 0xFFFF; }
    let dy = (py - wy) & 0xFFFF;
    if s16(dy) < 0 { dy = (-s16(dy)) & 0xFFFF; }
    let ax = (dx * 0x10) & 0xFFFF;
    let ay = (dy * 0x10) & 0xFFFF;
    if ay < ax {
        return (ax + ((dy & 0xFFF) * 6)) & 0xFFFF;
    }
    (ay + ((dx & 0xFFF) * 6)) & 0xFFFF
}

// `recs` is a list of [x, y] byte pairs; the table is terminated
// after them with a -1 pair. `want_none` says the fixture is a
// no-winner case and +$6E must come back 0.
fn check(m, label, posx, posy, recs, want_none) {
    for i in 0..0x100 {
        h::poke8(m, 0x400900 + i, 0);
    }
    for i in 0..0x80 {
        h::poke8(m, 0x400B00 + i, 0);
    }
    h::poke32(m, 0x400900 + 0x72, 0x400B00);
    h::poke32(m, 0x400900 + 0x0C, posx);
    h::poke32(m, 0x400900 + 0x10, posy);
    h::poke32(m, 0x400900 + 0x6E, 0x5A5A5A5A);
    for i in 0..recs.len() {
        h::poke8(m, 0x400B00 + i * 6, recs[i][0]);
        h::poke8(m, 0x400B00 + i * 6 + 1, recs[i][1]);
    }
    h::poke8(m, 0x400B00 + recs.len() * 6, 0xFF);
    h::poke8(m, 0x400B00 + recs.len() * 6 + 1, 0xFF);

    let sx = posx;
    if sx > 0x7FFFFFFF { sx -= 0x100000000; }
    let sy = posy;
    if sy > 0x7FFFFFFF { sy -= 0x100000000; }
    let px = (sx >> 19) & 0xFFFF;
    let py = (sy >> 19) & 0xFFFF;

    let best = 0x400;
    let at = -1;
    for i in 0..recs.len() {
        // Either byte at -1 ends the walk.
        if recs[i][0] == 0xFF || recs[i][1] == 0xFF {
            break;
        }
        let sc = score(px, py, s8(recs[i][0]) & 0xFFFF, s8(recs[i][1]) & 0xFFFF);
        if sc < best {
            best = sc;
            at = i;
        }
    }
    if want_none && at >= 0 {
        throw label + ": the fixture was meant to have no winner and " +
            "the model picked node " + at;
    }
    if !want_none && at < 0 {
        throw label + ": the fixture has no winner, which only a " +
            "want_none vector asserts";
    }

    m.set_reg(0, "d6", 0);
    h::plant(m, 0x401280, 0x15D10, label, 60, [0x400900]);
    let want = if at < 0 { 0 } else { 0x400B00 + at * 6 };
    let got = h::rd32(m, 0x400900 + 0x6E);
    if got != want {
        throw label + ": +$6E want $" + want.to_hex() + " got $" + got.to_hex();
    }
}

let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// N0: the first node is on the position.
check(m, "15d10-first", 0, 0, [[0, 0], [10, 10], [20, 20]], false);

// N1 and N2: a later node wins.
check(m, "15d10-mid", 0x00500000, 0x00500000, [[0, 0], [10, 10], [20, 20]], false);
check(m, "15d10-last", 0x00A00000, 0x00A00000, [[0, 0], [10, 10], [20, 20]], false);

// N3: a single node, so the walk ends at once.
check(m, "15d10-one", 0, 0, [[1, 1]], false);

// N4: either byte at -1 ends the walk. Node 2 would win on score
// if it were reached, so the answer naming node 0 is what says
// the half terminator stopped the walk.
check(m, "15d10-halfterm", 0, 0, [[5, 5], [0xFF, 5], [0, 0]], false);
check(m, "15d10-halfterm2", 0, 0, [[5, 5], [5, 0xFF], [0, 0]], false);

// N5: a tie does not displace the earlier node.
check(m, "15d10-tie", 0, 0, [[3, 3], [3, 3]], false);

// N6: negative node bytes, read signed.
check(m, "15d10-neg", 0, 0, [[0xFE, 0xFE], [1, 1]], false);

// N7 AND N8: NOTHING WINS. $15DA0's `bcc` skips the arm when the
// score is not BELOW the seed, so 64 tiles on one axis scores
// exactly $400 and loses while 63 scores $3F0 and wins. N7 is
// that boundary with no second chance and N8 is an immediate
// terminator, the two routes into the unset-D6 arm. Both assert
// 0, which is what the port writes and what D6 was pinned to.
check(m, "15d10-exactly-400", 0, 0, [[64, 0]], true);
check(m, "15d10-empty", 0, 0, [], true);

// N9: and one tile nearer is taken, so N7 is a boundary and not
// a table the walk failed to read at all.
check(m, "15d10-just-inside", 0, 0, [[64, 0], [63, 0]], false);

// N10: THE SMALLER AXIS DECIDES, which no vector above can see.
// Every one of them has either two equal axes or a second axis of
// zero, so the >>3 and times-three that weight the smaller term
// never change an answer: a port weighting it by four instead of
// six passed all eleven. Node 0 is 41 tiles out on one axis and
// scores 656; node 1 is 36 and 16, scoring 576 plus six
// sixteenths of 16 - 672, so node 0 wins. Weighted by four node 1
// would score 640 and win instead.
check(m, "15d10-smaller-decides", 0, 0, [[41, 0], [36, 16]], false);

// N11 TO N13: THE TWO AXES ARE TOLD APART. Every vector above
// this one has posx equal to posy and nodes on the diagonal, so
// the whole file could not distinguish x from y: a port that
// swapped the position pair, swapped cell_x and cell_y, or
// narrowed one axis by the wrong shift passed all twelve. A tile
// index is its position shifted right 19, so tile 10 is
// $00500000 and tile 20 is $00A00000.
//
// One per axis, each built so a shift of 18 doubles the tile and
// lands exactly on the OTHER node.
check(m, "15d10-shift-x", 0x00500000, 0, [[20, 0], [10, 0]], false);
check(m, "15d10-shift-y", 0, 0x00500000, [[0, 20], [0, 10]], false);
// And the swap: the position is tile 20 across and 4 down, node 0
// sits on it and node 1 is that pair reversed.
check(m, "15d10-axes", 0x00A00000, 0x00200000, [[20, 4], [4, 20]], false);

print("15d10 ok: 16 vectors, the $400 boundary, the smaller axis, " +
      "both axes told apart, and the no-winner arm");
