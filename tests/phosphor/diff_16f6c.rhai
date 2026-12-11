// diff_16f6c.rhai - ROM-vs-C differential for the $16F6C
// painter's wrapper. Stages the level header, its tile and pen
// tables, and the state word, fills the playfield with a
// sentinel, runs the entry, then asserts which rows it painted
// and that every other playfield word is untouched. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_16f6c.rhai \
//     --machine marblemadness <roms>
//
// Scope: this pins the wrapper, not the decoded pixels. The
// decode itself is $1A668, pinned by diff_1a668.rhai, and the
// wrapper is what sis_16f6c adds: the two table pointers out of
// the header, the row count, the first row, and the wrap.
//
// It cannot reach the pixels anyway. The tile bitstream lives at
// $800E4, inside the Slapstic window $080000-$087FFF, and that
// window reads $FFFF at every address in this machine, so the
// decoder's input is open bus here. docs/hw-seam-audits.md
// forbids any ported module from reading the window regardless,
// which is why sis_16f6c takes its streams as image bytes.
//
// Staging every tile word and pen byte the same makes every
// painted row decode identically, whatever the open-bus stream
// decodes to. So the assertions are: each painted row matches
// row-for-row the first painted row, and each unpainted word
// still holds the sentinel. That is exactly the row set, the
// count and the start, and nothing about the pixels.

import "mach" as h;

const PLAY = 0xA00000;
const PLAYW = 0x1000;
const HDRPTR = 0x400474;
const HDR = 0x400A00;
const TILES = 0x400B00;
const PENS = 0x400C00;
const STATE = 0x400394;
const SENT = 0x1111;
const NWORDS = 36;
const STEP = 64;

fn stage(m, state, scroll) {
    h::poke32(m, 0x400474, 0x400A00);
    h::poke32(m, 0x400A00 + 4, 0x400B00);
    h::poke32(m, 0x400A00 + 0x2A, 0x400C00);
    h::poke16(m, 0x400A00 + 0x12, scroll);
    h::poke16(m, 0x400394, state);
    // Every row the same, so every painted row decodes alike.
    for i in 0..64 {
        h::poke16(m, 0x400B00 + i * 2, 0);
        h::poke8(m, 0x400C00 + i, 0);
    }
    h::poke16(m, 0x400664, 0);
    h::poke16(m, 0x400662, 0);
    for i in 0..4096 {
        h::poke16(m, 0xA00000 + i * 2, 0x1111);
    }
}

// The word offsets of the rows the wrapper should paint.
fn rows_of(state, scroll) {
    let n = if state == 4 { 0x21 } else { 0x20 };
    let at = 3;
    if state == 4 {
        // The scroll shifts which tile and pen each row takes,
        // not where the rows land, so it does not appear here.
        if at < 64 {
            at += 0x1000;
        }
        at -= 64;
    }
    let out = [];
    for i in 0..n {
        out.push(at);
        at += 64;
        if at >= 0x1000 {
            at -= 0x1000;
        }
    }
    out
}

fn check(m, label, state, scroll) {
    stage(m, state, scroll);
    h::plant(m, 0x401280, 0x16F6C, label, 600, []);

    let rows = rows_of(state, scroll);

    // Mark every word the painted rows cover.
    let painted = #{};
    for base in rows {
        for k in 0..36 {
            painted[(base + k).to_string()] = true;
        }
    }

    // The first painted row is the template every other must match.
    let first = rows[0];
    for k in 0..36 {
        if h::rd16(m, 0xA00000 + (first + k) * 2) == 0x1111 {
            throw label + ": row at " + first + " word " + k +
                " was not painted";
        }
    }
    for r in 1..rows.len() {
        for k in 0..36 {
            let a = h::rd16(m, 0xA00000 + (rows[r] + k) * 2);
            let b = h::rd16(m, 0xA00000 + (first + k) * 2);
            if a != b {
                throw label + ": row at " + rows[r] + " word " + k +
                    " is " + a + ", first row has " + b;
            }
        }
    }
    for i in 0..4096 {
        if painted.contains(i.to_string()) {
            continue;
        }
        if h::rd16(m, 0xA00000 + i * 2) != 0x1111 {
            throw label + ": painted word " + i + " outside its rows";
        }
    }
    print(label + " ok: " + rows.len() + " rows from " + rows[0]);
}

h::arm_trap(m);

// R0: the plain run. 32 rows from word 3.
check(m, "16f6c-plain", 0, 0);

// R1: state 4 with a zero scroll. The run grows to 33 rows and
// starts one row earlier, which wraps to the end of the window.
check(m, "16f6c-state4", 4, 0);

// R2: state 4 with a scroll that shifts both tables. The row set
// is the same as R1, since the shift moves which tile and pen
// each row takes and not where the rows land.
check(m, "16f6c-state4-scroll", 4, 0x40);

// R3: a state that is not 4 takes the plain run, so the state
// test is an equality and not a range.
check(m, "16f6c-state5", 5, 0);

print("16f6c ok: plain run, state 4 shift, equality test");
