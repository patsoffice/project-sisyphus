// diff_16f6c.rhai - ROM-vs-C differential for the $16F6C
// painter's wrapper. Stages the level header, its tile and pen
// tables, and the level word, fills the playfield with a
// sentinel, runs the entry, then asserts which rows it painted,
// which pen each of them decoded with, and that every other
// playfield word is untouched. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_16f6c.rhai \
//     --machine marblemadness <roms>
//
// Scope: this pins the wrapper, not the decoded pixels. The
// decode itself is $1A668, pinned by diff_1a668.rhai, and the
// wrapper is what sis_paint_rows adds: the two table pointers out
// of the header, the row count, the first row, the wrap, and the
// order the two streams are walked in.
//
// IT CANNOT PREDICT THE PIXELS. The tile bitstream lives at
// $800E4, inside the Slapstic window $080000-$087FFF, which is
// unmapped in this machine and reads $FF at every address, so
// the decoder's input is open bus here and the same open bus on
// both legs. That is a COVERAGE limit of the emulator and
// nothing more: docs/hw-seam-audits.md settles the Slapstic as
// transparent to the C, a banked read being an ordinary read,
// and no port has ever been blocked by it. An earlier revision
// of this header said that doc forbids a ported module from
// reading the window, which is the opposite of what it says.
// The pen table is where the leverage is because it is the one
// input that varies, not because the other one is off limits.
//
// THE PEN STILL MOVES THE OUTPUT, THOUGH, and that is what makes
// the assertion sharp. $2BE18 is ordinary ROM, so $1A668's third
// argument is real data even when its second is open bus:
// measured here, pen 0 decodes 36 words of $0000, pen 1 decodes
// $2400 and pen 2 decodes $1000. So each pen index is run through
// $1A668 once up front to get what a row decoded with it must
// hold, and every painted row is then matched against the entry
// for ITS OWN pen. The staged pen byte at stream offset n is
// n + 1, so no two rows in a vector share a pen and the expected
// rows are all different.
//
// WHAT IT STILL CANNOT SEE is the TILE stream's walk. Staging the
// tile words apart does not help, because the words only index
// open bus: a port that never advanced the tile pointer passes
// here and was measured passing. Nothing on this board can see
// it, and that is the emulator and not the fixture - the window
// holds real bitmaps on real hardware. It is the same gap
// project-sisyphus-upload-19-arm-coverage-grl3 records for
// $1344C's $19 arm, and the same cause.
//
// WHAT THAT BUYS OVER THE OBVIOUS VERSION. This script used to
// stage every tile word and pen byte the same and assert only
// that each painted row matched the first. That is blind to
// three things, all measured by breaking them: feeding the pen
// argument from the tile stream and the bits argument from the
// pen stream, never advancing the pen pointer at all, and
// advancing it by two instead of one. Every row stays identical
// under all three, so all three passed. Naming the pen per row
// catches each of them, and catches a constant offset in the
// pointer as well, which is exactly what the level 4 arm adjusts.
//
// IT OPENS romset-mod EXPLICITLY. The machine --machine builds
// is Atari's own chips, so while $16F6C was unported this script
// was comparing the ROM against the model in rows_of() and
// passing on that. Substituting sis_paint_rows does not change
// which chips the implicit machine holds, so without this line
// the vectors below would keep passing and would stop saying
// anything about our code. NAME THE EDIT: drop the open and the
// whole file reports green with sis_paint_rows broken.

import "mach" as h;

const PLAY = 0xA00000;
const PLAYW = 0x1000;
const HDRPTR = 0x400474;
const HDR = 0x400A00;
const TILES = 0x400B00;
const PENS = 0x400C00;
const LEVEL = 0x400394;
const SENT = 0x1111;
const NWORDS = 36;
const STEP = 64;
// The pen stream is read from offset -1 (level 4, zero scroll)
// to +39 (level 4, scroll $40), so the staged window covers both
// and the expected table is built over the values it holds.
const PENLO = -1;
const PENHI = 40;

fn stage(m, level, scroll) {
    // RECYCLED PER VECTOR, and before anything is staged, because a
    // reset clears work RAM. One planted $16F6C call costs about 1.7
    // frames - 199595 cycles, which make check-cycles reports - so the
    // four vectors together spent 5 of the 8 frames the watchdog
    // allows, recycling only inside decode_one. That margin is too thin
    // to leave to the next vector or a slower port: without this the
    // failure is "the watchdog reset the machine" on a vector that is
    // otherwise fine, which reads like a port bug and is not one.
    h::budget(m, 5);
    h::poke32(m, 0x400474, 0x400A00);
    h::poke32(m, 0x400A00 + 4, 0x400B00);
    h::poke32(m, 0x400A00 + 0x2A, 0x400C00);
    h::poke16(m, 0x400A00 + 0x12, scroll);
    h::poke16(m, 0x400394, level);
    // The tile words stay zero: the bitstream they index is open
    // bus, so they cannot change the decode. Staging them zero is
    // also what makes the stream swap visible, because pen 0 is
    // then the only pen a swapped port could ever ask for.
    for i in 0..64 {
        h::poke16(m, 0x400B00 + i * 2, 0);
    }
    // The pen byte at stream offset n is n + 1, so the value is
    // distinct per row and never negative.
    for off in -1..41 {
        h::poke8(m, 0x400C00 + off, off + 1);
    }
    h::poke16(m, 0x400664, 0);
    h::poke16(m, 0x400662, 0);
    for i in 0..4096 {
        h::poke16(m, 0xA00000 + i * 2, 0x1111);
    }
}

// The word offsets of the rows the wrapper should paint.
fn rows_of(level, scroll) {
    let n = if level == 4 { 0x21 } else { 0x20 };
    let at = 3;
    if level == 4 {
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

// The pen VALUE each of those rows decodes with, in the same
// order. $16FB8 shifts the stream by (scroll >> 3) - 1 entries on
// level 4 and by nothing otherwise, and stage() put off + 1 at
// each offset.
fn pens_of(level, scroll) {
    let adj = if level == 4 { (scroll >> 3) - 1 } else { 0 };
    let n = if level == 4 { 0x21 } else { 0x20 };
    let out = [];
    for i in 0..n {
        out.push(adj + i + 1);
    }
    out
}

// Decode one tile with this pen index and return its 36 words, so
// a painted row can be matched against the pen it claims. Planted
// straight at $1A668, which is the same call the wrapper makes.
fn decode_one(m, penidx) {
    for k in 0..40 {
        h::poke16(m, 0xA00006 + k * 2, 0x1111);
    }
    h::budget(m, 5);
    h::plant(m, 0x401280, 0x1A668, "expect pen " + penidx, 60,
             [0xA00006, 0x800E4, 0x2BE18 + penidx]);
    let out = [];
    for k in 0..36 {
        out.push(h::rd16(m, 0xA00006 + k * 2));
    }
    out
}

fn check(m, label, level, scroll, expect) {
    stage(m, level, scroll);
    h::plant(m, 0x401280, 0x16F6C, label, 600, []);

    let rows = rows_of(level, scroll);
    let pens = pens_of(level, scroll);

    // Mark every word the painted rows cover.
    let painted = #{};
    for base in rows {
        for k in 0..36 {
            painted[(base + k).to_string()] = true;
        }
    }

    // Every painted row against the decode its own pen gives.
    for r in 0..rows.len() {
        let want = expect[pens[r]];
        for k in 0..36 {
            let got = h::rd16(m, 0xA00000 + (rows[r] + k) * 2);
            if got != want[k] {
                throw label + ": row " + r + " at " + rows[r] +
                    " word " + k + " is " + got + ", pen " + pens[r] +
                    " decodes " + want[k];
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
    print(label + " ok: " + rows.len() + " rows from " + rows[0] +
          ", pens " + pens[0] + ".." + pens[pens.len() - 1]);
}

let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// What each pen index decodes to, measured before anything is
// staged. Index n of this list is the decode for pen n, so a row
// whose staged pen byte is n must hold expect[n].
let expect = [];
for n in 0..42 {
    expect.push(decode_one(m, n));
}
// THE PENS MUST NOT ALL DECODE ALIKE, or matching a row against
// its pen says nothing. NAME THE EDIT: stage one pen value for
// every offset and this throws instead of the vectors passing.
let distinct = #{};
for e in expect {
    distinct[e[0].to_string()] = true;
}
if distinct.len() < 8 {
    throw "16f6c: the 42 pen indices decode to only " + distinct.len() +
        " distinct first words, so a per-pen match proves little";
}
print("16f6c: 42 pens decode to " + distinct.len() +
      " distinct first words");

// R0: the plain run. 32 rows from word 3, pens 1 through 32.
check(m, "16f6c-plain", 0, 0, expect);

// R1: level 4 with a zero scroll. The run grows to 33 rows and
// starts one row earlier, which wraps to the end of the window,
// and the pen stream steps back one to match.
check(m, "16f6c-level4", 4, 0, expect);

// R2: level 4 with a scroll that shifts both tables. The row set
// is the same as R1, since the shift moves which tile and pen
// each row takes and not where the rows land - so the pens are
// what has to move, and they do: (0x40 >> 3) - 1 is 7.
check(m, "16f6c-level4-scroll", 4, 0x40, expect);

// R3: a level that is not 4 takes the plain run, so the level
// test is an equality and not a range.
check(m, "16f6c-level5", 5, 0, expect);

print("16f6c ok: plain run, level 4 shift, per-row pens, equality test");
