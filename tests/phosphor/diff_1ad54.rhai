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

import "mach" as h;

const REC = 0x401100;
const CELLS = 0x400A9C;
const LVLREC = 0x400474;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Stage the four header words and enter, stopping at $2BC5C to
// read the flag word it is handed.
fn flags(m, w0, w1, w2, w3) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke16(m, 0x401100, w0);
    h::poke16(m, 0x401102, w1);
    h::poke16(m, 0x401104, w2);
    h::poke16(m, 0x401106, w3);
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, 0x401100);   // the header
    h::poke32(m, 0x401288, 0);          // param_2
    h::poke32(m, 0x40128C, 0);          // param_3
    h::poke32(m, 0x401290, 0);          // param_4
    h::poke32(m, 0x401294, 0);          // param_5: no painting
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1AD54);
    m.run_until(0, 0x2BC5C, 30);
    let sp = m.regs(0)["A7"];
    h::rd32(m, sp + 4)
}

// ---------------- the flag word ----------------

// An even start column sets bit 0; an odd one clears it.
want(flags(m, 0x0400, 0, 0, 0) & 1, 1, "1ad54 an even start column sets bit 0");
want(flags(m, 0x0500, 0, 0, 0) & 1, 0, "1ad54 an odd start column clears it");
vectors += 2;

// Bit 1 follows bit 2 of the two spans added together.
want(flags(m, 0, 0x0200, 0, 0) & 2, 0, "1ad54 spans of 2 and 0 clear bit 1");
want(flags(m, 0, 0x0202, 0, 0) & 2, 2, "1ad54 spans of 2 and 2 set bit 1");
vectors += 2;

// Word 2's bit 1 brings in $10 plus its bits 2 and 3.
want(flags(m, 0, 0, 0x0000, 0) & 0x3C, 0, "1ad54 a clear word 2 adds nothing");
want(flags(m, 0, 0, 0x0002, 0) & 0x3C, 0x10,
     "1ad54 word 2 bit 1 brings in 10");
want(flags(m, 0, 0, 0x000E, 0) & 0x3C, 0x1C,
     "1ad54 and carries bits 2 and 3 with it");
vectors += 3;

// Word 3's high byte: bit 7 sets $80, bits 5 and 6 pass through.
want(flags(m, 0, 0, 0, 0x8000) & 0x80, 0x80, "1ad54 word 3 bit 15 sets 80");
want(flags(m, 0, 0, 0, 0x0000) & 0x80, 0, "1ad54 and is clear otherwise");
want(flags(m, 0, 0, 0, 0x6000) & 0x60, 0x60, "1ad54 bits 5 and 6 pass through");
vectors += 3;

// ---------------- the paint ----------------

// With the last argument zero nothing is painted at all.
h::budget(m, 1);
h::arm_trap(m);
for j in 0..0x40 {
    h::poke16(m, 0x400A9C + j * 2, 0x5A5A);
}
h::poke16(m, 0x401100, 0x0000);
h::poke16(m, 0x401102, 0x0101);
h::poke16(m, 0x401104, 0);
h::poke16(m, 0x401106, 0);
h::poke32(m, 0x401280, 0x400160);
h::poke32(m, 0x401284, 0x401100);
h::poke32(m, 0x401288, 0);
h::poke32(m, 0x40128C, 0);
h::poke32(m, 0x401290, 0x40);
h::poke32(m, 0x401294, 0);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", 0x1AD54);
m.run_until(0, 0x2BC5C, 30);
want(h::rd16(m, 0x400A9C + 4), 0x5A5A,
     "1ad54 a zero last argument paints nothing");
vectors += 1;

// With it non-zero, a one-cell run paints. The height stream comes
// from the level record's +$20, which is a table of pointers.
fn paint(m, w0, w1, w2, w3, p2, p3, p4, sample) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..0x100 {
        h::poke16(m, 0x400A9C + j * 2, 0);
    }
    h::poke16(m, 0x401100, w0);
    h::poke16(m, 0x401102, w1);
    h::poke16(m, 0x401104, w2);
    h::poke16(m, 0x401106, w3);
    // level record -> +$20 -> a table of stream pointers.
    // ABOVE the stack top: $1AD54 links a 28-byte frame, so with a
    // stack of $401280 its locals cover $401260-$40127B and would
    // sit on anything staged there.
    h::poke32(m, 0x400474, 0x401400);
    h::poke32(m, 0x401420, 0x401440);     // record + $20
    h::poke32(m, 0x401440, 0x401460);     // stream 0
    h::poke8(m, 0x401460, sample);
    h::poke8(m, 0x401461, 0x80);          // the wrap sentinel
    h::poke32(m, 0x401280, 0x400160);
    h::poke32(m, 0x401284, 0x401100);
    h::poke32(m, 0x401288, p2);
    h::poke32(m, 0x40128C, p3);
    h::poke32(m, 0x401290, p4);
    h::poke32(m, 0x401294, 1);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1AD54);
    m.run_until(0, 0x2BC5C, 60);
}

// A single cell at column 0, row 0, span 1x1, base height 0,
// stream sample 7, direction 0. It is both the first column and
// the first row of its run, so only the +4 word takes the value.
paint(m, 0x0000, 0x0101, 0, 0, 0, 0, 0x40, 7);
want(h::rd16(m, 0x400A9C + 4), 7, "1ad54 paints the start cell's word");
want(h::rd16(m, 0x400A9C + 0), 0, "1ad54 and leaves the other three");
want(h::rd16(m, 0x400A9C + 2), 0, "1ad54 and the one at +2");
want(h::rd16(m, 0x400A9C + 6), 0, "1ad54 and the one at +6");
vectors += 4;

// The base height in word 2 is added to every sample.
paint(m, 0x0000, 0x0101, 100, 0, 0, 0, 0x40, 7);
want(h::rd16(m, 0x400A9C + 4), 107, "1ad54 adds word 2 to the sample");
vectors += 1;

// Bit 3 of word 3's low byte negates the sample before the add.
paint(m, 0x0000, 0x0101, 100, 0x0008, 0, 0, 0x40, 7);
want(h::rd16(m, 0x400A9C + 4), 93, "1ad54 bit 3 negates the sample");
vectors += 1;

// A two-by-one run with a skew of 1 brings both cells into range,
// and the far column takes +2 where the start corner took +4. That
// is the quadrant rule being exercised rather than assumed; a skew
// of 0 maps the far cell to row -1 and drops it.
paint(m, 0x0000, 0x0201, 0, 0, 0, 1, 0x40, 7);
want(h::rd16(m, 0x400A9C + 8 + 4), 7,
     "1ad54 a 2x1 run paints the start corner at +4");
want(h::rd16(m, 0x400A9C + 176 + 2), 7, "1ad54 and the far column at +2");
want(h::rd16(m, 0x400A9C + 176 + 4), 0,
     "1ad54 and not the far column's +4");
vectors += 3;

paint(m, 0x0000, 0x0201, 0, 0, 0, 0, 0x40, 7);
want(h::rd16(m, 0x400A9C + 176 + 2), 0, "1ad54 a skew of 0 drops the far cell");
vectors += 1;

print("diff_1ad54 ok: " + vectors + " vectors");
