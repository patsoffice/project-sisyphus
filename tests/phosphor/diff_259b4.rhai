// diff_259b4.rhai - ROM-vs-C differential for the $259B4 level
// entry, ported as sis_setup. Stages the slot table, the count
// and state words and the position table, calls the entry, then
// asserts the derived positions, the liveness pre-pass and the
// tail cells. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_259b4.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of four registers and NO arguments -
// every address is a literal or read through one.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: the slot table is $400018 at stride $E2 ($259B8),
// the count is the WORD at $400396 ($25B30), the state is the
// WORD at $400394 ($25AE4 and $25B02), and hi_addr and lo_addr
// are $400698 and $400696 ($25A3A, $25A40) - the same two cells
// $2591A writes.
//
// FINDING: pos_base is NOT a fixed address. $259E2 and $259FC
// each load the LONG at $400474 and index $14 past it, so the
// position table is reached through a pointer that is re-read
// for every slot and every axis. The port's t->pos_base holds
// the resolved base, which is equivalent only because its
// caller resolves it; the fixture here stages $400474 and lets
// the entry follow it.
//
// MAIN FINDING on the arithmetic. $25A1A shifts the position
// byte LEFT BY 19 and adds $40000. In 16.16 that is the tile
// times 8 plus 4 - exactly the convention $2637A uses to turn a
// spawn-table tile into a position, and the same 16.16 layout
// $2591A establishes with its shift by 16. So three independent
// routines agree: spawn tables hold tiles, slots hold 16.16
// positions, and the conversion is tile * 8 + 4.
//
// The two bytes come from ONE word: the high byte becomes x and
// the low byte y, which P1 pins by staging words whose halves
// differ.
//
// What else it does. A liveness pre-pass rewrites any +$18 that
// is not 3 to 0, THEN gates on it being non-zero - so only a
// slot that arrived holding exactly 3 is set up, and every
// other slot is quietly zeroed. P0 pins both halves. A set-up
// slot ends with +$18 of 1, so the pre-pass and the result
// cannot be confused.
//
// Then: +$70 and +$71 both $FF, the position pair, the two
// $FFFF words, $1BAB2, $1CC62 into +$14, a clear block, and
// five helpers - windrose, scroll, orient, gate and $18E6C
// (the spawn-record insert, whose box ordering diff_18e6c.rhai
// pins). Finally +$6A is cleared when the state word is below 2
// as a SIGNED compare, +$6C takes 9, +$6E takes $FF, and a
// state of exactly 3 sets +$58 from +$19 and +$59 to $FF.
//
// Scope. The five helpers all run and all write the slot. The
// script asserts the cells $259B4 writes that no helper
// overwrites, and MEASURES which those are rather than assuming
// - P4 lists the surviving clear-block cells and pins the set.

import "mach" as h;

const SLOTS = 0x400018;
const COUNT = 0x400396;
const STATE = 0x400394;
const POSPTR = 0x400474;
const POSTAB = 0x400C00;
const HI = 0x400698;
const LO = 0x400696;
const STRIDE = 0xE2;

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

// live is a list of +$18 bytes, one per slot; pos is a list of
// position words.
fn stage(m, state, live, pos) {
    h::budget(m, 1);
    h::poke16(m, 0x400396, live.len());
    h::poke16(m, 0x400394, state);
    h::poke32(m, 0x400474, 0x400C00);
    for i in 0..0x40 {
        h::poke8(m, 0x400C00 + i, 0);
    }
    for i in 0..pos.len() {
        h::poke16(m, 0x400C00 + 0x14 + i * 2, pos[i]);
    }
    for i in 0..live.len() {
        let at = 0x400018 + i * 0xE2;
        for j in 0..0xE2 {
            h::poke8(m, at + j, 0);
        }
        h::poke8(m, at + 0x18, live[i]);
        h::poke8(m, at + 0x19, i);
        h::poke32(m, at + 0x0C, 0x5A5A5A5A);
        h::poke32(m, at + 0x10, 0x5A5A5A5A);
        h::poke8(m, at + 0x70, 0x5A);
        h::poke8(m, at + 0x71, 0x5A);
        h::poke8(m, at + 0x6C, 0x5A);
        h::poke8(m, at + 0x6E, 0x5A);
        h::poke8(m, at + 0x58, 0x5A);
        h::poke8(m, at + 0x59, 0x5A);
        h::poke16(m, at + 0x6A, 0x5A5A);
    }
    h::poke16(m, 0x400698, 0x1111);
    h::poke16(m, 0x400696, 0x2222);
    // The slot table runs over $400160.
    h::arm_trap(m);
}

fn check(m, label, state, live, pos) {
    stage(m, state, live, pos);
    h::plant(m, 0x401280, 0x259B4, label, 7, []);

    let acted = [];
    for i in 0..live.len() {
        let at = 0x400018 + i * 0xE2;
        let was3 = (live[i] & 0xFF) == 3;
        if !was3 {
            // The pre-pass zeroes it and the gate then skips.
            if m.read(0, at + 0x18) != 0 {
                throw label + ": slot " + i + " +$18 was " +
                    live[i] + " and should have been zeroed, got " +
                    m.read(0, at + 0x18);
            }
            if h::rd32(m, at + 0x0C) != 0x5A5A5A5A {
                throw label + ": slot " + i +
                    " was set up and should have been skipped";
            }
            continue;
        }
        acted.push(i);
        if m.read(0, at + 0x18) != 1 {
            throw label + ": slot " + i +
                " +$18 want 1 got " + m.read(0, at + 0x18);
        }
        if m.read(0, at + 0x70) != 0xFF ||
            m.read(0, at + 0x71) != 0xFF {
            throw label + ": slot " + i + " +$70/+$71 want $FF";
        }
        let w = if i < pos.len() { pos[i] & 0xFFFF } else { 0 };
        let wx = ((((w >> 8) & 0xFF) << 19) + 0x40000) & 0xFFFFFFFF;
        let wy = (((w & 0xFF) << 19) + 0x40000) & 0xFFFFFFFF;
        if h::rd32(m, at + 0x0C) != wx {
            throw label + ": slot " + i + " +$0C want " + wx +
                " got " + h::rd32(m, at + 0x0C) + " (word " + w + ")";
        }
        if h::rd32(m, at + 0x10) != wy {
            throw label + ": slot " + i + " +$10 want " + wy +
                " got " + h::rd32(m, at + 0x10) + " (word " + w + ")";
        }
        if m.read(0, at + 0x6C) != 9 {
            throw label + ": slot " + i + " +$6C want 9 got " +
                m.read(0, at + 0x6C);
        }
        if m.read(0, at + 0x6E) != 0xFF {
            throw label + ": slot " + i + " +$6E want $FF got " +
                m.read(0, at + 0x6E);
        }
        if s16(state) < 2 {
            if h::rd16(m, at + 0x6A) != 0 {
                throw label + ": slot " + i +
                    " +$6A was not cleared under state 2, got " +
                    h::rd16(m, at + 0x6A);
            }
        }
        if (state & 0xFFFF) == 3 {
            let want58 = if i == 0 { 0x17 } else { 0x18 };
            if m.read(0, at + 0x58) != want58 {
                throw label + ": slot " + i + " +$58 want " +
                    want58 + " got " + m.read(0, at + 0x58);
            }
            if m.read(0, at + 0x59) != 0xFF {
                throw label + ": slot " + i + " +$59 want $FF";
            }
        }
    }
    acted
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $259B4 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// P0: the liveness pre-pass. Only a +$18 of exactly 3 survives;
// every other value is zeroed and skipped.
let vectors = 0;
let r = check(m, "259b4-live3", 1, [3], [0x0804]);
if r.len() != 1 {
    throw "a +$18 of 3 was not set up";
}
for b in [0, 1, 2, 4, 5, 0x7F, 0x80, 0xFF] {
    let s = check(m, "259b4-dead" + b, 1, [b], [0x0804]);
    if !s.is_empty() {
        throw "a +$18 of " + b + " was set up";
    }
    vectors += 1;
}
vectors += 1;

// P1: the position pair comes from ONE word, high byte to x and
// low byte to y, each shifted left 19 and offset by $40000 -
// the tile-times-8-plus-4 convention in 16.16.
for w in [0x0000, 0x0804, 0x0100, 0x0001, 0xFF00, 0x00FF,
          0xFFFF, 0x1020, 0x8040] {
    check(m, "259b4-pos" + w, 1, [3], [w]);
    vectors += 1;
}

// P2: the count word drives the walk, and slots past it are not
// touched at all. Three slots staged live, a count of two.
let three = [3, 3, 3];
let a = check(m, "259b4-count3", 1, three, [0x0804, 0x1008, 0x180C]);
if a.len() != 3 {
    throw "a count of three set up " + a.len() + " slots";
}
// Stage three but tell it two: the third keeps its sentinel.
stage(m, 1, three, [0x0804, 0x1008, 0x180C]);
h::poke16(m, 0x400396, 2);
h::plant(m, 0x401280, 0x259B4, "259b4-count2", 7, []);
if h::rd32(m, 0x400018 + 2 * 0xE2 + 0x0C) != 0x5A5A5A5A {
    throw "a count of two still set up the third slot";
}
if m.read(0, 0x400018 + 2 * 0xE2 + 0x18) != 3 {
    throw "a count of two still zeroed the third slot's +$18";
}
// A count of zero does nothing.
stage(m, 1, three, [0x0804, 0x1008, 0x180C]);
h::poke16(m, 0x400396, 0);
h::plant(m, 0x401280, 0x259B4, "259b4-count0", 7, []);
if m.read(0, 0x400018 + 0x18) != 3 {
    throw "a count of zero still ran the pre-pass";
}
vectors += 4;

// P3: THE LEVEL WORD, and it really is the level. This loop called
// $400394 "the state word"; memmap.py's sis_level note measures the
// cell on the genuine ROM holding 0 through attract's level 1 demo
// and 1 through level 2, and building level 6 when poked to 5.
// Exactly 3 still sets +$58 and +$59, and below 2 still clears +$6A.
//
// THREE VALUES WERE REMOVED HERE AND MUST NOT COME BACK: $FFFF,
// $8000 and $7FFF, which were driving the compare at +$6A to prove
// it is SIGNED. The level indexes sis_sightcol[36][6], so anything
// outside 0 through 5 reads past a table of ABSOLUTE pointers and
// sis_sight then walks whatever word it found. Atari survives the
// same three because its table holds 16-bit offsets added to a
// base, so even a wild index lands somewhere in the ROM; a table of
// real pointers cannot reproduce that and takes an address error
// instead. Both sides are undefined there, so the three compared
// nothing, and they passed only because the code layout of the day
// happened to put a survivable address under the walk: adding
// twelve bytes to .rom3_shim, for ANY routine, brought back a fault
// at $340D2 reading $43870103, with the port of $160F6 not even
// entered before it.
//
// So the signed compare is no longer claimed here. It needs a
// negative level, the cell cannot hold one, and a whole-call plant
// cannot watch the compare without also running the walk behind it.
// Level 5 is new and valid, and covers the top of the table.
for level in [0, 1, 2, 3, 4, 5] {
    check(m, "259b4-lv" + level, level, [3, 3], [0x0804, 0x1008]);
    vectors += 1;
}

// P4: the clear block. Nine cells are cleared, but five helpers
// run afterwards and may write the slot, so the surviving set is
// MEASURED and pinned rather than assumed.
let cleared = [];
for probe in [0x00, 0x04, 0x08, 0x1B, 0x22, 0x26, 0x36, 0x56,
              0x57, 0x58, 0x5A, 0x67, 0xC4, 0xCB, 0xD1, 0xD8] {
    let zero = true;
    for state in [1, 3] {
        check(m, "259b4-clr" + probe + "-" + state, state, [3],
              [0x0804]);
        if m.read(0, 0x400018 + probe) != 0 {
            zero = false;
        }
        vectors += 1;
    }
    if zero { cleared.push(probe); }
}
// Fifteen of the sixteen survive; +$58 does not, because a
// state of exactly 3 writes $17 or $18 into it after the clear.
// Worth contrasting with diff_2591a.rhai, where +$22 is the one
// that does NOT survive: $2591A makes calls this routine does
// not, so the two clear blocks have different survivors even
// though both clear the same cell. The set is pinned exactly so
// a change in any helper surfaces.
let expect = [0x00, 0x04, 0x08, 0x1B, 0x22, 0x26, 0x36, 0x56,
              0x57, 0x5A, 0x67, 0xC4, 0xCB, 0xD1, 0xD8];
if cleared.len() != expect.len() {
    throw "the clear-block survivors were " + cleared +
        ", expected " + expect;
}
for i in 0..expect.len() {
    if cleared[i] != expect[i] {
        throw "the clear-block survivors were " + cleared +
            ", expected " + expect;
    }
}

print("259b4 ok: " + vectors + " vectors, tile-times-8-plus-4 in " +
      "16.16, clear block " + cleared);
