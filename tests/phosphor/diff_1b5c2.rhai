// diff_1b5c2.rhai - ROM-vs-C differential for the $1B5C2 bounce
// resolver, ported as sis_bounce. Stages the wall globals to
// trigger one arm, calls the entry, then asserts the flipped
// velocity and the side effects. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1b5c2.rhai \
//     --machine marblemadness <roms>
//
// Scope: the plumbing, not all eight arms. The entry is a
// network of eight compound conditions over about twenty
// globals, each arm deciding whether to take the absolute value
// or the negative absolute value of one or both velocity longs.
// Transcribing all eight here would be a second implementation,
// not a check; those stay with test_slots.c's bounce vectors.
//
// What this pins is what every arm shares, and what a wrong
// global address or a swapped flag would break:
//
// - the first arm's own condition, with each of its four terms
//   falsified in turn
// - that a flip writes the velocity back, stamps the matching
//   flag byte, and copies the reset long over the position
// - that a run with no arm triggered leaves all of it alone
//
// The flags at $400666 and $400668 latch: the entry sets them
// and never clears, so every case clears them first.
//
// The absolute value and negative absolute value themselves are
// $1B5A6 and $1B5B4, pinned by their own differentials.

import "mach" as h;

const SLOT = 0x400900;
const FLAGX = 0x400666;
const FLAGY = 0x400668;
const RESETX = 0x400684;
const RESETY = 0x400688;

// Clear every global the entry reads, then stage the first arm's
// four terms: a wall byte in 1..2, a low $40069E, and a high
// $400674.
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

fn stage_arm1(m, wall, g69e, g674) {
    h::poke8(m, 0x40066C, wall);
    h::poke16(m, 0x40069E, g69e);
    h::poke16(m, 0x400674, g674);
}

fn run(m, label, vx, vy) {
    h::poke32(m, 0x400900, vx);
    h::poke32(m, 0x400900 + 4, vy);
    h::poke32(m, 0x400900 + 0x0C, 0x5A5A5A5A);
    h::poke32(m, 0x400900 + 0x10, 0x5A5A5A5A);
    m.clear_watchpoints();
    m.watch(0xFE0000, "write");
    h::plant(m, 0x401280, 0x1B5C2, label, 60, [0x400900]);
}

// `flipped` says whether the first velocity should have changed.
fn check(m, label, wall, g69e, g674, vx, want_vx, flipped) {
    clear(m);
    stage_arm1(m, wall, g69e, g674);
    run(m, label, vx, 0);

    let gx = h::rd32(m, 0x400900);
    if gx != want_vx {
        throw label + ": +0 want " + want_vx + " got " + gx;
    }
    if flipped {
        if m.read(0, 0x400666) != 1 {
            throw label + ": the x flag was not stamped";
        }
        if h::rd32(m, 0x400900 + 0x0C) != 0x11112222 {
            throw label + ": the x reset long was not copied";
        }
    } else {
        if m.read(0, 0x400666) != 0 {
            throw label + ": the x flag was stamped with no flip";
        }
        if h::rd32(m, 0x400900 + 0x0C) != 0x5A5A5A5A {
            throw label + ": the position was written with no flip";
        }
    }
    // The y side is untouched throughout: its arms are not staged.
    if h::rd32(m, 0x400900 + 4) != 0 {
        throw label + ": +4 moved without its arm";
    }
    if m.read(0, 0x400668) != 0 {
        throw label + ": the y flag was stamped";
    }
}

h::arm_trap(m);

// B0: the first arm triggers and takes the absolute value, so a
// negative velocity flips positive.
check(m, "1b5c2-arm1", 1, 0, 4, 0xFFFF0000, 0x00010000, true);
check(m, "1b5c2-arm1-w2", 2, 0, 4, 0xFFFF0000, 0x00010000, true);

// B1: the arm triggers but the velocity is already positive, so
// the absolute value changes nothing and no flag is stamped.
check(m, "1b5c2-arm1-pos", 1, 0, 4, 0x00010000, 0x00010000, false);

// B2: each of the four terms falsified in turn leaves the
// velocity alone.
check(m, "1b5c2-wall0", 0, 0, 4, 0xFFFF0000, 0xFFFF0000, false);
check(m, "1b5c2-wall3", 3, 0, 4, 0xFFFF0000, 0xFFFF0000, false);
check(m, "1b5c2-g69e", 1, 4, 4, 0xFFFF0000, 0xFFFF0000, false);
check(m, "1b5c2-g674", 1, 0, 3, 0xFFFF0000, 0xFFFF0000, false);

// B3: nothing staged at all, so no arm fires.
check(m, "1b5c2-null", 0, 0, 0, 0xFFFF0000, 0xFFFF0000, false);

print("1b5c2 ok: the first arm and the plumbing, 8 vectors");
