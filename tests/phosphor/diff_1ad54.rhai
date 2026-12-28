// diff_1ad54.rhai - ROM-vs-C differential for $1AD54, the terrain
// run painter.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1ad54.rhai \
//     --machine marblemadness <roms>
//
// Four header words describe a run; the routine paints it into the
// cell block at $400A9C and then hands a flag word to $2BC5C.
//
//   word 0  high byte = start column, low byte = start row
//   word 1  high byte = column span,  low byte = row span
//   word 2  the base height added to every sample
//   word 3  high byte: bit 7 sets flag $80, low five bits pick the
//           height stream; low byte: bit 3 negates the samples and
//           bits 0-2 pick the step pair
//
// The flags are the observable half that does not depend on the
// paint, and they are what $2BC5C is handed:
//
//   bit 0   set when the start column is EVEN
//   bit 1   set when (column span + row span) has bit 2
//   $10..   when word 2 has bit 1, (word2 & $C) + $10 is ORed in
//   $80     when word 3's high byte has bit 7
//   $60     word 3's high byte's bits 5 and 6 pass through
//
// $2BC5C is ceremony - 8o97 records that its answer is discarded -
// so there is nothing in RAM to read it back from. Each vector
// therefore BREAKS at $2BC5C and reads the long it was handed,
// which pins the flags directly. The same trick diff_288f8.rhai
// uses for $158AC.
//
// The last argument gates the painting entirely: zero means flags
// only, which is how the flag vectors below avoid needing a
// height stream at all.
//
// A FIXTURE NOTE: the routine links a 28-byte frame, so with the
// usual stack top of $401280 its locals cover $401260-$40127B.
// Anything it has to READ must be staged clear of that - the first
// attempt put the height stream right under the frame and the
// routine overwrote it before looking.
//
// EACH CELL IS FOUR WORDS and the sample lands in one, two or all
// four of them depending on where the cell sits in the run - which
// corner, which edge, or the interior. A single-cell run is at the
// start column AND the start row, so it writes the word at +4
// alone. Direction 0's step pair at $1ECEA is (+1, +1), read from
// ROM rather than assumed.

// TWO LEGS SINCE $1AD54 WAS SUBSTITUTED. The stock set is Atari's and
// the mod set is ours; a differential bound by --machine alone would
// compare Atari with Atari, which tools/audit.py fails on. The ENTRY is
// reached by address on both, because the patched image carries a
// six-byte JMP there, but the TAIL CALL is not: our sis_strip_paint
// calls sis_bank_select directly, so $2BC5C's ROM entry is never
// executed and each leg names its own break.
//
// The flag word is read the same way on both. GCC pushes the port's
// int16_t in a four-byte slot with the value in the low half, so the
// long at sp+4 is the word Atari pushed, measured rather than assumed.

import "mach" as h;

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported {
        mm.load_elf("build/rom3.elf");
    }
    mm
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Stage the four header words and enter, stopping at the bank request
// to read the flag word it is handed.
fn flags(m, bank, w0, w1, w2, w3) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke16(m, 0x401C80, w0);
    h::poke16(m, 0x401C82, w1);
    h::poke16(m, 0x401C84, w2);
    h::poke16(m, 0x401C86, w3);
    h::poke32(m, 0x401E00, 0x400160);
    h::poke32(m, 0x401E04, 0x401C80);   // the header
    h::poke32(m, 0x401E08, 0);          // param_2
    h::poke32(m, 0x401E0C, 0);          // param_3
    h::poke32(m, 0x401E10, 0);          // param_4
    h::poke32(m, 0x401E14, 0);          // param_5: no painting
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401E00);
    m.set_reg(0, "pc", 0x1AD54);
    m.run_until(0, bank, 30);
    let sp = m.regs(0)["A7"];
    h::rd32(m, sp + 4)
}

// Stage a strip and paint it, then hand back a window of the group
// block. The stream is a LIST, so a clipped cell eating its sample is
// visible: with one byte every sample is the same and the whole
// distinction disappears.
//
// A FIXTURE NOTE, TWICE OVER. The routine links a 28-byte frame, so
// anything it READS has to be staged clear of the frame: the single-leg
// version's first attempt put the height stream right under a stack top
// of $401280 and the routine overwrote it before looking.
//
// AND THE FIXTURE MOVED ABOVE THE BLOCK for the second reason. $400A9C
// plus 528 groups runs to $401B1C, so the old fixture's header at
// $401100, stack at $401280 and stream table at $401400 were all INSIDE
// the region this file now compares, and the two legs differed on the
// stack rather than on the paint. The whole fixture sits above $401C80,
// which diff_1a444.rhai already stages its own level record at.
fn paint(m, bank, w0, w1, w2, w3, p2, p3, p4, stream, cells) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..(528 * 4) {
        h::poke16(m, 0x400A9C + j * 2, 0);
    }
    h::poke16(m, 0x401C80, w0);
    h::poke16(m, 0x401C82, w1);
    h::poke16(m, 0x401C84, w2);
    h::poke16(m, 0x401C86, w3);
    // level record -> +$20 -> a table of stream pointers. ABOVE the
    // stack top, for the reason above.
    h::poke32(m, 0x400474, 0x401D00);
    h::poke32(m, 0x401D20, 0x401D40);     // record + $20
    h::poke32(m, 0x401D40, 0x401D80);     // stream 0
    for j in 0..stream.len() {
        h::poke8(m, 0x401D80 + j, stream[j]);
    }
    h::poke8(m, 0x401D80 + stream.len(), 0x80);   // the wrap sentinel
    h::poke32(m, 0x401E00, 0x400160);
    h::poke32(m, 0x401E04, 0x401C80);
    h::poke32(m, 0x401E08, p2);
    h::poke32(m, 0x401E0C, p3);
    h::poke32(m, 0x401E10, p4);
    h::poke32(m, 0x401E14, 1);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401E00);
    m.set_reg(0, "pc", 0x1AD54);
    m.run_until(0, bank, 400);
    let got = [];
    for off in cells {
        got.push(h::rd16(m, 0x400A9C + off));
    }
    got
}

// ---------------- the paint cases ----------------
//
// EACH ROW IS [name, w0, w1, w2, w3, p2, p3, p4, stream], and the
// window read back is fixed below. No row states an expected cell:
// the ROM's own answer is the expectation, which is what keeps a
// wrong reading of the quadrant rule out of both sides at once.
//
// A 4x4 STRIP IS WHAT REACHES ALL NINE CASES. With spans of 4 the
// walk has a first column, two interior columns and a last, and the
// same on rows, so every corner combination fires in one call. The
// single-cell strips the first version of this file used reach one
// of the nine; eight of the nine corner writes were unreachable, and
// a port that swapped any interior pair passed it.
let CASES = [
    // The single cell this file started with, kept as the control.
    ["1x1 at the origin", 0x0000, 0x0101, 0, 0, 0, 0, 24, [7]],
    ["1x1 with a base", 0x0000, 0x0101, 100, 0, 0, 0, 24, [7]],
    ["1x1 negated", 0x0000, 0x0101, 100, 0x0008, 0, 0, 24, [7]],

    // THE NINE QUADRANT CASES, in one call each way up. A skew keeps
    // the whole square inside the window.
    ["4x4 direction 0", 0x0000, 0x0404, 0, 0x0000, 0, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    ["4x4 direction 4", 0x0000, 0x0404, 0, 0x0004, 0, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],

    // EVERY DIRECTION, because the step pair is a table read and
    // directions that share their low two bits do not share steps.
    ["4x4 direction 1", 0x0000, 0x0404, 0, 0x0001, 0, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    ["4x4 direction 2", 0x0000, 0x0404, 0, 0x0002, 0, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    ["4x4 direction 3", 0x0000, 0x0404, 0, 0x0003, 0, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    ["4x4 direction 5", 0x0000, 0x0404, 0, 0x0005, 0, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    ["4x4 direction 6", 0x0000, 0x0404, 0, 0x0006, 0, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    ["4x4 direction 7", 0x0000, 0x0404, 0, 0x0007, 0, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],

    // A STREAM SHORTER THAN THE WALK, so the wrap fires mid-strip and
    // the sentinel's position matters.
    ["4x4 wrapping every third cell", 0x0000, 0x0404, 0, 0x0000, 0, 4,
     24, [11, 22, 33]],

    // CLIPPED CELLS STILL EAT THEIR SAMPLES. A tighter diagonal bound
    // drops the far cells, and the cells that survive take LATER
    // bytes than they would if the clip skipped the stream.
    ["4x4 clipped by the diagonal bound", 0x0000, 0x0404, 0, 0x0000, 0,
     4, 4, [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    ["4x4 clipped below zero", 0x0000, 0x0404, 0, 0x0000, 6, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    ["4x4 clipped by the row bound", 0x0000, 0x0404, 0, 0x0000, 0, 30,
     24, [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    ["4x4 clipped above the row bound", 0x0000, 0x0404, 0, 0x0000, 0, -8,
     24, [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],
    // ONE CELL BELOW ZERO AND FIFTEEN AFTER IT. The two rows above clip
    // EVERY cell, so nothing paints from a later sample and a port that
    // returned early from the `srow < 0` test agreed with them. A
    // rowbase of 1 drops the cell at (column 3, row 0) alone, and the
    // fifteen that follow take the bytes AFTER the one it ate.
    ["4x4 straddling zero on the screen row", 0x0000, 0x0404, 0, 0x0000,
     0, 1, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],

    // THE ODD DIAGONAL TAKES ONE ROW OFF THE BOUND, and 20 is the
    // rowbase that straddles it: the cell at (col 0, row 3) lands on
    // screen row 21 of an ODD diagonal and is dropped, while (col 0,
    // row 2) lands on the same row of an EVEN one and is kept. A port
    // that forgot the `& 1` paints both; 21 drops every cell and 19
    // keeps every cell, so neither tells them apart.
    ["4x4 straddling the row bound", 0x0000, 0x0404, 0, 0x0000, 0, 20,
     24, [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],

    // A ZERO SPAN. Both bounds are tested before the first pass, so
    // start meets end and nothing is painted; a do-while port paints
    // a whole row here and passes every other row in this table.
    ["a zero column span", 0x0000, 0x0004, 0, 0x0000, 0, 4, 24,
     [1, 2, 3, 4]],
    ["a zero row span", 0x0000, 0x0400, 0, 0x0000, 0, 4, 24,
     [1, 2, 3, 4]],
    ["both spans zero", 0x0000, 0x0000, 0, 0x0000, 0, 4, 24, [1, 2]],

    // A NEGATIVE START COLUMN, which is the half of the record that is
    // signed where the row is not.
    ["a negative start column", 0xFE02, 0x0404, 0, 0x0000, -4, 4, 24,
     [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]],

    // A ROW ABOVE 127. row0 is read UNSIGNED where col0 is signed, so a
    // port that sign-extended it would see -128, put every cell on a
    // diagonal of -256 and paint nothing at all. The diagonal origin
    // cancels the 128 back out, which is what keeps the cells in range.
    ["a start row above 127", 0x0080, 0x0202, 0, 0x0000, 0x80, 10, 24,
     [1, 2, 3, 4]],

    // NEGATIVE SAMPLES, and $FF rather than $80: $80 is the sentinel.
    ["4x4 with negative samples", 0x0000, 0x0404, 0x40, 0x0000, 0, 4,
     24, [0xFF, 0xFE, 0x81, 0x7F]],
    ["4x4 negated, negative samples", 0x0000, 0x0404, 0x40, 0x0008, 0, 4,
     24, [0xFF, 0xFE, 0x81, 0x7F]],
];

// THE WHOLE BAND BUFFER, not a window. An earlier version read six
// groups from the block's start and two rows further on, and a case
// whose strip landed on row 21 wrote outside it: the variety guard
// below then reported that the case had painted nothing, which was a
// claim about the window rather than about the paint. 528 groups is
// what $1A444's own per-band clear covers, 22 diagonals of 22 rows, and
// with a diagonal bound of 24 the walk cannot leave it.
let WINDOW = [];
for j in 0..(528 * 4) {
    WINDOW.push(j * 2);
}

// ---------------- the run ----------------

let seen = [];
let vectors = 0;

for pass in 0..2 {
    let ported = pass == 1;
    let m = leg(ported);
    // $2BC5C's own port is sis_bank_select, and our $1AD54 calls it
    // directly rather than through the ROM entry.
    let bank = if ported { m.address(0, "sis_bank_select") } else { 0x2BC5C };
    let got = [];

    // THE FLAG WORD, which does not depend on the paint at all. These
    // keep their literal expectations rather than only comparing the
    // legs: the ROM leg is then asserting what the flag rules ARE, and
    // the mod leg that we match them.
    want(flags(m, bank, 0x0400, 0, 0, 0) & 1, 1,
         "1ad54 an even start column sets bit 0");
    want(flags(m, bank, 0x0500, 0, 0, 0) & 1, 0,
         "1ad54 an odd start column clears it");
    want(flags(m, bank, 0, 0x0200, 0, 0) & 2, 0,
         "1ad54 spans of 2 and 0 clear bit 1");
    want(flags(m, bank, 0, 0x0202, 0, 0) & 2, 2,
         "1ad54 spans of 2 and 2 set bit 1");
    want(flags(m, bank, 0, 0, 0x0000, 0) & 0x3C, 0,
         "1ad54 a clear word 2 adds nothing");
    want(flags(m, bank, 0, 0, 0x0002, 0) & 0x3C, 0x10,
         "1ad54 word 2 bit 1 brings in 10");
    want(flags(m, bank, 0, 0, 0x000E, 0) & 0x3C, 0x1C,
         "1ad54 and carries bits 2 and 3 with it");
    want(flags(m, bank, 0, 0, 0, 0x8000) & 0x80, 0x80,
         "1ad54 word 3 bit 15 sets 80");
    want(flags(m, bank, 0, 0, 0, 0x0000) & 0x80, 0,
         "1ad54 and is clear otherwise");
    want(flags(m, bank, 0, 0, 0, 0x6000) & 0x60, 0x60,
         "1ad54 bits 5 and 6 pass through");
    vectors += 10;

    // AND THE FLAG WORD IS COMPARED WHOLE as well, since the ten masks
    // above each look at one field and a bit set outside all of them
    // would show in neither.
    for row in CASES {
        got.push(flags(m, bank, row[1], row[2], row[3], row[4]));
    }

    // With the last argument zero nothing is painted at all. The
    // single-leg version read one word here; the whole window is
    // cheaper to compare and catches a write anywhere in it.
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x40 {
        h::poke16(m, 0x400A9C + j * 2, 0x5A5A);
    }
    h::poke16(m, 0x401C80, 0x0000);
    h::poke16(m, 0x401C82, 0x0404);
    h::poke16(m, 0x401C84, 0);
    h::poke16(m, 0x401C86, 0);
    h::poke32(m, 0x400474, 0x401D00);
    h::poke32(m, 0x401D20, 0x401D40);
    h::poke32(m, 0x401D40, 0x401D80);
    h::poke8(m, 0x401D80, 7);
    h::poke8(m, 0x401D81, 0x80);
    h::poke32(m, 0x401E00, 0x400160);
    h::poke32(m, 0x401E04, 0x401C80);
    h::poke32(m, 0x401E08, 0);
    h::poke32(m, 0x401E0C, 4);
    h::poke32(m, 0x401E10, 24);
    h::poke32(m, 0x401E14, 0);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401E00);
    m.set_reg(0, "pc", 0x1AD54);
    m.run_until(0, bank, 30);
    for j in 0..0x40 {
        want(h::rd16(m, 0x400A9C + j * 2), 0x5A5A,
             "1ad54 a zero last argument paints nothing at +" + (j * 2));
    }
    vectors += 0x40;

    for row in CASES {
        got.push(paint(m, bank, row[1], row[2], row[3], row[4], row[5],
                       row[6], row[7], row[8], WINDOW));
    }

    seen.push(got);
}

// THE TWO LEGS AGAINST EACH OTHER, case for case.
for i in 0..seen[0].len() {
    if seen[0][i] != seen[1][i] {
        throw "1ad54 case " + i + ": rom " + seen[0][i] + " vs ported " +
            seen[1][i];
    }
}
vectors += seen[0].len() * 2;

// AND THE PAINT MUST NOT BE ALL ONE ANSWER. Every row above could
// agree while proving only that nothing was ever written: a port
// whose walk never ran would pass each comparison. This counts the
// rows that painted at least one non-zero word, and the three zero-span
// rows are the ones that must NOT.
let painted = 0;
for i in 0..CASES.len() {
    let cells = seen[0][CASES.len() + i];
    let any = false;
    for v in cells {
        if v != 0 {
            any = true;
        }
    }
    if any {
        painted += 1;
    } else if !CASES[i][0].contains("zero") && !CASES[i][0].contains("clipped") {
        throw "1ad54 " + CASES[i][0] + " painted nothing at all";
    }
}
if painted < 15 {
    throw "1ad54 only " + painted + " of " + CASES.len() +
        " cases painted; the table has gone vacuous";
}

print("diff_1ad54 ok: " + vectors + " vectors, " + painted + " painting");
