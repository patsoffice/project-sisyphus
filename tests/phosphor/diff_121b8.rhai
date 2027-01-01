// diff_121b8.rhai - ROM-vs-C differential for the $121B8
// per-frame marble worker shell. Pokes fixtures into work
// RAM, calls the entry, then asserts registers and RAM.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_121b8.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// routine touches only its fixture, the stack, and live
// globals. $121B8 takes the slot long at (SP+$20) past its
// seven-register movem frame, so with a7 at the entry SP
// the slot long lives at +4.
//
// NOTE (coverage): the far-primary $25BAE arm, the HUD
// award arm, and the 2/3/4 fold mapping stay host-tested:
// the setup chain, the scored-tile records, and the
// marked-mode folds have no live-RAM shortcut here. The
// $264AA walk stays shut behind the out-of-range gate in
// every vector below.
//
// Live cells the shell reads: the G684/688/68C snapshots,
// the G690/692/694 publish words, the G696/698 tile words,
// the G69A/C snapshot words, the 394/390 state words, the
// $40066A display block (support flags and heights), the
// $401C28 extent cache (supflags reads, $1CC62 ground
// words), $40097E, the $4003BC queue with its $1F0E2 ROM
// table, and the $400A9C record table the $29CCE walks.

// IT OPENS build/romset-mod. While this row was dormant it ran on
// the stock machine --machine binds, so every vector below compared
// Atari's $121B8 with itself and would have passed whatever a port
// did.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const BASE0 = 0x400018;
const COUNT = 0x400396;
const QUEUE = 0x4003BC;
const REC = 0x400A9C;

// Call the $121B8 entry with the slot long.
fn call_121b8(m, slot) {
    h::plant(m, 0x400190, 0x121B8, "121b8", 30, [slot]);
}

h::arm_trap(m);

// Shared zeroing: the snapshots, the publish words, the
// tile and snapshot words, the state words, the support
// block, the extent cache, the queue head, the count,
// the record head, and both slots. The scroll reference
// rides per-case (D3, D5) since the skip and destroy
// paths never reach the scroll.
fn zero_all(m) {
    h::poke32(m, 0x400684, 0);
    h::poke32(m, 0x400688, 0);
    h::poke32(m, 0x40068C, 0);
    h::poke16(m, 0x400690, 0);
    h::poke16(m, 0x400692, 0);
    h::poke16(m, 0x400694, 0);
    h::poke16(m, 0x400696, 0);
    h::poke16(m, 0x400698, 0);
    h::poke16(m, 0x40069A, 0);
    h::poke16(m, 0x40069C, 0);
    h::poke16(m, 0x400394, 0);
    h::poke16(m, 0x400390, 0);
    h::poke16(m, 0x40069E, 0);
    h::poke16(m, 0x4006A0, 0);
    h::poke16(m, 0x4006A2, 0);
    h::poke16(m, 0x4006A4, 0);
    h::poke16(m, 0x4006A6, 0);
    m.write_bytes(0, 0x40066A, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, 0x401C28, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.poke(0, 0x4003BC, 0xFF);
    h::poke16(m, 0x400396, 0);
    m.poke(0, 0x400A9C + 0x18, 0);
    m.poke(0, 0x400A9C + 0x1F, 0);
    h::poke16(m, 0x400A9C + 0x0C, 0);
    h::poke16(m, 0x400A9C + 0x10, 0);
    h::poke32(m, 0x400018, 0);
    h::poke32(m, 0x400018 + 4, 0);
    h::poke32(m, 0x400018 + 8, 0);
    h::poke32(m, 0x400018 + 0x0C, 0);
    h::poke32(m, 0x400018 + 0x10, 0);
    h::poke32(m, 0x400018 + 0x14, 0);
    h::poke32(m, 0x400018 + 0x2A, 0);
    m.poke(0, 0x400018 + 0x18, 0);
    m.poke(0, 0x400018 + 0x19, 0);
    m.poke(0, 0x400018 + 0x1A, 0);
    m.poke(0, 0x400018 + 0x1B, 0);
    m.poke(0, 0x400018 + 0x36, 0);
    m.poke(0, 0x400018 + 0x56, 0);
    m.poke(0, 0x400018 + 0x57, 0);
    m.poke(0, 0x400018 + 0x58, 0);
    m.poke(0, 0x400018 + 0x59, 0);
    h::poke32(m, 0x400800, 0);
    h::poke32(m, 0x400800 + 4, 0);
    h::poke32(m, 0x400800 + 8, 0);
    h::poke32(m, 0x400800 + 0x0C, 0);
    h::poke32(m, 0x400800 + 0x10, 0);
    h::poke32(m, 0x400800 + 0x14, 0);
    h::poke32(m, 0x400800 + 0x2A, 0);
    m.poke(0, 0x400800 + 0x18, 0);
    m.poke(0, 0x400800 + 0x19, 0);
    m.poke(0, 0x400800 + 0x1A, 0);
    m.poke(0, 0x400800 + 0x1B, 0);
    m.poke(0, 0x400800 + 0x36, 0);
    m.poke(0, 0x400800 + 0x56, 0);
    m.poke(0, 0x400800 + 0x57, 0);
    m.poke(0, 0x400800 + 0x58, 0);
    m.poke(0, 0x400800 + 0x59, 0);
    h::poke32(m, 0x400018 + 0x1E, 0);
    h::poke32(m, 0x400018 + 0x22, 0);
    h::poke32(m, 0x400018 + 0x26, 0);
    h::poke16(m, 0x400018 + 0x2E, 0);
    h::poke16(m, 0x400018 + 0x30, 0);
    h::poke32(m, 0x400800 + 0x1E, 0);
    h::poke32(m, 0x400800 + 0x22, 0);
    h::poke32(m, 0x400800 + 0x26, 0);
    h::poke16(m, 0x400800 + 0x2E, 0);
    h::poke16(m, 0x400800 + 0x30, 0);
    h::poke32(m, 0x400800 + 0x2A, 0);
}

// D1: near-mode skip on a stranger slot. Integrates the
// parked negative position, snapshots, clears the
// pre-poked support flags, folds the height subtract,
// and parks with the $29CCE zeroing.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 4);
h::poke32(m, SLOT, 0x00010000);
h::poke32(m, SLOT + 0x0C, 0xFFF80000);
h::poke32(m, SLOT + 0x10, 0xFFF80000);
h::poke32(m, SLOT + 0x14, 0xFFF80000);
// Pre-poke the support flags and heights: the shell must
// clear the flags and leave the $400694 subtract.
m.write_bytes(0, 0x40066A, [0xFF, 0, 0xFF, 0, 0xFF, 0, 0xFF, 0, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
call_121b8(m, SLOT);
if h::rd32(m, SLOT + 0x0C) != 0xFFF90000 {
    throw "D1: want +0x0C FFF90000";
}
if h::rd32(m, 0x400684) != 0xFFF80000 {
    throw "D1: want G684 snapshot";
}
if h::rd16(m, 0x40069A) != 0xFFFF {
    throw "D1: want G69A FFFF";
}
if h::rd16(m, 0x400698) != 0xFFFF {
    throw "D1: want G696 FFFF";
}
if m.read(0, SLOT + 0x58) != 0 || m.read(0, SLOT + 0x59) != 0 {
    throw "D1: want marks clear";
}
if m.read(0, 0x40066A) != 0 || m.read(0, 0x40066C) != 0 ||
   m.read(0, 0x40066E) != 0 || m.read(0, 0x400670) != 0 ||
   m.read(0, 0x400672) != 0 {
    throw "D1: want support flags clear";
}
if h::rd16(m, 0x400674) != 8 || h::rd16(m, 0x400682) != 8 {
    throw "D1: want height subtract";
}
print("skip ok");

// D2: far-above kill on a stranger slot. Clears +0x18
// with an immediate queue miss and no grant.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x19, 3);
h::poke32(m, SLOT + 0x14, 0xFFE00000);
call_121b8(m, SLOT);
if m.read(0, SLOT + 0x18) != 0 {
    throw "D2: want +0x18 clear";
}
if m.read(0, QUEUE) != 0xFF {
    throw "D2: want queue untouched";
}
print("kill ok");

// D3: primary dispatch with a $10 mark. Marks, folds
// the $43 sound arm, skips the fold, then runs the tail
// with a shut gate.
zero_all(m);
m.poke(0, BASE0 + 0x18, 1);
m.poke(0, BASE0 + 0x1A, 1);
h::poke32(m, BASE0 + 0x0C, 0xFFF80000);
h::poke32(m, BASE0 + 0x10, 0xFFF80000);
h::poke32(m, BASE0 + 0x14, 0);
h::poke32(m, BASE0, 0x00010000);
h::poke16(m, 0x40097E, 0x0300);
m.poke(0, REC + 0x18, 1);
m.poke(0, REC + 0x1F, 0x10);
h::poke16(m, REC + 0x0C, 8);
h::poke16(m, REC + 0x10, 8);
call_121b8(m, BASE0);
if m.read(0, BASE0 + 0x58) != 0x10 {
    throw "D3: want +0x58 10";
}
if m.read(0, BASE0 + 0x59) != 0xFF {
    throw "D3: want +0x59 FF";
}
if m.read(0, BASE0 + 0x1C) != 0 {
    throw "D3: want gate shut";
}
if h::rd32(m, BASE0 + 0x0C) != 0xFFF90000 {
    throw "D3: want +0x0C integrated";
}
if h::rd32(m, BASE0 + 0x1E) != 0x0087035C {
    throw "D3: want scroll history";
}
if h::rd32(m, BASE0) != 0x00010000 {
    throw "D3: want velocities kept";
}
print("mark ok");

// D4: latch into destroy on a stranger slot. The
// support and shell latches plant +0x36 with the tile
// words and the fall velocity, then the gap check kills.
// NOTE (tile mapping): the live publish overwrites the
// $400696/$400698 shell init with tile indices, while
// the host fixtures keep the split cells; the parked
// negative-high x/y keeps both at $FFFF so the latch
// words agree.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x19, 3);
m.poke(0, SLOT + 0x1A, 1);
h::poke32(m, SLOT + 0x0C, 0xFFF80000);
h::poke32(m, SLOT + 0x10, 0xFFF80000);
h::poke32(m, SLOT + 0x14, 0x00200000);
h::poke32(m, SLOT + 8, 0xFFF70000);
h::poke32(m, SLOT + 0x2A, 0x7FFFFFFF);
call_121b8(m, SLOT);
if m.read(0, SLOT + 0x36) != 2 {
    throw "D4: want +0x36 latched";
}
if h::rd32(m, SLOT + 8) != 0xFFFFA000 {
    throw "D4: want fall velocity";
}
if h::rd16(m, SLOT + 0x2E) != 0xFFFF {
    throw "D4: want tile words";
}
if m.read(0, SLOT + 0x18) != 0 {
    throw "D4: want +0x18 clear";
}
print("destroy ok");

// D5: latch into landing on a stranger slot. Snaps to
// the ground with the jingle pair and a shut gate; the
// zero velocities keep the fold a no-op.
zero_all(m);
m.poke(0, SLOT + 0x18, 1);
m.poke(0, SLOT + 0x1A, 1);
h::poke32(m, SLOT + 8, 0xFFF70000);
h::poke16(m, 0x40097E, 0x0300);
call_121b8(m, SLOT);
if h::rd32(m, SLOT + 0x14) != 0 {
    throw "D5: want +0x14 snapped";
}
if m.read(0, SLOT + 0x36) != 0 || m.read(0, SLOT + 0x56) != 0 {
    throw "D5: want calm landing";
}
if m.read(0, SLOT + 0x1C) != 0 {
    throw "D5: want gate shut";
}
if h::rd32(m, SLOT) != 0 || h::rd32(m, SLOT + 4) != 0 {
    throw "D5: want velocities kept";
}
print("land ok");

// ======================================================================
// THE TWO-LEG DIFFERENTIAL
//
// WHY THE FIVE GROUPS ABOVE WERE NOT ENOUGH, measured rather than
// guessed: 44 deliberate breaks of the port were run past them and 8
// were caught. The $158F6 effect-oracle row, which contains this
// routine's whole window and compares every write below the stack
// floor, caught 6 of 38. Both numbers have the same cause and it is not
// laziness in either: a routine with this many arms is mostly NOT
// REACHED by a record that is rolling normally, which is what both the
// groups above and the recorded movie hand it. A window whose inputs
// never vary agrees with a broken port.
//
// So the arms are DRIVEN here, from a case table, and the two images
// are compared against each other rather than against values written
// down once. Each case stages a record and the few globals that steer
// one arm, plants the call on Atari's image and on ours, and the whole
// record plus every global this routine writes is compared byte for
// byte. A case that reaches an arm neither image takes is caught by
// the witness section at the end, which fails when the cases did not
// actually differ from each other.
//
// WHAT IT CATCHES, MEASURED THE SAME WAY: 25 of the 38 breaks, against
// 8 for the five groups alone. The 13 it does not catch are named here
// rather than left for a reader to assume covered, because they share
// one cause and it is not a gap that more cases would close:
//
//   the two span bounds, the class gate on the fall, the requery after
//   a bump, the region update, the class $0A return, the award's shift
//   guard, the third HUD arm's axis and its style byte, the mode 5
//   orientation gate, the $2D fold, and the slope push
//
// EVERY ONE OF THOSE REACHES THE BOARD THROUGH A CALLEE, and a fixture
// staged from a machine reset hands that callee an empty world: no
// actors to drag, no region to update, no bump to answer. The call
// happens on both legs and writes nothing on either, so the two agree
// whatever argument the port passed it. Widening the snapshot does not
// help and was tried: the support block and the extent cache went into
// it and the count did not move. Nor does the $158F6 effect-oracle row,
// which contains this routine's window and compares every write below
// the stack floor from a LIVE snapshot: it catches 6, all 6 inside the
// 25 already.
//
// What would close them is a live window in which those arms fire, so
// an effect-oracle row warmed to a fall and to a goal rather than to 60
// probes of ordinary rolling. That is a measurement job rather than a
// fixture one, and it is not done here.

const STOCK_SET = "build/romset-stock";
const SUB_SET = "build/romset-mod";

// Stage one case: zero everything, then the record pokes, then the
// globals. `rec` offsets are relative to the case's own record.
fn stage_case(mm, c) {
    zero_all(mm);
    for q in c.rec {
        if q[1] == 1 { mm.poke(0, c.at + q[0], q[2]); }
        if q[1] == 2 { h::poke16(mm, c.at + q[0], q[2]); }
        if q[1] == 4 { h::poke32(mm, c.at + q[0], q[2]); }
    }
    for q in c.glob {
        if q[1] == 1 { mm.poke(0, q[0], q[2]); }
        if q[1] == 2 { h::poke16(mm, q[0], q[2]); }
        if q[1] == 4 { h::poke32(mm, q[0], q[2]); }
    }
}

// Everything this routine can write: THE WHOLE RECORD, the eleven
// globals, and both HUD records.
//
// $E2 AND NOT $60, which is where this stopped and why it mattered: the
// award arms end in sis_award, and what sis_award moves is the score at
// +$BC and its accumulator at +$C4. Cut at $60 the snapshot saw the HUD
// writes and the bit in sis_ram_3ba but not one of the six arithmetic
// steps that decide the award itself, so the shift guard, the clamp,
// the bias and the gate all agreed with a port that got them wrong.
// THE CURSOR'S FOUR BYTES ARE NOT COMPARED BYTE FOR BYTE, because the
// list it names MOVED. script_5A at +$5A holds the address of a frame
// list; $121B8 plants sis_anim_break there, which is at $20FDE in
// Atari's ROM and at our own address in ROM3, so the two legs hold two
// addresses for the same list and byte equality would report a port bug
// where there is only a relocation. The check below asserts the stronger
// thing: each leg names ITS OWN copy of that list, and nothing else in
// the record differs at all.
fn snap(mm, at) {
    let out = [];
    for i in 0..0xE2 {
        // +$5A THROUGH +$5D IS THE CURSOR, blanked here and compared as
        // one value below. A rhai fn cannot see a script constant, so
        // the offset is spelled here and named in the comment above.
        if (i < 0x5A || i >= 0x5E) && (i < 0xD4 || i >= 0xD8) {
            out.push(mm.read(0, at + i));
        } else {
            out.push(0);
        }
    }
    out.push(h::rd32(mm, 0x400684));
    out.push(h::rd32(mm, 0x400688));
    out.push(h::rd32(mm, 0x40068C));
    out.push(h::rd16(mm, 0x400696));
    out.push(h::rd16(mm, 0x400698));
    out.push(h::rd16(mm, 0x40069A));
    out.push(h::rd16(mm, 0x40069C));
    out.push(mm.read(0, 0x400666));
    out.push(mm.read(0, 0x400668));
    out.push(mm.read(0, 0x4003BA));
    for i in 0..24 { out.push(mm.read(0, 0x40098C + i)); }
    // The support block and the extent cache, both of which zero_all
    // already clears: several of the calls this routine makes write
    // nothing BUT these, and a snapshot of the record alone agrees with
    // a port that dropped the call.
    for i in 0..26 { out.push(mm.read(0, 0x40066A + i)); }
    for i in 0..32 { out.push(mm.read(0, 0x401C28 + i)); }
    // THE TWO POINTERS LAST, so the sweep above compares bytes and the
    // checks below compare each address against the object its own leg
    // carries: +$5A is the script cursor and +$D4 the award animation.
    out.push(h::rd32(mm, at + 0x5A));
    out.push(h::rd32(mm, at + 0xD4));
    out
}

fn leg(set, cases) {
    let mm = open_lenient("marblemadness", set);
    h::arm_trap(mm);
    let out = [];
    for one in cases {
        // Recycle first, THEN stage: the reset clears work RAM, so a
        // fixture poked before it would be wiped, and the HUD records
        // and $4003BA start each case at zero because of it. Without
        // the recycle the watchdog reaches frame 8 and resets the
        // machine mid-call, which is how this was found.
        h::budget(mm, 1);
        stage_case(mm, one);
        // $401280 AND NOT THE $400190 THE GROUPS ABOVE USE. Those stage
        // their record at $400800, which a stack descending from
        // $400190 never reaches. The cases below stage half of theirs
        // at $400018, which is sis_slots itself and sits BELOW that
        // base: measured, the chain reaches $4000EA, so its own frames
        // were landing on the record being compared. It showed up as
        // ori[3].x differing at +$B8 with the whole record before it
        // agreeing, and the two legs differ there only because a C call
        // chain and a ROM one spend different amounts of stack.
        h::plant(mm, 0x401280, 0x121B8, one.name, 30, [one.at]);
        out.push(snap(mm, one.at));
    }
    out
}

// $400800 is a stranger record and $400018 is player slot 0, which is
// the only way to reach the `primary` arms: the routine decides that by
// comparing the pointer against the two slots, so no field can stand in
// for it.
let cases = [
    #{ name: "lost before moving, stranger", at: 0x400800,
       rec: [[0x18, 1, 1], [0x14, 4, 0xFFE00000]], glob: [] },
    #{ name: "lost before moving, player", at: 0x400018,
       rec: [[0x18, 1, 1], [0x14, 4, 0xFFE00000]], glob: [] },
    #{ name: "lost boundary, one unit over", at: 0x400800,
       rec: [[0x18, 1, 1], [0x14, 4, 0xFFEFFFFF]], glob: [] },
    #{ name: "lost boundary, exactly at", at: 0x400800,
       rec: [[0x18, 1, 1], [0x14, 4, 0xFFF00000]], glob: [] },
    #{ name: "fall starts", at: 0x400800,
       rec: [[0x18, 1, 1], [0x08, 4, 0xFFF70000]], glob: [] },
    #{ name: "fall boundary, one over", at: 0x400800,
       rec: [[0x18, 1, 1], [0x08, 4, 0xFFF7FFFF]], glob: [] },
    #{ name: "fall boundary, exactly at", at: 0x400800,
       rec: [[0x18, 1, 1], [0x08, 4, 0xFFF80000]], glob: [] },
    #{ name: "fall barred by class", at: 0x400800,
       rec: [[0x18, 1, 1], [0x08, 4, 0xFFF70000], [0x58, 1, 1]], glob: [] },
    #{ name: "fall barred by rising", at: 0x400800,
       rec: [[0x18, 1, 1], [0x08, 4, 0x00090000]], glob: [] },
    #{ name: "landing", at: 0x400800,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0xFFFF0000],
             [0x2A, 4, 0x00200000]], glob: [] },
    #{ name: "landing boundary, level with the ground", at: 0x400800,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x2A, 4, 0x00200000]], glob: [] },
    #{ name: "still falling", at: 0x400800,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0x00010000],
             [0x2A, 4, 0x00020000]], glob: [] },
    #{ name: "fell too far, stranger", at: 0x400800,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0x00010000],
             [0x2A, 4, 0x00900000]], glob: [] },
    #{ name: "fell too far, player", at: 0x400018,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0x00010000],
             [0x2A, 4, 0x00900000]], glob: [] },
    #{ name: "fell too far, boundary", at: 0x400800,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0x00010000],
             [0x2A, 4, 0x00810000]], glob: [] },
    #{ name: "supported, ground tracked", at: 0x400800,
       rec: [[0x18, 1, 1], [0x14, 4, 0x00030000]], glob: [] },
    #{ name: "class 0A leaves at once", at: 0x400800,
       rec: [[0x18, 1, 1], [0x58, 1, 0x0A]], glob: [] },
    #{ name: "mode 4 leaves at once", at: 0x400800,
       rec: [[0x18, 1, 1], [0x1A, 1, 4]], glob: [] },
    #{ name: "mode 0B leaves after the bird", at: 0x400018,
       rec: [[0x18, 1, 1], [0x1A, 1, 0x0B]], glob: [] },
    #{ name: "award region 1", at: 0x400018,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0xFFFF0000],
             [0x10, 4, 0x02100000],
             [0x2A, 4, 0x00200000], [0x1B, 1, 1]], glob: [] },
    #{ name: "award region 2", at: 0x400018,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0xFFFF0000],
             [0x10, 4, 0x02700000],
             [0x2A, 4, 0x00200000], [0x1B, 1, 2]], glob: [] },
    #{ name: "award region 3", at: 0x400018,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0xFFFF0000],
             [0x0C, 4, 0x02500000],
             [0x2A, 4, 0x00200000], [0x1B, 1, 3]], glob: [] },
    #{ name: "award already taken", at: 0x400018,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0xFFFF0000],
             [0x10, 4, 0x02100000],
             [0x2A, 4, 0x00200000], [0x1B, 1, 1]],
       glob: [[0x4003BA, 1, 1]] },
    #{ name: "award for the second player", at: 0x400018,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0xFFFF0000],
             [0x10, 4, 0x02100000],
             [0x2A, 4, 0x00200000], [0x1B, 1, 1], [0x19, 1, 1]],
       glob: [] },
    #{ name: "landing cue on level 4 region 4", at: 0x400018,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0xFFFF0000],
             [0x2A, 4, 0x00200000], [0x1B, 1, 4]],
       glob: [[0x400394, 2, 3]] },
    #{ name: "class folds to two", at: 0x400800,
       rec: [[0x18, 1, 1], [0x58, 1, 0x2D]], glob: [] },
    #{ name: "class folds to four", at: 0x400800,
       rec: [[0x18, 1, 1], [0x58, 1, 0x38]], glob: [] },
    #{ name: "class folds to three", at: 0x400800,
       rec: [[0x18, 1, 1], [0x58, 1, 0x2F]], glob: [] },
    #{ name: "class is excluded from the fold", at: 0x400800,
       rec: [[0x18, 1, 1], [0x58, 1, 0x32]], glob: [] },
    #{ name: "class folds to zero", at: 0x400800,
       rec: [[0x18, 1, 1], [0x58, 1, 0x01]], glob: [] },
    #{ name: "mode 1 skips the orientation", at: 0x400018,
       rec: [[0x18, 1, 1], [0x1A, 1, 1]], glob: [] },
    #{ name: "mode 5 skips the orientation", at: 0x400018,
       rec: [[0x18, 1, 1], [0x1A, 1, 5]], glob: [] },
    #{ name: "mode 2 takes the orientation", at: 0x400018,
       rec: [[0x18, 1, 1], [0x1A, 1, 2]], glob: [] },
    #{ name: "master 1 skips the slope push", at: 0x400018,
       rec: [[0x18, 1, 1]], glob: [[0x400390, 2, 1]] },
    #{ name: "master 0 takes the slope push", at: 0x400018,
       rec: [[0x18, 1, 1]], glob: [[0x400390, 2, 0]] },
    // THE RECENTER ARMS, which read the published position the entry
    // derives from the record: measured on Atari's own image, pub_x is
    // pos_x >> 16 and pub_y is pos_y >> 16, each axis on its own, so a
    // span of `pub_y - pub_x + $88` is placed by choosing a position.
    // Every case above leaves the position at zero, which puts the span
    // at $88, inside both bounds, and leaves all four of these arms
    // unentered.
    #{ name: "span under the low bound", at: 0x400800,
       rec: [[0x18, 1, 1], [0x0C, 4, 0x01000000],
             [0x00, 4, 0x00020000], [0x04, 4, 0x00010000]], glob: [] },
    // $84 MINUS THE VELOCITY, not $84: the position these read is the
    // one the integration just wrote, so a case placed on the bound
    // before the fold lands two short of it after and the bound reads
    // the same as the case below it.
    #{ name: "span exactly on the low bound", at: 0x400800,
       rec: [[0x18, 1, 1], [0x0C, 4, 0x00820000],
             [0x00, 4, 0x00020000], [0x04, 4, 0x00010000]], glob: [] },
    #{ name: "span over the high bound", at: 0x400800,
       rec: [[0x18, 1, 1], [0x10, 4, 0x00C80000],
             [0x00, 4, 0x00010000], [0x04, 4, 0x00020000]], glob: [] },
    #{ name: "span exactly on the high bound", at: 0x400800,
       rec: [[0x18, 1, 1], [0x10, 4, 0x00920000],
             [0x00, 4, 0x00010000], [0x04, 4, 0x00020000]], glob: [] },
    // The clamp: $204 publishes 516, which is 28 over region 1's bias,
    // and 28 >> 2 plus 7 is 14, one past the ceiling.
    #{ name: "award at the clamp", at: 0x400018,
       rec: [[0x18, 1, 1], [0x36, 1, 2], [0x14, 4, 0xFFFF0000],
             [0x10, 4, 0x02040000], [0x2A, 4, 0x00200000],
             [0x1B, 1, 1]], glob: [] },
    // A CASE WHOSE VELOCITIES DIFFER ON THE TWO AXES. Every case above
    // leaves them zero or sets one, so dropping either integration adds
    // nothing to nothing and reads as agreement.
    #{ name: "both axes integrate", at: 0x400800,
       rec: [[0x18, 1, 1], [0x00, 4, 0x00030000],
             [0x04, 4, 0x00050000]], glob: [] },
    // Parked far back, as the skip group above parks it: the tile words
    // stay at the $FFFF the entry writes, so a port that starts them at
    // zero is caught here and nowhere else.
    #{ name: "parked behind the course", at: 0x400800,
       rec: [[0x18, 1, 1], [0x1A, 1, 4], [0x00, 4, 0x00010000],
             [0x0C, 4, 0xFFF80000], [0x10, 4, 0xFFF80000],
             [0x14, 4, 0xFFF80000]], glob: [] },
    // The class test with a landing under it, so that a port which
    // dropped the early return has something to write on the way past.
    #{ name: "class 0A over a landing", at: 0x400800,
       rec: [[0x18, 1, 1], [0x58, 1, 0x0A], [0x36, 1, 2],
             [0x14, 4, 0xFFFF0000], [0x2A, 4, 0x00200000]], glob: [] },
    // A fall from a position off both axes, so the two tile words it
    // records differ and swapping them is visible.
    #{ name: "fall from an off-axis position", at: 0x400800,
       rec: [[0x18, 1, 1], [0x08, 4, 0xFFF70000],
             [0x0C, 4, 0x02380000], [0x10, 4, 0x04700000]], glob: [] },
    #{ name: "the snapshot words follow the position", at: 0x400800,
       rec: [[0x18, 1, 1], [0x0C, 4, 0x02380000],
             [0x10, 4, 0x04700000], [0x14, 4, 0x00010000]], glob: [] },
];

// ATARI'S BREAK LIST, AND OURS. Neither address is spelled here: the
// map knows where Atari put the cell and the ELF knows where the linker
// put our copy, which are the two objects the two legs plant.
import "../../build/memmap" as mm;
let rom_break = mm::at().sis_anim_break;
let sym = open_lenient("marblemadness", SUB_SET);
sym.load_elf("build/rom3.elf");
let our_break = sym.address(0, "sis_anim_break");

// EACH LEG'S AWARD TABLE. Atari's is at the mapped cell and ours is
// wherever the linker put the carried array; the entries are frame
// addresses, so the two lists differ entry for entry and agree index
// for index.
let stock = open_lenient("marblemadness", STOCK_SET);
let rom_awards = [];
let our_awards = [];
// THE CELL IS sis_awardlong AND OUR ARRAY IS sis_awardanim, which is
// the one place the two names differ.
let award_at = mm::at().sis_awardlong;
let our_award_at = sym.address(0, "sis_awardanim");
for i in 0..17 {
    rom_awards.push(h::rd32(stock, award_at + i * 4));
    our_awards.push(h::rd32(sym, our_award_at + i * 4));
}

let rom = leg(STOCK_SET, cases);
let ours = leg(SUB_SET, cases);

let agreed = 0;
for i in 0..cases.len() {
    let a = rom[i];
    let b = ours[i];
    if a.len() != b.len() {
        throw cases[i].name + ": snapshot lengths differ";
    }
    for k in 0..a.len() - 2 {
        if a[k] != b[k] {
            throw cases[i].name + ": slot " + k + " is $" + a[k].to_hex()
                  + " in the ROM and $" + b[k].to_hex() + " in ours";
        }
    }
    // AND EACH LEG NAMES ITS OWN BREAK LIST. The cursor is the last slot
    // snap() pushes from the record; a leg that planted nothing, or
    // planted something else, fails here.
    let rom_cur = a[a.len() - 2];
    let our_cur = b[b.len() - 2];
    if rom_cur == 0 {
        // AND A CASE THAT PLANTS NOTHING PLANTS NOTHING ON BOTH LEGS.
        if our_cur != 0 {
            throw cases[i].name + ": the ROM planted no cursor and we "
                  + "planted $" + our_cur.to_hex();
        }
    } else if rom_cur != rom_break {
        throw cases[i].name + ": the ROM leg's cursor is $"
              + rom_cur.to_hex() + ", not Atari's break list";
    } else if our_cur != our_break {
        throw cases[i].name + ": our cursor is $" + our_cur.to_hex()
              + ", not our break list";
    }

    // AND THE AWARD ANIMATION IS A FRAME FROM EACH LEG'S OWN TABLE. The
    // index the routine picks is the case's business; what this says is
    // that neither leg wrote anything that is not in its table, which a
    // port reaching the wrong array would fail.
    let rom_anim = a[a.len() - 1];
    let our_anim = b[b.len() - 1];
    if (rom_anim == 0) != (our_anim == 0) {
        throw cases[i].name + ": one leg planted an award animation and "
              + "the other did not, $" + rom_anim.to_hex() + " and $"
              + our_anim.to_hex();
    }
    if rom_anim != 0 {
        if rom_awards.index_of(rom_anim) < 0 {
            throw cases[i].name + ": the ROM leg's award animation $"
                  + rom_anim.to_hex() + " is not in Atari's table";
        }
        if our_awards.index_of(our_anim) < 0 {
            throw cases[i].name + ": our award animation $"
                  + our_anim.to_hex() + " is not in our table";
        }
        if rom_awards.index_of(rom_anim) != our_awards.index_of(our_anim) {
            throw cases[i].name + ": the two legs chose different award "
                  + "entries";
        }
    }
    agreed += 1;
}

// THE WITNESS, so that no case above can agree vacuously. Cases that
// all produce the SAME snapshot are cases that reached the same arm,
// however many of them there are, and a port broken in the arms they
// missed would pass every one. This counts distinct snapshots on
// Atari's leg: if the table ever stops driving the routine, whether
// because a fixture went stale or because an arm moved, the count
// falls and this fails before the comparison above reports green.
let seen = [];
for i in 0..rom.len() {
    let key = "";
    for k in 0..rom[i].len() { key += rom[i][k].to_hex() + ","; }
    let fresh = true;
    for j in 0..seen.len() { if seen[j] == key { fresh = false; } }
    if fresh { seen.push(key); }
}
if seen.len() < 20 {
    throw "121b8 two-leg: only " + seen.len() + " distinct outcomes over "
          + cases.len() + " cases, so the table has stopped driving the arms";
}
print("121b8 two-leg ok: " + agreed + " cases agree, " + seen.len()
      + " distinct outcomes");
