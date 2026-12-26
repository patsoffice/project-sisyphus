// diff_199d6.rhai - ROM-vs-C differential for the $199D6 mini
// projection, ported as sis_mini_project. Stages a record's two
// world axes and its ground, calls the entry, then asserts the
// packed column and row and the two published axes. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_199d6.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is needed or
// wanted: every case pokes all three inputs plus $40097E, which is
// the only cell the routine reads that is not in the record.
//
// THE COLUMN IS A DIFFERENCE AND THE ROW IS HALF A SUM, which is
// what tells the two halves of the packed long apart. A port that
// exchanged them passes any case whose column and row happen to
// agree, so every case below keeps them apart on purpose.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");

// Record 3 of sis_minirec, far enough in that a port walking from
// the array head would read zeros instead.
// Rhai functions do not see a top-level const, so the address is
// passed in rather than closed over.
let rec = 0x401890 + 3 * 0x28;

fn stage(m, REC, x, y, g, h97e) {
    for i in 0..0x28 {
        h::poke8(m, REC + i, 0);
    }
    h::poke16(m, REC + 0x0C, x);
    h::poke16(m, REC + 0x10, y);
    h::poke16(m, REC + 0x14, g);
    h::poke16(m, 0x40097E, h97e);
    h::poke16(m, 0x400690, 0xDEAD);
    h::poke16(m, 0x400692, 0xBEEF);
}

// The two halves, read as UNSIGNED words so the expected values
// below can be written as the sixteen bits the ROM stores. Rhai
// has no negative hex literal, and spelling a wrapped word in
// decimal is how the signs below went wrong twice.
fn want(m, REC, name, col, row) {
    let got_c = h::rd16(m, REC + 0x20);
    let got_r = h::rd16(m, REC + 0x22);
    if got_c != col {
        throw name + ": want col " + col + ", got " + got_c;
    }
    if got_r != row {
        throw name + ": want row " + row + ", got " + got_r;
    }
}

h::arm_trap(m);

// P1: THE PLAIN CASE, with four inputs that are all different and
// a column and a row that differ from each other.
//   col = y - x + $88  = $0200 - $0100 + $88 = $0188
//   row = h97e + g + $54 - ((x + y) >> 1)
//       = $0010 + $0020 + $54 - $0180 = -$00FC, ie $FF04
stage(m, rec, 0x0100, 0x0200, 0x0020, 0x0010);
h::plant(m, 0x401280, 0x199D6, "199d6", 30, [rec]);
want(m, rec, "p1", 0x0188, 0xFF04);
// AND THE TWO AXES ARE PUBLISHED, which the sentinels above make
// readable: $400690 and $400692 are what every heightfield query
// takes, and $1912C leaves them holding the last mini it stepped.
if h::rd16(m, 0x400690) != 0x0100 {
    throw "p1: want pub_x published";
}
if h::rd16(m, 0x400692) != 0x0200 {
    throw "p1: want pub_y published";
}
print("p1 ok");

// P2: THE AXES THE OTHER WAY ROUND, so the column's sign flips.
// A port that computed x - y passes p1 only if it also inverted
// the row, and this case fails it on its own.
//   col = $0100 - $0200 + $88 = -$0078, ie $FF88
stage(m, rec, 0x0200, 0x0100, 0x0020, 0x0010);
h::plant(m, 0x401280, 0x199D6, "199d6", 30, [rec]);
want(m, rec, "p2", 0xFF88, 0xFF04);
print("p2 ok");

// P3: AN ODD NEGATIVE SUM, where `asr.l #1` and a C divide part
// ways. x + y = -3, which asr takes to -2 and a divide to -1, so
// the row differs by one between them.
//   col = -2 - -1 + $88 = $87
//   row = 0 + 0 + $54 - (-2) = $56
stage(m, rec, 0xFFFF, 0xFFFE, 0x0000, 0x0000);
h::plant(m, 0x401280, 0x199D6, "199d6", 30, [rec]);
want(m, rec, "p3", 0x0087, 0x0056);
print("p3 ok");

// P4: THE GROUND AND $40097E ENTER THE ROW AND NOT THE COLUMN.
// Both move here with the axes held still, so a port that fed
// either into the column fails, and one that dropped either fails
// too.
//   col = $0040 - $0040 + $88 = $88
//   row = $0100 + $0200 + $54 - $0040 = $0314
stage(m, rec, 0x0040, 0x0040, 0x0200, 0x0100);
h::plant(m, 0x401280, 0x199D6, "199d6", 30, [rec]);
want(m, rec, "p4", 0x0088, 0x0314);
print("p4 ok");

// P5: THE SUM OVERFLOWS A WORD AND THE SHIFT BRINGS IT BACK.
// $7000 + $7000 is $E000, which is negative as a word and
// positive as the long the ROM adds; the shift returns $7000,
// inside a word again. A port that added as words gets -$1000.
//   col = $7000 - $7000 + $88 = $88
//   row = 0 + 0 + $54 - $7000 = -$6FAC, ie $9054
stage(m, rec, 0x7000, 0x7000, 0x0000, 0x0000);
h::plant(m, 0x401280, 0x199D6, "199d6", 30, [rec]);
want(m, rec, "p5", 0x0088, 0x9054);
print("p5 ok");

// P6: AND THE WHOLE recORD BUT THOSE THREE FIELDS IS LEFT ALONE.
// Every byte is $5A here except the three inputs and the four the
// answer occupies, so a port that cleared the record, or wrote
// its answer at the wrong offset, shows up as a changed byte.
for i in 0..0x28 {
    h::poke8(m, rec + i, 0x5A);
}
h::poke16(m, rec + 0x0C, 0x0100);
h::poke16(m, rec + 0x10, 0x0200);
h::poke16(m, rec + 0x14, 0x0020);
h::poke16(m, 0x40097E, 0x0010);
h::plant(m, 0x401280, 0x199D6, "199d6", 30, [rec]);
want(m, rec, "p6", 0x0188, 0xFF04);
for i in 0..0x28 {
    if i >= 0x0C && i < 0x16 { continue; }
    if i >= 0x20 && i < 0x24 { continue; }
    if m.read(0, rec + i) != 0x5A {
        throw "p6: byte +$" + i + " of the record was written";
    }
}
print("p6 ok");

print("199d6 ok: 6 vectors");
