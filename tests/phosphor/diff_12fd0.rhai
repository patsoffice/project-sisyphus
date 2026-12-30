// diff_12fd0.rhai - ROM-vs-C differential for the $12FD0
// drive tick, ported as sis_drive_tick. Stages the level
// and flag cells, the
// player slots, the record table, and the 25 drive slots,
// calls the entry, then asserts the plant, the copy, and
// the drive countdown. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12fd0.rhai \
//     --machine marblemadness <roms>
//
// No boot is
// needed or wanted: each case re-pokes every cell the
// routine reads (the state and count words, the flag
// bytes, the examined player slots, the record +0x18
// bytes, and the drive slots). The drive slots take the
// two ROM-verified quiet paths: +0x18 clear returns at
// once, and the mode-0 countdown with +0x1E set ticks
// +0x1C down and returns before any table call, so the
// script pins the helper without staging the driver
// tables.
//
// WHAT IT CALLS THE CELL AT $400394 WAS WRONG. The header
// said "state" throughout, which is the reading that stood
// for months before $400394 turned out to be the LEVEL,
// zero based. The staging is unchanged: a 2 there is level
// 2 either way, and the scan runs on that course alone. D0 is not asserted: it carries the planter
// residue on the hit path and -1 on a miss, both dead at
// every caller, and the C port is void. $12FD0 takes no
// arguments.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $12FD0 is substituted, so
// the entry patch has to be in the image under test; the
// dormant version of this script took the machine `m` from
// --machine, which is the stock set and compares Atari's
// code with itself.
let m = open_lenient("marblemadness", "build/romset-mod");

// Stage the 25 drive slots: all dead except the keep-th,
// which takes the mode-0 countdown shape.
// $1D854 IS ATARI'S COPY. tools/scriptgen.py decodes the stream into
// sis_scripts, and sis_script_plant points 22 bytes into the script at
// $1D83E inside it, so the port plants that and not the literal. Both
// hold the same bytes, which is why only a pointer comparison such as
// the ones below can tell them apart.
m.load_elf("build/rom3.elf");
const PLANT = h::rd32(m, m.address(0, "sis_script_plant"));

fn stage_drives(m, keep) {
    for k in 0..25 {
        let s = 0x400A9C + k * 0x56;
        h::poke8(m, s + 0x18, 0);
    }
    if keep >= 0 {
        let s = 0x400A9C + keep * 0x56;
        h::poke8(m, s + 0x18, 1);
        h::poke8(m, s + 0x1F, 0);
        h::poke8(m, s + 0x1A, 0);
        h::poke16(m, s + 0x1C, 5);
        h::poke8(m, s + 0x1E, 1);
    }
}

// Call the $12FD0 entry.
fn call_12fd0(m) {
    h::plant(m, 0x401280, 0x12FD0, "12fd0", 300, []);
}

h::arm_trap(m);

// H0: state 0 skips the scan; drives still run.
h::poke16(m, 0x400394, 0);
h::poke16(m, 0x400396, 2);
h::poke8(m, 0x40075C, 0);
stage_drives(m, 24);
for k in 0..66 {
    h::poke16(m, 0x40076E + k * 2, 0xBBBB);
}
call_12fd0(m);
if h::rd16(m, 0x400A9C + 24 * 0x56 + 0x1C) != 4 {
    throw "h0: want countdown 4";
}
if m.read(0, 0x400A9C + 0x18) != 0 {
    throw "h0: want dead slot kept";
}
print("h0 ok");

// H1: a qualifying slot plants, the copy runs, drives run.
// The records ARE the drive slots, so one coherent staging
// covers both: uniform mode-0 no-op drives, record 2 left
// clear as the free record, slot 24 counting down.
h::poke16(m, 0x400394, 2);
h::poke16(m, 0x400396, 2);
h::poke8(m, 0x400018 + 0x18, 1);
h::poke8(m, 0x400018 + 0x1B, 10);
h::poke8(m, 0x400018 + 0xE2 + 0x18, 0);
h::poke8(m, 0x40075E, 1);
h::poke8(m, 0x40075C, 1);
for k in 0..25 {
    let s = 0x400A9C + k * 0x56;
    h::poke8(m, s + 0x18, 1);
    h::poke8(m, s + 0x1F, 0);
    h::poke8(m, s + 0x1A, 0);
    h::poke16(m, s + 0x1C, 0);
    h::poke8(m, s + 0x1E, 1);
}
h::poke8(m, 0x400A9C + 2 * 0x56 + 0x18, 0);
h::poke16(m, 0x400A9C + 24 * 0x56 + 0x1C, 5);
call_12fd0(m);
let h1rec = h::rd32(m, 0x1F016 + 2 * 4);
if h::rd32(m, h1rec + 0x3A) != global::PLANT {
    throw "h1: want sis_script_plant, got " + h::rd32(m, h1rec + 0x3A);
}
// No +0x1A assert: the drive walk below re-dispatches the
// planted record through mode 3, which owns +0x1A from
// there. The model and the C test pin +0x1A at plant time.
if h::rd16(m, 0x40076E) != h::rd16(m, 0x1D370) {
    throw "h1: want copy first";
}
if h::rd16(m, 0x400A9C + 24 * 0x56 + 0x1C) != 4 {
    throw "h1: want countdown 4";
}
print("h1 ok");

// H2: the wrong class skips the plant, the clear flag
// skips the copy, drives still run. No record is clear,
// so the planter stays out.
h::poke16(m, 0x400394, 2);
h::poke16(m, 0x400396, 2);
h::poke8(m, 0x400018 + 0x18, 1);
h::poke8(m, 0x400018 + 0x1B, 5);
h::poke8(m, 0x400018 + 0xE2 + 0x18, 0);
h::poke8(m, 0x40075E, 1);
h::poke8(m, 0x40075C, 0);
for k in 0..25 {
    let s = 0x400A9C + k * 0x56;
    h::poke8(m, s + 0x18, 1);
    h::poke8(m, s + 0x1F, 0);
    h::poke8(m, s + 0x1A, 0);
    h::poke16(m, s + 0x1C, 0);
    h::poke8(m, s + 0x1E, 1);
    h::poke32(m, s + 0x3A, 0x12345678);
}
for k in 0..66 {
    h::poke16(m, 0x40076E + k * 2, 0xBBBB);
}
h::poke16(m, 0x400A9C + 24 * 0x56 + 0x1C, 5);
call_12fd0(m);
let h2rec = h::rd32(m, 0x1F016 + 2 * 4);
if h::rd32(m, h2rec + 0x3A) != 0x12345678 {
    throw "h2: want sentinel kept";
}
if h::rd16(m, 0x40076E) != 0xBBBB {
    throw "h2: want copy kept";
}
if h::rd16(m, 0x400A9C + 24 * 0x56 + 0x1C) != 4 {
    throw "h2: want countdown 4";
}
print("h2 ok");

// H3 TO H6 CLOSE FOUR GAPS THE DORMANT SCRIPT HAD, each
// found by breaking the port and watching these three cases
// pass anyway. H0 to H2 between them never staged a
// qualifying slot on the wrong level, never staged region 9,
// never staged the flag clear with everything else right,
// and never had two slots match at once, so dropping the
// level gate, taking region 10 alone, dropping the flag test
// and dropping the `break` ALL PASSED.

// Stage both slots and the plant records for a scan case:
// `regions` gives each slot's +$1B, `flag` sis_ram_75e, and
// records 2 and 3 are left clear as the two free ones.
fn stage_scan(m, level, regions, flag) {
    h::poke16(m, 0x400394, level);
    h::poke16(m, 0x400396, 2);
    h::poke8(m, 0x40075E, flag);
    h::poke8(m, 0x40075C, 0);
    for k in 0..2 {
        h::poke8(m, 0x400018 + k * 0xE2 + 0x18, 1);
        h::poke8(m, 0x400018 + k * 0xE2 + 0x1B, regions[k]);
    }
    for k in 0..25 {
        let s = 0x400A9C + k * 0x56;
        h::poke8(m, s + 0x18, 1);
        h::poke8(m, s + 0x1F, 0);
        h::poke8(m, s + 0x1A, 0);
        h::poke16(m, s + 0x1C, 0);
        h::poke8(m, s + 0x1E, 1);
        h::poke32(m, s + 0x3A, 0x12345678);
    }
    h::poke8(m, 0x400A9C + 2 * 0x56 + 0x18, 0);
    h::poke8(m, 0x400A9C + 3 * 0x56 + 0x18, 0);
    h::arm_trap(m);
}

fn planted(m, which) {
    let rec = h::rd32(m, 0x1F016 + which * 4);
    return h::rd32(m, rec + 0x3A) == global::PLANT;
}

// H3: THE LEVEL GATE HOLDS. Everything a match needs, on
// level 0: no plant. Dropping the gate fails here.
stage_scan(m, 0, [10, 10], 1);
call_12fd0(m);
if planted(m, 2) {
    throw "h3: the scan ran on level 0";
}
print("h3 ok");

// H4: REGION 9 QUALIFIES TOO. $13004 is the second of the
// two compares and no earlier case reached it, so taking
// region 10 alone passed every one of them.
//
// BOTH SLOTS ARE 9 AND THE FIRST TRY HAD [9, 10], which
// still passed with region 10 taken alone: the second slot
// matched and planted, and this case only asks whether a
// plant happened. A case for one arm has to leave the other
// arm unreachable.
stage_scan(m, 2, [9, 9], 1);
call_12fd0(m);
if !planted(m, 2) {
    throw "h4: region 9 did not plant";
}
print("h4 ok");

// H5: THE FLAG BLOCKS THE MATCH. $12FF2 tests sis_ram_75e
// between the status and the region, and with it clear a
// slot that matches on both sides must not plant.
stage_scan(m, 2, [10, 10], 0);
call_12fd0(m);
if planted(m, 2) {
    throw "h5: the scan ran with sis_ram_75e clear";
}
print("h5 ok");

// H6: THE FIRST MATCH STOPS THE SCAN. $1301A branches past
// the rest of the loop, so two qualifying slots plant ONCE.
// Both free records are staged, and the second must still be
// clear afterwards.
stage_scan(m, 2, [10, 10], 1);
call_12fd0(m);
if !planted(m, 2) {
    throw "h6: the first match did not plant";
}
if planted(m, 3) {
    throw "h6: the second slot planted too, so the scan did not stop";
}
print("h6 ok");

print("diff_12fd0: 7 cases ok - the level 2 plant scan, the " +
      "record pass and the 25 drive steps, each case staging " +
      "every cell the routine reads, and four of them written " +
      "against a break of the port that the first three missed");
