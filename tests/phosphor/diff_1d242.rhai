// diff_1d242.rhai - ROM-vs-C differential for the $1D242
// acid stepper. Stages a scratch slot, its target
// record, and the player scan pair, calls the entry, then
// asserts the velocity longs, the stamped frame, the
// link, and the flag byte. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1d242.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS romset-mod EXPLICITLY, because the machine
// --machine builds is Atari's own chips. NAME THE EDIT:
// drop the open and every vector below passes with
// sis_acid_move deleted.
//
// No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte, long, and table link the routine reads. The slot
// lives at $400500, its target record at $400540, and the
// player scan walks the live $400018 table under the
// staged $400396 count (no boot means the caller's demo
// state cannot leak in). $1D242 takes the slot address as
// one stack long.

import "mach" as h;

// Stage the slot words, link the target record, and stage
// the player scan pair.
fn stage(m, px, py, xvel, rec0, rec1, idx, n, p0live, p0idx) {
    h::poke32(m, 0x400500 + 0x0C, px);
    h::poke32(m, 0x400500 + 0x10, py);
    h::poke32(m, 0x400500, xvel);
    h::poke32(m, 0x400500 + 0x2C, 0x400540);
    h::poke8(m, 0x400540, rec0);
    h::poke8(m, 0x400540 + 1, rec1);
    h::poke8(m, 0x400500 + 0x1B, idx);
    h::poke16(m, 0x400396, n);
    if p0live == 1 {
        h::poke8(m, 0x400018 + 0x18, 1);
        h::poke8(m, 0x400018 + 0x1B, p0idx);
    } else {
        h::poke8(m, 0x400018 + 0x18, 0);
    }
    if n > 1 {
        h::poke8(m, 0x400018 + 0xE2 + 0x18, 0);
    }
}

// Call the $1D242 entry with the scratch slot address.
// THE FOUR SEQUENCES, BY SYMBOL AND NOT BY ADDRESS. $1D242 plants the
// address of one of four frame scripts in the record, and our .rodata
// carries all four now, so the address this reads back is ROM3's and
// not the cartridge's. ROM3 links with --gc-sections, which promises
// nothing about data order, so resolving the symbol is what keeps this
// row from asserting a link layout.
fn seqs(m) {
    m.load_elf("build/rom3.elf");
    let out = #{};
    for n in ["xpos", "ypos", "yneg", "rest"] {
        let a = ();
        try { a = m.address(0, "sis_acidseq_" + n); } catch { a = (); }
        if a == () {
            throw "no symbol sis_acidseq_" + n + " in build/rom3.elf: " +
                  "is the sequence still carried?";
        }
        out[n] = a;
    }
    out
}

fn call_1d242(m) {
    h::plant(m, 0x401280, 0x1D242, "1d242", 60, [0x400500]);
}

let m = open_lenient("marblemadness", "build/romset-mod");
let seq = seqs(m);

h::arm_trap(m);

// R0: x-first step toward +x, no match. The counter is
// seeded nonzero because $1D30C clears it on every call and
// nothing asserted that: a port that left it alone passed
// every vector here, and the pool would then animate on the
// stale count for one frame.
stage(m, 0, 0, 0, 5, 7, 0, 2, 0, 0);
h::poke8(m, 0x400500 + 0x24, 9);
call_1d242(m);
if m.read(0, 0x400500 + 0x24) != 0 {
    throw "r0: the counter was not cleared: " +
        m.read(0, 0x400500 + 0x24);
}
if h::rd32(m, 0x400500) != 0x80000 {
    throw "r0: want x velocity";
}
if h::rd32(m, 0x400500 + 0x04) != 0 {
    throw "r0: want y velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != seq.xpos {
    throw "r0: want +x frame";
}
if h::rd32(m, 0x400500 + 0x3A) != seq.xpos {
    throw "r0: want link";
}
if m.read(0, 0x400500 + 0x25) != 2 {
    throw "r0: want flag clear";
}
print("r0 ok");

// R1: y-first step toward +y with a player match.
stage(m, 0, 0, 1, 3, 9, 6, 2, 1, 6);
call_1d242(m);
if h::rd32(m, 0x400500 + 0x04) != 0x80000 {
    throw "r1: want y velocity";
}
if h::rd32(m, 0x400500) != 0 {
    throw "r1: want x velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != seq.ypos {
    throw "r1: want +y frame";
}
if m.read(0, 0x400500 + 0x25) != 1 {
    throw "r1: want flag set";
}
print("r1 ok");

// R2: y-first step toward -y.
stage(m, 0, 0x480000, 1, 0, 3, 0, 0, 0, 0);
call_1d242(m);
if h::rd32(m, 0x400500 + 0x04) != 0xFFF80000 {
    throw "r2: want -y velocity";
}
if h::rd32(m, 0x400500) != 0 {
    throw "r2: want x velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != seq.yneg {
    throw "r2: want -y frame";
}
if m.read(0, 0x400500 + 0x25) != 2 {
    throw "r2: want flag clear";
}
print("r2 ok");

// R3: arrival steps nothing.
stage(m, 0, 0, 0, 0, 0, 7, 2, 1, 6);
call_1d242(m);
if h::rd32(m, 0x400500) != 0 {
    throw "r3: want x velocity clear";
}
if h::rd32(m, 0x400500 + 0x04) != 0 {
    throw "r3: want y velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != seq.rest {
    throw "r3: want zero frame";
}
if m.read(0, 0x400500 + 0x25) != 2 {
    throw "r3: want flag clear";
}
print("r3 ok");

// R4: STEPPING LEFT ANIMATES AS THOUGH STILL. Three of the
// four arms name a direction and a NEGATIVE column is not
// one of them: $1D2D2 takes `ble` to the resting sequence,
// so a pool moving left gets the same $20F24 an arrived
// pool gets. Only r3 reached that sequence before, by
// arriving, so a port that invented an XNEG passed. The
// tile is 6 and the node is 0, so the step is -8 and the
// sequence must still be the resting one.
stage(m, 0x300000, 0, 0, 0, 0, 0, 0, 0, 0);
call_1d242(m);
if h::rd32(m, 0x400500) != 0xFFF80000 {
    throw "r4: want -x velocity, got $" +
        h::rd32(m, 0x400500).to_hex();
}
if h::rd32(m, 0x400500 + 0x3E) != seq.rest {
    throw "r4: a left step has no sequence of its own: got $" +
        h::rd32(m, 0x400500 + 0x3E).to_hex();
}
print("r4 ok");

// R5: THE REGION IS TESTED TWICE AND BOTH TESTS MATTER.
// $1D32C asks whether the player is in the pool's region
// and $1D332 asks whether that region is SIX. r1 matches
// with a 6 and r3 mismatches, so nothing here ever had the
// two agree on a value that is not 6 - a port that dropped
// the second test passed. Pool and player are both in
// region 5, so the limit must stay at 2.
stage(m, 0, 0, 0, 5, 7, 5, 2, 1, 5);
call_1d242(m);
if m.read(0, 0x400500 + 0x25) != 2 {
    throw "r5: region 5 is not region 6: limit went to " +
        m.read(0, 0x400500 + 0x25);
}
print("r5 ok");

// R6: THE SCAN WALKS PAST PLAYER ZERO. Every vector above
// leaves player 1 dead, so the loop's stride and its bound
// are untested: a port that looked only at sis_slots[0]
// passed all of them. Here player 0 is DEAD and player 1
// is live in region 6, which only a scan that advances
// $E2 and tests against the count can see.
stage(m, 0, 0, 0, 3, 9, 6, 2, 0, 0);
h::poke8(m, 0x400018 + 0xE2 + 0x18, 1);
h::poke8(m, 0x400018 + 0xE2 + 0x1B, 6);
call_1d242(m);
if m.read(0, 0x400500 + 0x25) != 1 {
    throw "r6: the scan stopped at player 0: limit is " +
        m.read(0, 0x400500 + 0x25);
}
print("r6 ok");

// R7: THE STATUS MUST BE EXACTLY ONE. $1D320 is `cmpi.b
// #1`, not a test for nonzero, so a player in some other
// live state does not drop the limit. Every vector above
// stages a player as either 1 or 0, so a port spelling the
// test `!= 0` passed all of them. Here the player is in the
// pool's region, that region is 6, and only the status
// differs.
stage(m, 0, 0, 0, 3, 9, 6, 2, 1, 6);
h::poke8(m, 0x400018 + 0x18, 2);
call_1d242(m);
if m.read(0, 0x400500 + 0x25) != 2 {
    throw "r7: a status of 2 is not 1: limit went to " +
        m.read(0, 0x400500 + 0x25);
}
print("r7 ok");

print("diff_1d242: 8 vectors ok");
