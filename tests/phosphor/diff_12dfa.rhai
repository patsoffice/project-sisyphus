// diff_12dfa.rhai - ROM-vs-C differential for the $12DFA band
// crossing, ported as sis_drive_scroll in src/drive.c. Stages the level cell, the drive
// slots, and the request cells, calls the entry, then
// asserts the planted records and the swept drive slots.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12dfa.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte and long the routine reads. The level and entry
// tables stay live ROM: level 0 opens with nine (0, 0x0D)
// entries and level 1 with a single (0x0D, 0x28) entry,
// so the R0 and R1 cases plant through them while R2 and
// R3 use non-straddling classes that plant nothing. No
// level 0-1 entry carries a null pointer, so the rand
// sub-table path stays out; the model and host tests pin
// it.
//
// THE ANSWER KEY IS OUR TABLE, NOT ATARI'S. Both exist: $1DEC0 and
// $1DED8 still hold Atari's copies, and tools/scriptgen.py generates
// sis_script_levels and sis_script_subtabs from them, whose entries
// point into our decoded stream rather than $1D40C. The port indexes
// the arrays, so it plants OUR pointer, and reading Atari's long as
// the expected value compares two addresses for the same script. $12DFA TAKES TWO LONG ARGUMENTS, the scroll position before the
// move and after it, and reads only the low BYTE of each: the header
// here used to say it took none, which was wrong about the file's own
// call_12dfa below.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $12DFA is substituted, so the entry
// patch has to be in the image under test. The four groups below were
// green against Atari's own code first, which is what makes them a
// reading of the ROM rather than of the port.
let m = open_lenient("marblemadness", "build/romset-mod");

// Clear the 25 drive slots and the 25 table records.
fn clear_tables(m) {
    for k in 0..25 {
        let s = 0x400A9C + k * 0x56;
        h::poke8(m, s + 0x18, 0);
        h::poke32(m, s + 0x3A, 0);
        let r = h::rd32(m, 0x1F016 + k * 4);
        h::poke8(m, r + 0x18, 0);
    }
}

// Call the $12DFA entry with the class pair.
fn call_12dfa(m, c1, c2) {
    h::plant(m, 0x401280, 0x12DFA, "12dfa", 300, [c1, c2]);
}

m.load_elf("build/rom3.elf");
let lvltab = m.address(0, "sis_script_levels");
let subtab = m.address(0, "sis_script_subtabs");

h::arm_trap(m);

// R0: level 0 plants the nine straddling entries.
// Entry bytes are (0, 0x0D), so c2 must equal 0x0D.
clear_tables(m);
h::poke16(m, 0x400394, 0);
m.write_bytes(0, 0x4003BC, [0xFF]);
h::poke32(m, 0x400974, 0x999);
h::poke8(m, 0x40075C, 5);
call_12dfa(m, 0x16, 0x0D);
let tab0 = h::rd32(m, lvltab);
for k in 0..9 {
    let r = h::rd32(m, 0x1F016 + k * 4);
    if h::rd32(m, r + 0x3A) != h::rd32(m, tab0 + k * 6 + 2) {
        throw "r0: want entry pointer planted";
    }
    if m.read(0, r + 0x18) != 1 {
        throw "r0: want record live";
    }
    if m.read(0, r + 0x1A) != 3 {
        throw "r0: want record woken";
    }
}
if h::rd32(m, 0x400974) != 0x999 {
    throw "r0: want request kept";
}
if m.read(0, 0x40075C) != 5 {
    throw "r0: want count kept";
}
print("r0 ok");

// R1: level 1 plants its single straddling entry.
clear_tables(m);
h::poke16(m, 0x400394, 1);
m.write_bytes(0, 0x4003BC, [0xFF]);
h::poke32(m, 0x400974, 0x999);
h::poke8(m, 0x40075C, 5);
call_12dfa(m, 0x29, 0x0D);
let tab1 = h::rd32(m, lvltab + 4);
let r1 = h::rd32(m, 0x1F016);
if h::rd32(m, r1 + 0x3A) != h::rd32(m, tab1 + 2) {
    throw "r1: want entry pointer planted";
}
if m.read(0, r1 + 0x18) != 1 {
    throw "r1: want record live";
}
if m.read(0, r1 + 0x1A) != 3 {
    throw "r1: want record woken";
}
print("r1 ok");

// R2: a stale drive slot unplants through the sweep.
clear_tables(m);
h::poke16(m, 0x400394, 0);
h::poke32(m, 0x400974, 0x999);
h::poke8(m, 0x40075C, 5);
let stale = 0x400A9C + 7 * 0x56;
h::poke8(m, stale + 0x18, 1);
h::poke8(m, stale + 0x1E, 0);
let e2 = h::rd32(m, 0x1F0E2 + 1 * 4);
let e2b = m.read(0, e2);
h::poke8(m, stale + 0x1F, e2b);
h::poke8(m, stale + 0x19, m.read(0, e2 + 1));
h::poke16(m, stale + 0x52, 0x7F);
m.write_bytes(0, 0x4003BC, [0x01, 0xFF]);
h::poke32(m, 0x400974, stale);
h::poke32(m, 0x400978, 0x12345678);
call_12dfa(m, 0x7F, 0x7E);
if m.read(0, stale + 0x18) != 0 {
    throw "r2: want slot cleared";
}
if h::rd32(m, 0x400974) != 0 {
    throw "r2: want request cleared";
}
let want2 = 5;
if e2b == 6 {
    want2 = 4;
}
if m.read(0, 0x40075C) != want2 {
    throw "r2: want count ticked";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "r2: want queue shifted";
}
if m.read(0, e2) != 0 {
    throw "r2: want entry zeroed";
}
print("r2 ok");

// R3: a non-straddling class plants nothing.
clear_tables(m);
h::poke16(m, 0x400394, 1);
h::poke8(m, 0x40075C, 5);
let keep = 0x400A9C + 7 * 0x56;
h::poke8(m, keep + 0x18, 1);
h::poke16(m, keep + 0x52, 0x30);
h::poke16(m, keep + 0x54, 0x40);
call_12dfa(m, 0x7F, 0x7E);
if m.read(0, keep + 0x18) != 1 {
    throw "r3: want slot kept";
}
print("r3 ok");

// R4: THE ROLL ARM, which the header above says this file cannot
// reach. It can: level 3's list carries a null-script entry at $1E00A
// with the band ($28, $40), and $1DFD4 is the directory's fourth
// target. Crossing to $40 from $50 opens three of its entries at once,
// which is what makes this one vector cover the arm, its neighbor and
// the order between them:
//
//   ($28, $40) script 0        the roll: four records, four
//                              consecutive scripts out of ONE group
//   ($2B, $40) script $1D932   the ordinary arm
//   ($2B, $40) script $1D94A   again
//
// Every earlier entry on that level bands (0,3), (3,$1E) or ($10,$25),
// and $40 is an end of none of them, so nothing else plants.
clear_tables(m);
h::poke16(m, 0x400394, 3);
m.write_bytes(0, 0x4003BC, [0xFF]);
call_12dfa(m, 0x50, 0x40);

// The four rolled records come first, in table order.
let first = h::rd32(m, h::rd32(m, 0x1F016) + 0x3A);
let group = -1;
for i in 0..4 {
    if first == h::rd32(m, subtab + i * 16) {
        group = i;
    }
}
if group < 0 {
    throw "r4: the first planted script " + first + " is in no roll " +
        "group: $12E5E picks a 16-byte group out of $1DED8 and the " +
        "four plants read consecutive longs from it";
}
for j in 0..4 {
    let rec = h::rd32(m, 0x1F016 + j * 4);
    let want = h::rd32(m, subtab + group * 16 + j * 4);
    if h::rd32(m, rec + 0x3A) != want {
        throw "r4: rolled record " + j + " holds " +
            h::rd32(m, rec + 0x3A) + " want " + want +
            " (group " + group + "): the four plants share one group " +
            "and advance through it, they do not roll four times";
    }
    if m.read(0, rec + 0x18) != 1 {
        throw "r4: rolled record " + j + " not live";
    }
    // AND THE BAND IS STAMPED ON EVERY ONE OF THEM, sign-extended from
    // the spawn record's two bytes. A port that stamped only the first,
    // or that stamped the rolled script's own bytes, fails here.
    if h::rd16(m, rec + 0x52) != 0x28 {
        throw "r4: rolled record " + j + " band low is " +
            h::rd16(m, rec + 0x52) + " want $28";
    }
    if h::rd16(m, rec + 0x54) != 0x40 {
        throw "r4: rolled record " + j + " band high is " +
            h::rd16(m, rec + 0x54) + " want $40";
    }
}

// Then the two ordinary entries, in list order, after all four rolls.
// Entries 10 and 11 of level 3's list, read from our table for the
// reason given at the top: the port plants the pointer the array
// carries, which is into our stream and not $1D932.
let tab3 = h::rd32(m, lvltab + 3 * 4);
let after = [h::rd32(m, tab3 + 10 * 6 + 2),
             h::rd32(m, tab3 + 11 * 6 + 2)];
for j in 0..2 {
    let rec = h::rd32(m, 0x1F016 + (4 + j) * 4);
    if h::rd32(m, rec + 0x3A) != after[j] {
        throw "r4: record " + (4 + j) + " holds " +
            h::rd32(m, rec + 0x3A) + " want " + after[j] +
            ": the roll plants all four before the list moves on";
    }
    if h::rd16(m, rec + 0x52) != 0x2B {
        throw "r4: record " + (4 + j) + " band low want $2B";
    }
}
print("r4 ok");

// R5: INSIDE A BAND IS NOT ON ITS END. $12E30 and $12E34 compare the
// new position against each end and nothing between, so crossing to
// $30, which sits inside ($28, $40) and inside ($2B, $40), opens
// nothing on level 3. A port testing `lo <= now <= hi` plants three
// entries here and agrees with every other group in this file.
clear_tables(m);
h::poke16(m, 0x400394, 3);
m.write_bytes(0, 0x4003BC, [0xFF]);
call_12dfa(m, 0x50, 0x30);
for k in 0..25 {
    let rec = h::rd32(m, 0x1F016 + k * 4);
    if m.read(0, rec + 0x18) != 0 {
        throw "r5: record " + k + " was planted: $30 is inside both " +
            "bands and an end of neither";
    }
}
print("r5 ok");

// R6: AND THE BAND IS CLOSED AT ITS ENDS FOR THE OLD POSITION. $12E3E
// is a `blt` and $12E46 a `ble`, so an old position exactly ON an end
// counts as inside and the record is left alone. Crossing from $28 to
// $40 on level 3 therefore opens the two ($2B, $40) entries and NOT
// the ($28, $40) one, whose low end the old position is sitting on. A
// port using a strict `lo < was < hi` plants the roll as well, which
// lands four rolled scripts where $1D932 belongs.
clear_tables(m);
h::poke16(m, 0x400394, 3);
m.write_bytes(0, 0x4003BC, [0xFF]);
call_12dfa(m, 0x28, 0x40);
let want6 = after;
for j in 0..2 {
    let rec = h::rd32(m, 0x1F016 + j * 4);
    if h::rd32(m, rec + 0x3A) != want6[j] {
        throw "r6: record " + j + " holds " + h::rd32(m, rec + 0x3A) +
            " want " + want6[j] + ": an old position on a band's end " +
            "is inside it, so the roll entry must not plant";
    }
    if h::rd16(m, rec + 0x52) != 0x2B {
        throw "r6: record " + j + " band low want $2B";
    }
}
if m.read(0, h::rd32(m, 0x1F016 + 2 * 4) + 0x18) != 0 {
    throw "r6: a third record was planted";
}
print("r6 ok");

// R7: THE DUPLICATE CHECK IS CONSULTED. $12E22 asks $12DAE before
// planting, so an entry whose script some live record already holds is
// skipped. The last record is armed with $1D932 to leave the first
// twenty-four free, so the roll still takes 0 through 3 and the
// question is only what lands on record 4: entry 11's script when the
// check is honored, entry 10's when it is not.
//
// ARMED WITH OURS AND NOT $1D932. The check compares the entry's
// script against what a live record parked, and the port reads the
// entry from our table: armed with Atari's address the two can never
// be equal, nothing is skipped, and this case stops asking its
// question while still passing.
clear_tables(m);
h::poke16(m, 0x400394, 3);
m.write_bytes(0, 0x4003BC, [0xFF]);
let held = h::rd32(m, 0x1F016 + 24 * 4);
h::poke8(m, held + 0x18, 1);
h::poke32(m, held + 0x3A, after[0]);
call_12dfa(m, 0x50, 0x40);
let fifth = h::rd32(m, h::rd32(m, 0x1F016 + 4 * 4) + 0x3A);
if fifth != after[1] {
    throw "r7: record 4 holds " + fifth + " want " + after[1] + ": " +
        "entry 10's script is " +
        "already live on record 24, so its entry must be skipped";
}
print("r7 ok");

// R8: THE RETIRE'S LOW END IS STRICT. $12F08 is a `blt`, so a record
// is retired only when the new position has gone BELOW the end the old
// one was sitting on; arriving at the same place is not leaving it. The
// call below is one no caller makes, because $1451A returns early when
// the two positions are equal, but it is the only input that tells
// `blt` from `ble` and the ROM's comparison is what is being
// transcribed.
clear_tables(m);
h::poke16(m, 0x400394, 1);
let hold8 = h::rd32(m, 0x1F016 + 7 * 4);
h::poke8(m, hold8 + 0x18, 1);
h::poke32(m, hold8 + 0x3A, 0x5A5A5A5A);
h::poke16(m, hold8 + 0x52, 0x7F);
h::poke16(m, hold8 + 0x54, 0x40);
call_12dfa(m, 0x7F, 0x7F);
if m.read(0, hold8 + 0x18) != 1 {
    throw "r8: the record was retired: the new position equals the " +
        "end the old one was on, and `blt` wants it below";
}
print("r8 ok");

// R9: THE TWENTY-FIFTH RECORD IS IN THE RETIRE SWEEP. $12F38 compares
// the index against $19, so the last record is tested and the loop ends
// after it. Every other group here arms a record at index 7 or below,
// or arms 24 for the duplicate check in phase ONE, so a port whose
// sweep stopped one record short passed all of them. The record at
// index 24 is $4012AC, which is $400A9C plus 24 times $56: the pointer
// table and the contiguous array name the same record, which is what
// lets this group arm it through one and watch the other walk it.
clear_tables(m);
h::poke16(m, 0x400394, 1);
let last9 = h::rd32(m, 0x1F016 + 24 * 4);
if last9 != 0x400A9C + 24 * 0x56 {
    throw "r9: drivetab[24] is " + last9 + ", not the array's last " +
        "record: the two walks do not agree and this group proves " +
        "nothing about the sweep";
}
h::poke8(m, last9 + 0x18, 1);
h::poke32(m, last9 + 0x3A, 0x5A5A5A5A);
h::poke16(m, last9 + 0x52, 0x7F);
h::poke16(m, last9 + 0x54, 0x40);
call_12dfa(m, 0x7F, 0x7E);
if m.read(0, last9 + 0x18) != 0 {
    throw "r9: the twenty-fifth record was not retired, so the sweep " +
        "is not reaching it";
}
print("r9 ok");
