// diff_13068.rhai - ROM-vs-C differential for the $13068
// publish-request driver. Pokes a scratch slot plus the
// live countdown pointer tables, calls the entry with
// the slot argument, then asserts the countdown cells,
// the slot words, and the request plants. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13068.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS build/romset-mod ITSELF rather than taking the
// machine --machine binds, which is the stock set:
// $13068 is substituted, so the plant at that address
// reaches the entry patch and our C. Opening the stock
// set here would compare Atari's code with itself, which
// is what this script did while it was dormant and what
// gave every group below its expected values.
//
// No boot is needed or wanted: reset RAM is the clean
// slate. The stack sits at $401280, clear of the live
// slots (see diff_17934.rhai). $13068 takes the slot long
// at (SP+4). Every case re-pokes each byte the driver
// reads: the countdown bytes and pointers, the flag and
// fold cells, the request plants, the slot
// id/mode/flavor/counter bytes, the cursors, and the
// scratch scripts.
//
// THE LOGICAL SHIFT IN THE FOLD IS UNOBSERVABLE from
// here, and no group pretends otherwise. $1326A and
// $1326E shift the pointer difference right by three
// with `lsr`, and $13272 stores the result as a WORD
// before the multiply: an `asr` differs from an `lsr` by
// exactly 2^29, whose low sixteen bits are zero, so the
// two cannot be told apart at any input. The truncation
// itself is what the fold group checks.
//
// All vectors avoid the live table reads: request ids
// other than 1/2 skip the plants, flavors other than 6
// and 3 skip the emitter and the award push, and the 6
// arm runs with a no-op emitter row. The emitter and
// award arms stay host-tested (see the T1a suite and
// the coverage note in the C tests).

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

m.load_elf("build/rom3.elf");

// THE EMPTY FRAME LIST IS OURS, so what $13068 plants in the cursor
// fields is the array's address and not $20C14. Resolved from the ELF
// rather than written out, because a literal would pass only until the
// next link moved it. It has to come AFTER the load above: asking for a
// symbol first reports no ELF loaded, which reads like a missing load
// rather than a misplaced lookup.
let empty = m.address(0, "sis_animempty");
// EVERY CURSOR AND EXPECTED VALUE BELOW NAMES OUR ARRAY. These were
// Atari's addresses; the port reads the C arrays, so a cursor into
// Atari's copy points where nothing looks.
let c_driveanim1 = m.address(0, "sis_driveanim1");
let c_driveanim2 = m.address(0, "sis_driveanim2");
let c_driveanim3 = m.address(0, "sis_driveanim3");
// THE CURSORS MUST NAME OUR ARRAYS. These were Atari's addresses
// $21216, $2127A and $212C6, three drive-animation cursors. The
// port reads the C arrays, so a cursor into Atari's copy points
// where nothing looks.
let drive1 = m.address(0, "sis_driveanim1") + 0x18;
let drive2 = m.address(0, "sis_driveanim2") + 0x0C;
let drive3 = m.address(0, "sis_driveanim3") + 0x14;

// THE MAP KNOWS WHERE THESE CELLS ARE. A row that spells $40045C says
// nothing about which cell that is, and a cell that moves leaves the row
// reading whatever took its place; build/memmap.rhai is the CELLS
// table's own face, so the base is the map's business and the offset is
// what this file is describing.
import "../../build/memmap" as mm;

// AND THE FIXTURES BELOW ARE BORROWED, not invented. Every one of them
// lands inside a mapped cell: $13068 reads neither the marble records
// nor the second player slot, so this row stages its lists and cursors
// in those bytes and the routine never notices. Naming the cell is what
// says WHICH memory is being borrowed, which is the thing a reader of
// this file needs and a bare $400A30 does not give.
//
// sis_marbrec and sis_slots are still raw cells, with no C declaration
// to take a field name from, so the offsets stay numbers here. When
// either is recovered these become a record and a field.
const TRAP = mm::at().sis_slots + 0xE2 + 0x66;
const STK = mm::at().sis_driverec + 0x7E4;
const SLOT = mm::at().sis_rlinks + 0x92;
const CUR1 = mm::at().sis_marbrec + 0x5C;
const CUR2 = mm::at().sis_marbrec + 0x6C;
const C4A = mm::at().sis_marbrec + 0x7C;
const C46 = mm::at().sis_marbrec + 0x80;
const L1 = mm::at().sis_marbrec + 0x8C;
const L2 = mm::at().sis_marbrec + 0x90;
const SCR = mm::at().sis_marbrec + 0x9C;
const SCR1 = mm::at().sis_marbrec + 0xAC;
const CUR3 = mm::at().sis_marbrec + 0xBC;
const CUR4 = mm::at().sis_marbrec + 0xCC;

// Call the $13068 entry with the slot long.
fn call_13068(m, slot) {
    h::plant(m, mm::at().sis_driverec + 0x7E4, 0x13068, "13068", 30, [slot]);
}

h::arm_trap(m);

// Shared zeroing: the countdown cells, the flag and
// fold cells, the request plants, and the slot bytes
// the driver reads.
fn zero_all(m) {
    m.poke(0, mm::at().sis_drive_counts, 0);
    h::poke32(m, mm::at().sis_drive_cursors, 0);
    m.poke(0, mm::at().sis_drive_counts + 2, 0);
    h::poke32(m, mm::at().sis_drive_cursors + 4, 0);
    m.poke(0, mm::at().sis_drive_counts + 4, 0);
    h::poke32(m, mm::at().sis_drive_cursors + 8, 0);
    m.poke(0, mm::at().sis_ram_75e, 0);
    h::poke16(m, mm::at().sis_ram_45c, 0);
    h::poke32(m, mm::at().sis_draw_frame, 0);
    h::poke32(m, mm::at().sis_draw_rec, 0);
    h::poke16(m, mm::at().sis_camtotal + 2, 0x40);
    m.write_bytes(0, mm::at().sis_rlinks + 0x92, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, mm::at().sis_rlinks + 0x92 + 80, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
}

// Dead record returns untouched.
zero_all(m);
h::poke32(m, SLOT + 0x20, 0x12345678);
call_13068(m, SLOT);
if h::rd32(m, SLOT + 0x20) != 0x12345678 {
    throw "dead: want slot calm";
}
print("dead ok");

// Countdown trio plus case 3 with an op-3 script.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 3);
m.poke(0, SLOT + 0x1F, 3);
m.poke(0, mm::at().sis_drive_counts, 1);
h::poke32(m, mm::at().sis_drive_cursors, drive1);
m.poke(0, mm::at().sis_drive_counts + 2, 1);
h::poke32(m, mm::at().sis_drive_cursors + 4, drive2);
m.poke(0, mm::at().sis_drive_counts + 4, 1);
h::poke32(m, mm::at().sis_drive_cursors + 8, drive3);
h::poke16(m, SCR, 3);
h::poke16(m, SCR + 2, 9);
h::poke32(m, SLOT + 0x3A, SCR);
call_13068(m, SLOT);
if m.read(0, mm::at().sis_drive_counts) != 0x11 {
    throw "trio: want c456 11";
}
if h::rd32(m, mm::at().sis_drive_cursors) != c_driveanim1 + 0x20 {
    throw "trio: want p44a 2121E";
}
if m.read(0, mm::at().sis_drive_counts + 2) != 3 {
    throw "trio: want c458 3";
}
if h::rd32(m, mm::at().sis_drive_cursors + 4) != c_driveanim2 {
    throw "trio: want p44e 2126E";
}
if m.read(0, mm::at().sis_drive_counts + 4) != 3 {
    throw "trio: want c45a 3";
}
if h::rd32(m, mm::at().sis_drive_cursors + 8) != c_driveanim3 {
    throw "trio: want p452 212B2";
}
if m.read(0, SLOT + 0x1A) != 0 {
    throw "trio: want mode 0";
}
if h::rd16(m, SLOT + 0x1C) != 9 {
    throw "trio: want count 9";
}
if h::rd32(m, SLOT + 0x36) != SCR + 4 {
    throw "trio: want script advance";
}
print("trio ok");

// Case 1 with the pack and a cursor miss.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 1);
m.poke(0, SLOT + 0x1F, 0x19);
m.poke(0, SLOT + 0x21, 7);
m.poke(0, SLOT + 0x20, 6);
h::poke32(m, CUR1, 0x11111111);
h::poke32(m, CUR1 + 4, 0);
h::poke32(m, SLOT + 0x3E, CUR1);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x20) != 0 {
    throw "c1: want cnt20 0";
}
if h::rd32(m, SLOT + 0x4E) != 0x00880094 {
    throw "c1: want pack";
}
if h::rd32(m, SLOT + 0x42) != CUR1 {
    throw "c1: want cur plant";
}
if h::rd32(m, SLOT + 0x3E) != CUR1 + 4 {
    throw "c1: want cursor advance";
}
print("case1 ok");

// Req 1 plants and returns before the pack.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 1);
m.poke(0, SLOT + 0x1E, 1);
m.poke(0, SLOT + 0x1F, 0);
h::poke32(m, SLOT, 1);
h::poke32(m, SLOT + 4, 2);
h::poke32(m, SLOT + 0x0C, 10);
h::poke32(m, SLOT + 0x10, 20);
m.poke(0, SLOT + 0x21, 5);
m.poke(0, SLOT + 0x20, 4);
h::poke32(m, CUR2, 0x77);
h::poke32(m, SLOT + 0x3E, CUR2);
h::poke32(m, SLOT + 0x4E, 0xA5A5A5A5);
h::poke32(m, SLOT + 0x42, 0x5A5A5A5A);
call_13068(m, SLOT);
if h::rd32(m, mm::at().sis_draw_frame) != CUR2 {
    throw "req1: want req970";
}
if h::rd32(m, mm::at().sis_draw_rec) != SLOT {
    throw "req1: want req974";
}
if h::rd32(m, SLOT + 0x0C) != 11 {
    throw "req1: want accum";
}
if h::rd32(m, SLOT + 0x4E) != 0xA5A5A5A5 {
    throw "req1: want no pack";
}
if h::rd32(m, SLOT + 0x42) != 0x5A5A5A5A {
    throw "req1: want no cur";
}
if h::rd32(m, SLOT + 0x3E) != CUR2 + 8 {
    throw "req1: want cursor advance";
}
print("req1 ok");

// Req 2 with mode 2 falls through to the pack.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 2);
m.poke(0, SLOT + 0x1F, 0);
m.poke(0, SLOT + 0x23, 1);
m.poke(0, SLOT + 0x22, 0);
h::poke32(m, CUR1, 3);
h::poke32(m, SLOT + 0x3E, CUR1);
call_13068(m, SLOT);
if h::rd32(m, mm::at().sis_draw_frame) != CUR1 {
    throw "req2: want req970";
}
if h::rd32(m, SLOT + 0x4E) != 0x00880094 {
    throw "req2: want pack";
}
if h::rd32(m, SLOT + 0x42) != CUR1 {
    throw "req2: want cur plant";
}
if h::rd32(m, SLOT + 0x3E) != CUR1 + 8 {
    throw "req2: want cursor advance";
}
print("req2 ok");

// Case-2 $40045C fold over the pointer difference.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0x19);
m.poke(0, SLOT + 0x23, 1);
m.poke(0, SLOT + 0x22, 0);
h::poke32(m, L1, 0x100);
h::poke32(m, L2, 0xE8);
h::poke32(m, SLOT + 0x3E, L1);
h::poke32(m, SLOT + 0x46, L2);
call_13068(m, SLOT);
if h::rd16(m, mm::at().sis_ram_45c) != 0xFF70 {
    throw "fold: want w45c FF70";
}
if h::rd32(m, SLOT + 0x42) != L1 {
    throw "fold: want cur plant";
}
if h::rd32(m, SLOT + 0x3E) != L1 + 4 {
    throw "fold: want cursor advance";
}
print("fold ok");

// Case-2 flag plant with a no-op emitter row; the
// emitter triplets stay host-tested.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 6);
m.poke(0, SLOT + 0x23, 1);
m.poke(0, SLOT + 0x22, 0);
m.poke(0, SLOT + 0x25, 0x1D);
h::poke32(m, CUR3, 5);
h::poke32(m, SLOT + 0x3E, CUR3);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x25) != 0x1E {
    throw "flag: want count 1E";
}
if m.read(0, mm::at().sis_ram_75e) != 1 {
    throw "flag: want f75e 1";
}
if h::rd32(m, SLOT + 0x42) != CUR3 {
    throw "flag: want cur plant";
}
print("flag ok");

// Mode-0 script plants mode 1 for the re-loop.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 0);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0x19);
h::poke16(m, SLOT + 0x1C, 1);
h::poke16(m, SCR1, 1);
h::poke16(m, SCR1 + 2, 0);
h::poke32(m, SLOT + 0x36, SCR1);
h::poke32(m, C4A, 5);
h::poke32(m, SLOT + 0x4A, C4A);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x1A) != 1 {
    throw "reloop: want mode 1";
}
if h::rd32(m, SLOT + 0x3E) != C4A + 4 {
    throw "reloop: want cursor";
}
if h::rd32(m, SLOT + 0x42) != C4A + 4 {
    throw "reloop: want cur";
}
if h::rd32(m, SLOT + 0x36) != SCR1 + 6 {
    throw "reloop: want script advance";
}
if m.read(0, SLOT + 0x20) != 0 {
    throw "reloop: want cnt20 0";
}
if h::rd16(m, SLOT + 0x1C) != 0 {
    throw "reloop: want cnt1c 0";
}
print("reloop ok");

// Case 4 with the tail request.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 4);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0x19);
h::poke16(m, SLOT + 0x0C, 0x30);
h::poke16(m, SLOT + 0x10, 0x40);
h::poke16(m, SLOT + 0x14, 0x50);
call_13068(m, SLOT);
if h::rd32(m, SLOT + 0x3E) != empty {
    throw "c4: want cursor plant";
}
if h::rd32(m, SLOT + 0x42) != empty {
    throw "c4: want cur plant";
}
if h::rd32(m, SLOT + 0x4E) != 0x009800AC {
    throw "c4: want pack";
}
print("case4 ok");

// ---------------- J: the arms the dormant fixture avoided ----------
//
// EVERY GROUP ABOVE WAS WRITTEN AGAINST ATARI'S BODY and
// each one enters a mode and watches what it wrote. What
// none of them reach is the dispatch's two bounds, the
// other half of the ping-pong, a cursor that does not
// wrap, and the two pacing pairs failing to mature. Ten
// deliberate breakages of the port passed without these.

// J1: A MODE ABOVE 4 DOES NOTHING. $13160's `bgt` leaves
// the dispatch for the tail, and with no arm having asked
// for a publish the tail writes nothing either.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 5);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0);
h::poke32(m, SLOT + 0x3E, CUR1);
h::poke32(m, SLOT + 0x4E, 0xA5A5A5A5);
call_13068(m, SLOT);
if h::rd32(m, SLOT + 0x4E) != 0xA5A5A5A5 {
    throw "j1: mode 5 published";
}
if h::rd32(m, SLOT + 0x3E) != CUR1 {
    throw "j1: mode 5 moved the cursor";
}
if m.read(0, SLOT + 0x1A) != 5 {
    throw "j1: mode 5 changed the mode";
}

// J2: AND SO DOES A NEGATIVE ONE. The byte is read with
// `move.b` and sign-extended at $13146, so $FF is below
// zero and takes $13154's `blt` rather than indexing the
// table 255 entries along.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 0xFF);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0);
h::poke32(m, SLOT + 0x3E, CUR1);
h::poke32(m, SLOT + 0x4E, 0xA5A5A5A5);
call_13068(m, SLOT);
if h::rd32(m, SLOT + 0x4E) != 0xA5A5A5A5 {
    throw "j2: mode FF published";
}
if h::rd32(m, SLOT + 0x3E) != CUR1 {
    throw "j2: mode FF moved the cursor";
}
print("bounds ok");

// J3: THE PING-PONG'S OTHER HALF. The trio group above
// runs the forward list out, whose last entry is $211F2
// and whose restart is the backward list with a count of
// $11. This runs the BACKWARD list out: its last entry is
// $211CE, so $130CC's arm restarts the forward list at
// $211FE with a count of 2 plus $1E.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 5);
m.poke(0, SLOT + 0x1F, 3);
m.poke(0, mm::at().sis_drive_counts, 1);
h::poke32(m, mm::at().sis_drive_cursors, c_driveanim1 + 0x38);
m.poke(0, mm::at().sis_drive_counts + 2, 9);
h::poke32(m, mm::at().sis_drive_cursors + 4, drive2);
m.poke(0, mm::at().sis_drive_counts + 4, 9);
h::poke32(m, mm::at().sis_drive_cursors + 8, drive3);
call_13068(m, SLOT);
if h::rd32(m, mm::at().sis_drive_cursors) != c_driveanim1 {
    throw "j3: want the forward list back";
}
if m.read(0, mm::at().sis_drive_counts) != 0x20 {
    throw "j3: want c456 20";
}

// J4: A CURSOR THAT DOES NOT WRAP. A count above one just
// comes down, and neither the cursor nor the reload is
// touched: $1309A's `bne` leaves the whole of the first
// pair alone, and J3's own second and third counts above
// are the same test on those two.
if m.read(0, mm::at().sis_drive_counts + 2) != 8 {
    throw "j4: want c458 8";
}
if h::rd32(m, mm::at().sis_drive_cursors + 4) != drive2 {
    throw "j4: want p44e still";
}
if m.read(0, mm::at().sis_drive_counts + 4) != 8 {
    throw "j4: want c45a 8";
}
if h::rd32(m, mm::at().sis_drive_cursors + 8) != drive3 {
    throw "j4: want p452 still";
}
print("pingpong ok");

// J5: FLAVOR 3 STEPS THE TRIO WHATEVER THE MODE IS. J3
// ran with mode 5, which the dispatch declines entirely,
// and the three counters moved anyway. That is $13096's
// test sitting BEFORE the dispatch rather than inside an
// arm, and a port that stepped them from inside flavor
// 3's own mode would pass every group above.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 5);
m.poke(0, SLOT + 0x1F, 0);
m.poke(0, mm::at().sis_drive_counts, 4);
h::poke32(m, mm::at().sis_drive_cursors, c_driveanim1 + 0x04);
call_13068(m, SLOT);
if m.read(0, mm::at().sis_drive_counts) != 4 {
    throw "j5: a flavor other than 3 stepped the trio";
}
if h::rd32(m, mm::at().sis_drive_cursors) != c_driveanim1 + 0x04 {
    throw "j5: a flavor other than 3 moved the cursor";
}
print("trio gate ok");

// J6: MODE 1 WITH A RATE IT HAS NOT REACHED. The tick
// comes up by one, nothing else moves, and the tail
// publishes because the arm asked it to. The case1 group
// enters at 6 against 7 and matures; this enters at 0.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 1);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0);
m.poke(0, SLOT + 0x21, 7);
m.poke(0, SLOT + 0x20, 0);
h::poke32(m, SLOT, 0x1000);
h::poke32(m, SLOT + 0x0C, 0x30);
h::poke32(m, SLOT + 0x3E, CUR1);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x20) != 1 {
    throw "j6: want cnt20 1";
}
if h::rd32(m, SLOT + 0x0C) != 0x30 {
    throw "j6: an unmatured move stepped the position";
}
if h::rd32(m, SLOT + 0x3E) != CUR1 {
    throw "j6: an unmatured move advanced the cursor";
}
if h::rd32(m, SLOT + 0x4E) == 0 {
    throw "j6: want the tail publish";
}

// J7: A RATE OF ZERO NEVER BUMPS THE TICK, which is what
// $131DA's `beq` is for, and the pair then matures at
// once because both halves are zero. The record's own
// note says a record sits in that mode until something
// moves it; what actually happens is that it matures
// every frame.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 1);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0);
m.poke(0, SLOT + 0x21, 0);
m.poke(0, SLOT + 0x20, 0);
h::poke32(m, SLOT, 0x1000);
h::poke32(m, SLOT + 0x0C, 0x30);
h::poke32(m, CUR1, 7);
h::poke32(m, SLOT + 0x3E, CUR1);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x20) != 0 {
    throw "j7: a zero rate bumped the tick";
}
if h::rd32(m, SLOT + 0x0C) != 0x1030 {
    throw "j7: want the position stepped";
}
if h::rd32(m, SLOT + 0x3E) != CUR1 + 4 {
    throw "j7: want the cursor advanced";
}
print("pacing ok");

// J8: THE SAME TWO FOR MODE 2's PAIR, which is a separate
// pair of bytes at +$22 and +$23 and a separate arm. An
// unmatured animate touches neither the cursor nor the
// flavor extras.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 6);
m.poke(0, SLOT + 0x23, 4);
m.poke(0, SLOT + 0x22, 1);
m.poke(0, SLOT + 0x25, 0x1D);
h::poke32(m, SLOT + 0x3E, CUR3);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x22) != 2 {
    throw "j8: want cnt22 2";
}
if m.read(0, SLOT + 0x25) != 0x1D {
    throw "j8: an unmatured animate counted flavor 6 on";
}
if m.read(0, mm::at().sis_ram_75e) != 0 {
    throw "j8: an unmatured animate raised the flag";
}

// J9: AND FLAVOR 6 SHORT OF THIRTY. $1324A compares the
// count against $1E EXACTLY, so a count arriving at $1D
// leaves the flag alone; the flag group above arrives at
// $1E from $1D.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 6);
m.poke(0, SLOT + 0x23, 1);
m.poke(0, SLOT + 0x22, 0);
m.poke(0, SLOT + 0x25, 0x1C);
h::poke32(m, CUR3, 5);
h::poke32(m, SLOT + 0x3E, CUR3);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x25) != 0x1D {
    throw "j9: want count 1D";
}
if m.read(0, mm::at().sis_ram_75e) != 0 {
    throw "j9: 1D raised the flag";
}
print("flavor6 ok");

// J10: MODE 3 ASKS FOR NO PUBLISH. The trio group enters
// it and watches the script run; what it does not watch
// is the tail. $131A0 branches past the `moveq 0x1,D2`
// the other four arms reach, so a record whose script
// yields back into mode 3 is not projected at all.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 3);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0);
h::poke16(m, SCR, 0x12);
h::poke32(m, SLOT + 0x3A, SCR);
h::poke32(m, SLOT + 0x4E, 0xA5A5A5A5);
call_13068(m, SLOT);
if h::rd32(m, SLOT + 0x4E) != 0xA5A5A5A5 {
    throw "j10: mode 3 published";
}
if h::rd32(m, SLOT + 0x3E) != empty {
    throw "j10: want all three sequence fields at the empty list";
}
if h::rd32(m, SLOT + 0x46) != empty {
    throw "j10: want anim_a at the empty list";
}
if h::rd32(m, SLOT + 0x4A) != empty {
    throw "j10: want anim_b at the empty list";
}
print("mode3 tail ok");

// J11: A FLAT CURSOR THAT ADVANCES WITHOUT WRAPPING. The
// trio group's three cursors all land on a terminator and
// J4's all stay put, so a restart written unconditionally
// agreed with both. This one steps the second cursor from
// the head of its list to its second entry, where the
// long is $2124A and not $FFFFFFFF, and the cursor has to
// stay there.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 5);
m.poke(0, SLOT + 0x1F, 3);
m.poke(0, mm::at().sis_drive_counts, 9);
h::poke32(m, mm::at().sis_drive_cursors, c_driveanim1 + 0x04);
m.poke(0, mm::at().sis_drive_counts + 2, 1);
h::poke32(m, mm::at().sis_drive_cursors + 4, c_driveanim2);
m.poke(0, mm::at().sis_drive_counts + 4, 1);
h::poke32(m, mm::at().sis_drive_cursors + 8, c_driveanim3);
call_13068(m, SLOT);
if h::rd32(m, mm::at().sis_drive_cursors + 4) != c_driveanim2 + 0x04 {
    throw "j11: want p44e at the second entry";
}
if h::rd32(m, mm::at().sis_drive_cursors + 8) != c_driveanim3 + 0x04 {
    throw "j11: want p452 at the second entry";
}
print("flat step ok");

// J12: MODE 0 RUNS THE SCRIPT ONLY AT STATUS 1. $131B4
// compares the status byte against 1 exactly, after the
// delay has already reached zero, so a record stopped in
// any other live status counts down and then sits. The
// reloop group enters at status 1; this enters at 2 with
// the same one-frame delay.
zero_all(m);
m.poke(0, SLOT + 0x18, 2);
m.poke(0, SLOT + 0x1A, 0);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0);
h::poke16(m, SLOT + 0x1C, 1);
h::poke16(m, SCR1, 1);
h::poke16(m, SCR1 + 2, 0);
h::poke32(m, SLOT + 0x36, SCR1);
call_13068(m, SLOT);
if h::rd16(m, SLOT + 0x1C) != 0 {
    throw "j12: want the delay spent";
}
if m.read(0, SLOT + 0x1A) != 0 {
    throw "j12: status 2 ran the script";
}
if h::rd32(m, SLOT + 0x36) != SCR1 {
    throw "j12: status 2 advanced the script";
}
print("status gate ok");

// J13: A TICK PAST ITS RATE DOES NOT MATURE. $131E4 is a
// `cmp.b` followed by `bne`, so the pair matures on
// EQUALITY and a tick that has overshot has to come all
// the way around 256 before it matures again. Every group
// above enters at or below the rate.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 1);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0);
m.poke(0, SLOT + 0x21, 7);
m.poke(0, SLOT + 0x20, 9);
h::poke32(m, SLOT, 0x1000);
h::poke32(m, SLOT + 0x0C, 0x30);
h::poke32(m, SLOT + 0x3E, CUR1);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x20) != 10 {
    throw "j13: want cnt20 10";
}
if h::rd32(m, SLOT + 0x0C) != 0x30 {
    throw "j13: a tick past the rate matured";
}

// J14: AND THE SAME FOR FLAVOR 6's COUNT. $1324A is a
// `cmpi.b` and a `bne` too, so a count already past $1E
// does not raise the flag on its way up.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 6);
m.poke(0, SLOT + 0x23, 1);
m.poke(0, SLOT + 0x22, 0);
m.poke(0, SLOT + 0x25, 0x1E);
h::poke32(m, CUR3, 5);
h::poke32(m, SLOT + 0x3E, CUR3);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x25) != 0x1F {
    throw "j14: want count 1F";
}
if m.read(0, mm::at().sis_ram_75e) != 0 {
    throw "j14: 1F raised the flag";
}
print("equality ok");

// J15: THE FOLD'S SHIFT IS BY THREE. The fold group runs
// it at a difference of -4, where a shift by two and a
// shift by three both truncate to $FFFF and both answer
// $FF70. This runs it at $10, where three gives 2 and two
// gives 4, so the products are $120 and $240.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 2);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0x19);
m.poke(0, SLOT + 0x23, 1);
m.poke(0, SLOT + 0x22, 0);
h::poke32(m, L1, 0x100);
h::poke32(m, SLOT + 0x3E, L1 + 0x10);
h::poke32(m, SLOT + 0x46, L1);
call_13068(m, SLOT);
if h::rd16(m, mm::at().sis_ram_45c) != 0x0120 {
    throw "j15: want w45c 0120";
}
print("fold shift ok");

// J16: MODE 4 TOUCHES ONE SEQUENCE FIELD. The case4 group
// watches +$3E and the published +$42; what it does not
// watch is the pair at +$46 and +$4A, which $131C8 leaves
// alone. Mode 3 writes all three and this writes one, so
// a port that shared the three stores between the arms
// passes both of those groups.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 4);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0);
h::poke32(m, SLOT + 0x46, 0xA5A5A5A5);
h::poke32(m, SLOT + 0x4A, 0x5A5A5A5A);
call_13068(m, SLOT);
if h::rd32(m, SLOT + 0x3E) != empty {
    throw "j16: want the cursor planted";
}
if h::rd32(m, SLOT + 0x46) != 0xA5A5A5A5 {
    throw "j16: mode 4 wrote anim_a";
}
if h::rd32(m, SLOT + 0x4A) != 0x5A5A5A5A {
    throw "j16: mode 4 wrote anim_b";
}

// J17: AND A draw_as OF 1 DECLINES ITS PUBLISH. The req1
// group has draw_as 1 but reaches a mode that matured, so
// no arm asked for a publish and the tail skipped it
// either way.
//
// MODE 0, NOT MODE 4, AND THE REQUEST PAIR IS THE WITNESS.
// Mode 4 always asks for a publish, which is what made it
// the obvious choice, but it also points the sequence at
// sis_animempty first and $13362 gives the projection up
// entirely on that list's $FFFFFFFF: nothing is written
// anywhere, so the record's +$4E agrees with a tail that
// published and one that did not. Mode 0 asks for the
// publish without touching the sequence, and a draw_as of
// 1 is registered through $400970 and $400974 rather than
// projected, which is the pair req1 reads.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 0);
m.poke(0, SLOT + 0x1E, 1);
m.poke(0, SLOT + 0x1F, 0);
h::poke16(m, SLOT + 0x1C, 0);
h::poke32(m, CUR4, 0x33);
h::poke32(m, SLOT + 0x3E, CUR4);
call_13068(m, SLOT);
if h::rd32(m, mm::at().sis_draw_frame) != 0 {
    throw "j17: draw_as 1 published from the tail";
}
if h::rd32(m, mm::at().sis_draw_rec) != 0 {
    throw "j17: draw_as 1 registered the record";
}
print("tail gate ok");

// J18: A NEW MODE WITH A RATE SET LEAVES THE LOOP. The
// reloop group's script sets mode 1 with a rate of zero
// and the loop runs a second pass; this one sets a rate
// of 4, so $132BA's `bne` leaves and the tick the script
// cleared stays cleared. A loop that re-entered would
// bump it to 1.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 0);
m.poke(0, SLOT + 0x1E, 0);
m.poke(0, SLOT + 0x1F, 0);
h::poke16(m, SLOT + 0x1C, 1);
// Opcode 1, then its delay WORD, then its rate byte, which
// $12A40 takes as the LOW half of a word: the reloop
// group's script is this one with a rate of zero.
h::poke16(m, SCR1, 1);
h::poke16(m, SCR1 + 2, 0);
m.poke(0, SCR1 + 5, 4);
h::poke32(m, SLOT + 0x36, SCR1);
h::poke32(m, C4A, 5);
h::poke32(m, SLOT + 0x4A, C4A);
call_13068(m, SLOT);
if m.read(0, SLOT + 0x1A) != 1 {
    throw "j18: want mode 1";
}
if m.read(0, SLOT + 0x21) != 4 {
    throw "j18: want the rate the script set";
}
if m.read(0, SLOT + 0x20) != 0 {
    throw "j18: the loop ran with a rate set";
}
print("loop gate ok");

// TWO MUTATIONS CANNOT BE TOLD APART HERE, and neither is
// a gap in the groups above.
//
// READING THE MODE BYTE UNSIGNED is the same code in C.
// The ROM has to sign-extend because $13172 jumps through
// a five-entry table and an unsigned $FF would index 255
// entries past it; a switch whose arms are 0 through 4
// sends $FF to the default either way. J2 fixes the
// behavior, not the cast.
//
// AND THE FOLD'S WORD TRUNCATION IS IMPLIED BY ITS
// DESTINATION. $13272 stores the index as a word before
// multiplying, but sis_ram_45c is a word too, and the low
// sixteen bits of a product depend only on the low
// sixteen of each operand, so multiplying the long and
// truncating afterward lands on the same answer at every
// input. The fold and J15 groups check the shift and the
// field it is taken from, which is what can differ.

print("13068 ok: dead, trio, case1, req1, req2, fold, flag, reloop, " +
      "case4, bounds, pingpong, trio gate, pacing, flavor6, " +
      "mode3 tail, flat step, status gate, equality, fold shift, " +
      "tail gate, loop gate");
