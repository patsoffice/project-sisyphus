// diff_1a444.rhai - ROM-vs-C differential for $1A444, the terrain
// build driver.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a444.rhai \
//     --machine marblemadness <roms>
//
// The driver the whole terrain chain hangs off. Per band of 24
// rows it clears the cell block, paints every run through $1AD54,
// applies a patch list, classifies each row through $1AA38, and
// emits pairs of rows through $1A9CC.
//
// WHERE THE STAGING LIVES, which is the whole fixture problem here.
// The cell block is $400A9C through $401C47 and the routine clears
// ALL of it on the way out, so nothing may be staged inside it -
// including the stack. Every other differential in this tree uses
// a stack top of $401280; that address is inside the block, so
// this one runs on $401F80 and stages above $401C48 instead.
//
// THE FINAL CLEAR ALSO ERASES THE EVIDENCE. After a complete run
// the cell block is zero, so the only things left to read are
// $40065E, the heartbeat, and whatever reached the playfield.
// Anything about the patch list or the per-band clear has to be
// observed mid-flight, which is what the run_until addresses below
// are for:
//
//   sis_strip_paint  one run is about to be painted (its args are on
//           sp). THIS USED TO BREAK AT $1AD54 and had to move when that
//           routine was substituted: this file runs on the patched
//           image, where sis_terrain_build calls the port directly and
//           the ROM entry is never executed. The pushed layout is the
//           same, a pointer then four longs, so only the address moved.
//   $2FFB8  a bank arm is about to happen (its arg is on sp)
//
// THE TWO BANK ARMS ARE ALSO THE CLOCK. $1A4CE and $1A5A6 were the two
// other stopping points and they were addresses INSIDE Atari's body, so
// they went when the port did. They are not missed: the first arm
// happens immediately after the per-band clear and the second
// immediately after the patch list, so stopping at the first $2FFB8
// says the clear is done and stopping at the second says the list is.
// `to_patch_done` below is that second stop.
//
// THE RECORD'S +$00 IS THE KEY TABLE $1AA38 WALKS, and on the board
// it points into the bank window - which is why $1A444 arms the
// window before the classifier loop. The fixture stages a plain-RAM
// chain there instead, terminated at its first entry, so the test
// never reads the window at all.
//
// $1ABD4 DOES NOT TERMINATE ON A MISS, so the search table has to
// contain every code the classifier can produce. The cell block is
// cleared before the rows are classified, so every group is four
// zeros and classifies to 0; a table holding 0 is enough.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// THE BANK TABLE THIS LEG READS IS OURS. sis_terrainbank was carried,
// so $24994 is six bytes nothing here looks at and K5's negative entry
// has to go into ROM3. Resolved because the address moves every build.
let SYM_TBANK = m.address(0, "sis_terrainbank");
if SYM_TBANK == () {
    throw "1a444: sis_terrainbank did not resolve, so K5 could not " +
        "stage the negative bank byte it exists to check";
}

// $1AA38 AND $1A9CC WERE SUBSTITUTED BEFORE THIS ROUTINE WAS, so the C
// calls sis_tclassify and sis_paint_row by name and their ROM entries
// are never reached. Nothing here breaks on either - what the vectors
// below watch is the bank arms, the painter and the block itself - but both
// still RUN, which is why the key table and the search bounds are
// staged as carefully as they are. $1AD54 and $2FFB8 are Atari's.

const SP = 0x401F80;
const REC = 0x401C80;
const STREAM = 0x401D00;
const HDRS = 0x401D80;
const SRCH = 0x401E00;
const KEYTAB = 0x401E80;
const CELLS = 0x400A9C;
const BEAT = 0x4003F0;

let vectors = 0;

// Run to the SECOND bank arm, which is the patch list's end: step over
// the first, let the run loop and the list happen, stop at the next.
//
// THE STOP IS THE PORT'S SYMBOL AND NOT $2FFB8. $1A444 is substituted
// and so is $2FFB8, so our C calls sis_bank_read directly: the ROM
// entry is never executed and a stop there would miss, which run_until
// reports as a throw rather than a quiet pass. The argument is still
// the long at sp+4, because that is where the m68k ABI puts it either
// way, so every vector below reads the same slot it always did.
fn to_patch_done(m) {
    m.run_until(0, m.address(0, "sis_bank_read"), 60);
    let sp = m.regs(0)["A7"];
    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
    m.run_until(0, m.address(0, "sis_bank_read"), 60);
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Stage a record, a stream, and everything the three callees need.
// `stream` is an array of words laid down from $401D00.
fn stage(m, height, runs, count, stream) {
    h::budget(m, 1);
    h::arm_trap(m);

    // $1AD54's tail calls $2BC5C, whose last act ($1010A) UNMASKS
    // interrupts - and on an unbooted machine the VBLANK handler
    // then faults, which is the limitation bead fjs6 records. Any
    // vector here that lets a run finish would trip it.
    //
    // Neutralising it is not a dodge: the port STAGES that request
    // instead of performing it, so an rts in its place is exactly
    // the C's own contract. diff_1ad54 pins the flag word handed to
    // it by breaking there, which is the other half of the same
    // split.
    m.poke(0, 0x2BC5C, 0x4E);
    m.poke(0, 0x2BC5C + 1, 0x75);

    // AND THE PORT'S OWN ENTRY, because the poke above stopped
    // reaching anything. $1AD54 is substituted and so is $2BC5C, so
    // our C calls sis_bank_select directly: Atari's entry is never
    // executed and an rts written over it neutralises nothing. The
    // unmask the comment above is about then happens after all, and
    // the VBLANK handler it lets in faults on an unbooted machine -
    // project-sisyphus-mgd4, reached here through fjs6's limitation.
    //
    // NAME THE EDIT THAT MAKES THIS FAIL: delete these two pokes and
    // the heartbeat vectors below, which are the ones that let a run
    // finish, take an address error in sis_vblank_isr with the
    // interrupt frame's saved PC odd.
    let BSEL = m.address(0, "sis_bank_select");
    if BSEL == () {
        throw "1a444: sis_bank_select did not resolve, so the unmask " +
            "it performs would be left live for every vector here";
    }
    m.poke(0, BSEL, 0x4E);
    m.poke(0, BSEL + 1, 0x75);

    // the level record, above the cell block
    for j in 0..0x40 {
        h::poke16(m, 0x401C80 + j * 2, 0);
    }
    h::poke32(m, 0x400474, 0x401C80);
    h::poke32(m, 0x401C80 + 0x00, 0x401E80);  // $1AA38's key table
    h::poke32(m, 0x401C80 + 0x08, 0x401D00);  // the stream
    h::poke16(m, 0x401C80 + 0x18, height);
    h::poke16(m, 0x401C80 + 0x1A, runs);
    h::poke32(m, 0x401C80 + 0x1C, 0x401D80);  // the run headers
    h::poke32(m, 0x401C80 + 0x20, 0x401E40);  // $1AD54's stream table
    h::poke16(m, 0x401C80 + 0x24, count);

    // $1AD54's height stream: one sample then the wrap sentinel
    h::poke32(m, 0x401E40, 0x401E60);
    h::poke8(m, 0x401E60, 7);
    h::poke8(m, 0x401E61, 0x80);

    // the key table, terminated at its first entry
    h::poke32(m, 0x401E80, 0xFFFFFFFF);

    // $1ABD4's table: a 0 for the all-zero groups. The routine
    // writes the far end itself, from the record's count.
    h::poke16(m, 0x401E00, 0);
    h::poke16(m, 0x401E02, 0xFFFF);
    h::poke32(m, 0x40065A, 0x401E00);

    // The run headers, four words each. Word 1 has to carry a
    // real span: a span of zero sends $1AD54's walk off the end of
    // the cell block and into an address error.
    for j in 0..0x20 {
        h::poke16(m, 0x401D80 + j * 2, 0);
    }
    for j in 0..8 {
        h::poke16(m, 0x401D80 + j * 8 + 2, 0x0101);
    }

    // the stream
    for j in 0..stream.len() {
        h::poke16(m, 0x401D00 + j * 2, stream[j]);
    }

    // the per-row reference words
    for j in 0..0x40 {
        h::poke16(m, 0x400478 + j * 2, 0);
    }

    h::poke8(m, 0x4003F0, 0);
    h::poke16(m, 0x400394, 0);
    h::poke16(m, 0x400662, 0);
    h::poke32(m, 0x401F80, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401F80);
    m.set_reg(0, "pc", 0x1A444);
}

// ---------------- the search table's far end ----------------

// $1A470: base + count * 2 - 2, written before the first band.
stage(m, 24, 0, 2, [0xFFFF]);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40065E), 0x401E00 + 2 * 2 - 2,
     "1a444 sets the search end from the record's count");
vectors += 1;

stage(m, 24, 0, 8, [0xFFFF]);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40065E), 0x401E00 + 8 * 2 - 2,
     "1a444 and it follows the count");
vectors += 1;

// ---------------- the two bank arms ----------------

// The first takes a SIGN-EXTENDED byte from the ROM table at
// $24994, indexed by the word at $400394. Read the table from ROM
// rather than assuming it.
h::budget(m, 1);
let t0 = m.read(0, m.address(0, "sis_terrainbank"));
if t0 > 127 { t0 = t0 - 256; }
// Find an index whose entry DIFFERS from the first, so that the
// indexing vector below can actually tell them apart.
let idx = 0;
let tn = t0;
for j in 1..32 {
    if idx == 0 {
        let v = m.read(0, m.address(0, "sis_terrainbank") + j);
        if v > 127 { v = v - 256; }
        if v != t0 { idx = j; tn = v; }
    }
}
if idx == 0 { throw "1a444 fixture: 24994 has no entry unlike its first"; }
print("24994[0] = " + t0 + ", 24994[" + idx + "] = " + tn);

stage(m, 24, 0, 2, [0xFFFF]);
m.run_until(0, m.address(0, "sis_bank_read"), 60);
let sp = m.regs(0)["A7"];
want(h::rd32(m, sp + 4) & 0xFFFF, t0 & 0xFFFF,
     "1a444 arms first from the 24994 table");
vectors += 1;

stage(m, 24, 0, 2, [0xFFFF]);
h::poke16(m, 0x400394, idx);
m.run_until(0, m.address(0, "sis_bank_read"), 60);
let sp2 = m.regs(0)["A7"];
want(h::rd32(m, sp2 + 4) & 0xFFFF, tn & 0xFFFF,
     "1a444 and 400394 indexes it");
vectors += 1;

// The second arm takes the word at $400662 straight. Reach it by
// running past the first arm's return.
stage(m, 24, 0, 2, [0xFFFF]);
h::poke16(m, 0x400662, 0x0005);
// $1A5A6 is the second arm's SETUP - stopping at $1A5B6 instead
// would step straight over the jsr this vector is here to watch.
to_patch_done(m);
let sp3 = m.regs(0)["A7"];
want(h::rd32(m, sp3 + 4) & 0xFFFF, 5,
     "1a444 arms second from the word at 400662");
vectors += 1;

// ---------------- the patch list ----------------

// A position word is the row in its high byte and the column in
// its low one, and the value goes to the cell's FIRST word.
stage(m, 24, 0, 2, [0x0000, 0x1234, 0xFFFF]);
to_patch_done(m);
want(h::rd16(m, 0x400A9C + 0), 0x1234, "1a444 patches cell 0 at its first word");
vectors += 1;

stage(m, 24, 0, 2, [0x0305, 0x4321, 0xFFFF]);
to_patch_done(m);
want(h::rd16(m, 0x400A9C + (5 + 3 * 22) * 8), 0x4321,
     "1a444 a position is row over column, 22 cells to a row");
vectors += 1;

// Two patches in a row, so the pairs really are consumed in turn.
stage(m, 24, 0, 2, [0x0001, 0x1111, 0x0102, 0x2222, 0xFFFF]);
to_patch_done(m);
want(h::rd16(m, 0x400A9C + 1 * 8), 0x1111, "1a444 consumes patch pairs in turn");
want(h::rd16(m, 0x400A9C + (2 + 22) * 8), 0x2222, "1a444 and then the next");
vectors += 2;

// $FFFE ends a patch list too, and is NOT written as a patch.
stage(m, 48, 0, 2, [0x0000, 0x5555, 0xFFFE, 0xFFFF]);
to_patch_done(m);
want(h::rd16(m, 0x400A9C + 0), 0x5555, "1a444 FFFE ends the list");
vectors += 1;

// ---------------- the per-band clear ----------------

// $1A4C4 clears $420 longs, which stops SHORT of the block: the
// long at $420*4 is left as it was, and only the tail clear on the
// way out reaches it.
stage(m, 24, 0, 2, [0xFFFF]);
for j in 0..0x470 {
    h::poke32(m, 0x400A9C + j * 4, 0x5A5A5A5A);
}
m.run_until(0, m.address(0, "sis_bank_read"), 60);
want(h::rd32(m, 0x400A9C + 0x41F * 4), 0, "1a444 the band clear reaches 41F");
want(h::rd32(m, 0x400A9C + 0x420 * 4), 0x5A5A5A5A,
     "1a444 and stops short of 420");
vectors += 2;

// The tail clear covers the whole block, computed from its ends.
stage(m, 24, 0, 2, [0xFFFF]);
for j in 0..0x46B {
    h::poke32(m, 0x400A9C + j * 4, 0x5A5A5A5A);
}
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x400A9C + 0x46A * 4), 0, "1a444 the tail clear reaches 46A");
want(h::rd32(m, 0x400A9C + 0x420 * 4), 0, "1a444 and covers what the band left");
vectors += 2;

// ---------------- $1AD54's arguments ----------------

// Run 0 of band 0: the header pointer itself, then the band top
// plus 21, half the top plus 21, the band height, and the run's
// bit.
stage(m, 24, 1, 2, [0x0001, 0xFFFF]);
m.run_until(0, m.address(0, "sis_strip_paint"), 60);
let s4 = m.regs(0)["A7"];
want(h::rd32(m, s4 + 4), 0x401D80, "1a444 passes the run header");
want(h::rd32(m, s4 + 8), 0 + 0x15, "1a444 passes the band top plus 21");
want(h::rd32(m, s4 + 12), 0 + 0x15, "1a444 passes half the top plus 21");
want(h::rd32(m, s4 + 16), 24, "1a444 passes the band height");
want(h::rd32(m, s4 + 20), 1, "1a444 passes the run's bit");
vectors += 5;

// A run whose bit is CLEAR gets a zero, which is what gates the
// paint. Bit 0 of the word is run 0's.
stage(m, 24, 1, 2, [0x0000, 0xFFFF]);
m.run_until(0, m.address(0, "sis_strip_paint"), 60);
let s5 = m.regs(0)["A7"];
want(h::rd32(m, s5 + 20), 0, "1a444 a clear bit passes zero");
vectors += 1;

// Run 1 takes bit 1 of the same word, and the header advances by
// eight.
stage(m, 24, 2, 2, [0x0002, 0xFFFF]);
m.run_until(0, m.address(0, "sis_strip_paint"), 60);
m.run_until(0, m.address(0, "sis_strip_paint"), 60);
let s6 = m.regs(0)["A7"];
want(h::rd32(m, s6 + 4), 0x401D80 + 8, "1a444 the header advances by eight");
want(h::rd32(m, s6 + 20), 1, "1a444 and run 1 takes bit 1");
vectors += 2;

// The second band's row arguments come from a top of 24.
stage(m, 48, 1, 2, [0x0001, 0xFFFE, 0x0001, 0xFFFF]);
m.run_until(0, m.address(0, "sis_strip_paint"), 60);
m.run_until(0, m.address(0, "sis_strip_paint"), 60);
let s7 = m.regs(0)["A7"];
want(h::rd32(m, s7 + 8), 24 + 0x15, "1a444 band 1 passes a top of 24 plus 21");
want(h::rd32(m, s7 + 12), 12 + 0x15, "1a444 and half of it plus 21");
vectors += 2;

// ---------------- the band height ----------------

// A level of 30 rows gives a full band then a remainder of 6.
//
// THE TWO STOPS HAVE TO BE ONE RUN'S, which is what the unmask poke in
// stage() buys and nothing else here does. With the handler live this
// vector read 24 for band 1 against a staged height of 30, carrying
// the 45 and 33 of the 48-row vector above: the second stop was a
// re-entry's band 0, three frames later, and not this run's band 1.
stage(m, 30, 1, 2, [0x0001, 0xFFFE, 0x0001, 0xFFFF]);
m.run_until(0, m.address(0, "sis_strip_paint"), 60);
let s8 = m.regs(0)["A7"];
want(h::rd32(m, s8 + 16), 24, "1a444 a 30-row level starts with a full band");
m.run_until(0, m.address(0, "sis_strip_paint"), 60);
let s9 = m.regs(0)["A7"];
want(h::rd32(m, s9 + 16), 6, "1a444 and the last band is the remainder");
vectors += 2;

// ---------------- the heartbeat ----------------

// Bumped once per run and once per classified row.
stage(m, 24, 0, 2, [0xFFFF]);
m.run_until(0, 0x400160, 60);
want(m.read(0, 0x4003F0), 24, "1a444 bumps the beat once per row");
vectors += 1;

stage(m, 24, 3, 2, [0x0000, 0xFFFF]);
m.run_until(0, 0x400160, 60);
want(m.read(0, 0x4003F0), 27, "1a444 and once per run as well");
vectors += 1;

// Two bands of 24 give twice the rows.
stage(m, 48, 0, 2, [0xFFFE, 0xFFFF]);
m.run_until(0, 0x400160, 60);
want(m.read(0, 0x4003F0), 48, "1a444 FFFE runs a second band");
vectors += 1;

// A band whose height comes out zero classifies nothing.
stage(m, 24, 0, 2, [0xFFFE, 0xFFFF]);
m.run_until(0, 0x400160, 60);
want(m.read(0, 0x4003F0), 24, "1a444 a zero-height band classifies nothing");
vectors += 1;

// ---------------- the two loops nothing watched ----------------
//
// EVERYTHING BELOW EXISTS BECAUSE OF A TEETH RUN. The vectors above
// break at $1AD54 and at the bank arms, and when they were written the
// classifier and the painter were ROM entries this fixture went out of
// its way not to enter. Both are ours now, and ten deliberate
// breakages passed everything above: the row parity frozen, the
// reference word not advancing, the classifier striding a group where
// it should stride a row, the painter running once per row rather than
// per pair, the painter striding one row, the row base indexed off the
// band's top instead of its half, and the run stream re-read every run
// or every eight. Stopping on the two symbols is what sees any of it.

let SYM_CLASS = m.address(0, "sis_tclassify");
let SYM_PAINT = m.address(0, "sis_paint_row");
if SYM_CLASS == () || SYM_PAINT == () {
    throw "1a444: the classifier or the painter did not resolve, so " +
        "every arm below would watch a routine that is never called";
}

// Read the arguments of the call the machine has just stopped on and
// step over it, so the next stop is the next call.
fn args_over(m, n) {
    let sp = m.regs(0)["A7"];
    let out = [];
    let i = 0;

    while i < n {
        out.push(h::rd32(m, sp + 4 + i * 4));
        i += 1;
    }
    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
    out
}

// K0: THE CLASSIFIER'S THREE ARGUMENTS, over four rows of one band.
// The parity alternates, the reference word advances one word per row,
// and the group pointer advances a whole row of 22 groups.
stage(m, 24, 0, 2, [0xFFFF]);
for j in 0..0x40 {
    h::poke16(m, 0x400478 + j * 2, 0x100 + j);
}
for j in 0..4 {
    m.run_until(0, SYM_CLASS, 60);
    let a = args_over(m, 3);
    want(a[0], j & 1, "1a444 row " + j + " classifies on its own parity");
    want(a[1] & 0xFFFF, 0x100 + j,
         "1a444 row " + j + " takes the next reference word");
    want(a[2], 0x400A9C + j * 22 * 8,
         "1a444 row " + j + " is a whole row on from the last");
}
vectors += 12;
print("k0 ok");

// K1: AND THE REFERENCE WORDS RUN ON ACROSS BANDS rather than starting
// again, which is what makes the pointer a walk of the level and not of
// the band. Band 1's first row takes word 24.
stage(m, 48, 0, 2, [0xFFFE, 0xFFFF]);
for j in 0..0x40 {
    h::poke16(m, 0x400478 + j * 2, 0x100 + j);
}
for j in 0..24 {
    m.run_until(0, SYM_CLASS, 60);
    args_over(m, 0);
}
m.run_until(0, SYM_CLASS, 60);
let k1 = args_over(m, 3);
want(k1[1] & 0xFFFF, 0x118, "1a444 band 1 carries on through the words");
want(k1[2], 0x400A9C, "1a444 and starts the block again");
vectors += 2;
print("k1 ok");

// K2: THE PAINTER RUNS ONCE PER PAIR OF ROWS, strides two rows of
// cells, and takes its playfield address from the row base table
// indexed by HALF the band plus the pair. Band 0's two first pairs.
stage(m, 24, 0, 2, [0xFFFF]);
m.run_until(0, SYM_PAINT, 60);
let p0 = args_over(m, 2);
want(p0[1], 0x400A9C, "1a444 the painter starts at the block");
want(p0[0], 0xA00000 + h::rd16(m, m.address(0, "sis_pf_rowbase")),
     "1a444 and takes the first row base");
m.run_until(0, SYM_PAINT, 60);
let p1 = args_over(m, 2);
want(p1[1], 0x400A9C + 2 * 22 * 8, "1a444 and strides two rows");
want(p1[0], 0xA00000 + h::rd16(m, m.address(0, "sis_pf_rowbase") + 2),
     "1a444 and the next row base with it");
vectors += 4;

// Twelve pairs for twenty-four rows, and then the band is done: a
// thirteenth call would be the painter running per row.
stage(m, 24, 0, 2, [0xFFFF]);
for j in 0..12 {
    m.run_until(0, SYM_PAINT, 60);
    args_over(m, 0);
}
m.run_until(0, [SYM_PAINT, 0x400160], 60);
want(m.pc(0), 0x400160, "1a444 twenty-four rows are twelve pairs");
vectors += 1;
print("k2 ok");

// K3: THE SECOND BAND'S ROW BASES COME FROM HALF ITS TOP. Band 1 of a
// 48-row level starts at pair 12, which is the only thing that tells
// `band >> 1` from `band` - at band 0 they are the same number.
stage(m, 48, 0, 2, [0xFFFE, 0xFFFF]);
for j in 0..12 {
    m.run_until(0, SYM_PAINT, 60);
    args_over(m, 0);
}
m.run_until(0, SYM_PAINT, 60);
let p2 = args_over(m, 2);
want(p2[0], 0xA00000 + h::rd16(m, m.address(0, "sis_pf_rowbase") + 12 * 2),
     "1a444 band 1 paints from pair 12 of the row bases");
vectors += 1;
print("k3 ok");

// K4: THE RUN STREAM IS ONE WORD PER SIXTEEN RUNS, and the two words
// are chosen so that each wrong cadence reads the SAME BIT of the WRONG
// WORD. $0100 has only bit 8 and $0002 only bit 1, so a word taken
// every run puts a set bit on run 1 and a word taken every eight puts a
// clear bit on run 8; the right cadence is the only one that answers
// 0, 0, 1, 0.
//
// THE FIRST TRY AT THIS USED $0001 TWICE AND A THIRD WORD OF $FFFF, and
// the eight-run cadence passed it: at run 16 that reading takes the
// terminator, whose bit 0 is set, which is the answer the right reading
// gives from the second word. A stream word that is also a sentinel
// answers for both.
// EIGHTEEN RUNS AND NOT SEVENTEEN, which a third mutation settled: at
// seventeen a cadence of one word per THIRTY-TWO runs never takes a
// second word at all, so every run reads the first and run 16's bit 0
// is the zero the right reading also gives. Run 17 is where the two
// part, reading bit 1 of the second word against bit 1 of the first.
stage(m, 24, 18, 2, [0x0100, 0x0002, 0xFFFF]);
let want_bits = [0, 0, 1, 0, 1];
let at_runs = [0, 1, 8, 16, 17];
let seen = 0;
for j in 0..18 {
    m.run_until(0, m.address(0, "sis_strip_paint"), 60);
    let a = args_over(m, 5);
    for k in 0..5 {
        if at_runs[k] == j {
            want(a[4], want_bits[k],
                 "1a444 run " + j + " takes its own bit of its own word");
            seen += 1;
        }
    }
}
want(seen, 5, "1a444 all five runs were seen");
vectors += 6;
print("k4 ok");

// K5: THE BANK BYTE IS SIGN-EXTENDED, which Atari's own table cannot
// show: every entry of sis_terrainbank is under $80, so a port reading
// it unsigned agrees on all six. Poking a negative entry is what
// separates them, and the poke sticks. It goes into OUR array, which is
// what the port reads; the declared int8_t is the whole claim here.
stage(m, 24, 0, 2, [0xFFFF]);
m.poke(0, SYM_TBANK, 0xFF);
m.run_until(0, m.address(0, "sis_bank_read"), 60);
let bk = args_over(m, 1);
want(bk[0], 0xFFFFFFFF, "1a444 a bank byte of $FF arms with -1");
vectors += 1;
m.poke(0, SYM_TBANK, 0x02);
print("k5 ok");

print("diff_1a444 ok: " + vectors + " vectors");
