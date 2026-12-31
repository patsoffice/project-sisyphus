// diff_1d1ec.rhai - ROM-vs-C differential for the $1D1EC
// acid mover. Stages a scratch slot, its target record,
// and the advance tables, calls the entry, then asserts
// the advanced record link, the velocity longs, and the
// stamped frame. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1d1ec.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS romset-mod EXPLICITLY, because the machine
// --machine builds is Atari's own chips. NAME THE EDIT:
// drop the open and every vector below passes with
// sis_acid_walk deleted.
//
// No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte, long, and table link the routine reads. The slot
// lives at $400500, its target record at $400540, and the
// advance tables at $400560/$400580 under the staged
// $400396 count of zero (the $1D242 tail then scans
// nothing, so no boot state can leak in). $1D1EC takes
// the slot address as one stack long.

import "mach" as h;

// Stage the slot words, link the target record and the
// advance table, and quiet the player scan.
fn stage(m, px, py, xvel, rec0, rec1, rec2, tbl, tgt0, tgt1) {
    h::poke32(m, 0x400500 + 0x0C, px);
    h::poke32(m, 0x400500 + 0x10, py);
    h::poke32(m, 0x400500, xvel);
    h::poke32(m, 0x400500 + 0x2C, 0x400540);
    h::poke32(m, 0x400500 + 0x30, tbl);
    h::poke8(m, 0x400540, rec0);
    h::poke8(m, 0x400540 + 1, rec1);
    h::poke8(m, 0x400540 + 2, rec2);
    h::poke8(m, tbl + 24, tgt0);
    h::poke8(m, tbl + 24 + 1, tgt1);
    h::poke16(m, 0x400396, 0);
}

// Call the $1D1EC entry with the scratch slot address.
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

fn call_1d1ec(m) {
    h::plant(m, 0x401280, 0x1D1EC, "1d1ec", 60, [0x400500]);
}

let m = open_lenient("marblemadness", "build/romset-mod");
let seq = seqs(m);

h::arm_trap(m);

// R0: arrival matches, advance fires, x-first step.
stage(m, 0xC00000, 0xFD600000, 0, 24, 0xAC, 6, 0x400560, 3, 4);
call_1d1ec(m);
if h::rd32(m, 0x400500 + 0x2C) != 0x400578 {
    throw "r0: want advanced record link";
}
if h::rd32(m, 0x400500) != 0xFFF80000 {
    throw "r0: want -x velocity";
}
if h::rd32(m, 0x400500 + 0x04) != 0 {
    throw "r0: want y velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != seq.rest {
    throw "r0: want zero frame";
}
if h::rd32(m, 0x400500 + 0x3A) != seq.rest {
    throw "r0: want link";
}
print("r0 ok");

// R1: x mismatch, no advance, x-first step at same record.
stage(m, 0xC00000, 0xFD600000, 0, 25, 0xAC, 6, 0x400560, 3, 4);
call_1d1ec(m);
if h::rd32(m, 0x400500 + 0x2C) != 0x400540 {
    throw "r1: want record link kept";
}
if h::rd32(m, 0x400500) != 0x80000 {
    throw "r1: want +x velocity";
}
if h::rd32(m, 0x400500 + 0x04) != 0 {
    throw "r1: want y velocity clear";
}
if h::rd32(m, 0x400500 + 0x3E) != seq.xpos {
    throw "r1: want +x frame";
}
print("r1 ok");

// R2: negative stride, y-first step. The table sits 8
// above the target so stride -2 lands on it.
h::poke8(m, 0x400578, 10);
h::poke8(m, 0x400578 + 1, 30);
stage(m, 0x500000, 0xA00000, 1, 10, 20, 0xFE, 0x400580, 0, 0);
call_1d1ec(m);
if h::rd32(m, 0x400500 + 0x2C) != 0x400578 {
    throw "r2: want backed-up record link";
}
if h::rd32(m, 0x400500) != 0 {
    throw "r2: want x velocity clear";
}
if h::rd32(m, 0x400500 + 0x04) != 0x80000 {
    throw "r2: want +y velocity";
}
if h::rd32(m, 0x400500 + 0x3E) != seq.ypos {
    throw "r2: want +y frame";
}
print("r2 ok");

// R3: THE ROW ALONE DECIDES IT. r1 above breaks the
// column and r0 and r2 match both, so nothing here ever
// broke the ROW by itself - a port that compared only the
// column would advance in this case and pass every vector
// above it. $1D21C is the second mismatch exit and this
// is the only thing that reaches it: the tile column
// matches the node and the row does not, so the cursor
// must stay where it was staged.
stage(m, 0xC00000, 0xFD600000, 0, 24, 0xAB, 6, 0x400560, 3, 4);
call_1d1ec(m);
if h::rd32(m, 0x400500 + 0x2C) != 0x400540 {
    throw "r3: the row was not compared: cursor moved to $" +
        h::rd32(m, 0x400500 + 0x2C).to_hex();
}
print("r3 ok");

// NO VECTOR FOR THE ABSOLUTE ADVANCE, and the reason is
// worth leaving here because the gap looks real. $1D22C
// adds the scaled index to the list HEAD at +$30 and
// never to the cursor it is replacing, and r0 already
// separates the two: stage() puts the cursor at $400540
// and the head at $400560, so an index of 6 lands at
// $400578 from the head and would land at $400558 from
// the cursor. A vector was written for this and deleted
// once the teeth showed r0 catching the relative reading
// on its own. Do not add it back without first checking
// that r0 has stopped covering it.

print("diff_1d1ec: 4 vectors ok");
