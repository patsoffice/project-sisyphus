// $264AA, the sight builder, ported as sis_sight - and THE FIRST BOARD
// INSTRUMENT IT HAS EVER HAD. diff_1281c steps over this entry on the
// belief that it was unported, which has been false since sis_sight was
// tagged; every other check on it has been a host fixture.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_264aa.rhai \
//     --machine marblemadness <roms>
//
// WHY IT EXISTS. src/phys.c carries sis_height, a SECOND PORT OF $177F8
// beside src/slots.c's sis_177f8 - the fourth duplicate in this tree,
// after sis_1281c/sis_gate, sis_hitbox/sis_extents and
// sis_25b40/sis_windrose. The two have drifted in four places, every
// one settled against the listing and every one favouring sis_177f8:
//
//   $17818/$17822  sis_probebias is ONE CELL READ TWICE - the long
//                  biases the direction, its low word biases the row.
//                  sis_height takes the long as a `parity` argument and
//                  the row half from `s98a`, a context field wired to 0
//                  everywhere. boardsight.c flagged it itself:
//                  "UNCONFIRMED: ROM reads ($40098A); unread here".
//   $178E8/$17918  `andi.w #0x7f` where sis_height has `& 0xFF7F`,
//                  which keeps the $F000 nibble the test above it just
//                  matched on.
//   $1789C         `movea.l (A0),A1` - the level record dereferenced -
//                  where sis_height adds `terrain`, wired to 0.
//   $17854         `subq.l #0x2` on the shift byte before it indexes
//                  the playfield. sis_height has no subtraction, and
//                  test_sight staged its long two bytes along to match.
//
// THE COLLAPSE IS NOT LANDED, AND THIS FILE IS WHY IT CAN BE RETRIED.
// Deleting sis_height and pointing sis_sight at sis_177f8 passes `make
// check`, `lint-c`, `audit`, `analyze` and `coverage`, and then FAULTS
// IN ATTRACT: an address error at frame 2445, pc $36626, reading
// $60FF6D. That pc is rd_inner(r, 0x58)'s SECOND dereference inside
// sis_extents - the type-4 arm chasing a record's seq_cur - so the
// record's +$58 is holding garbage by then. HEAD takes no exception
// through frame 2600 and the collapsed tree takes exactly one, measured
// both ways.
//
// THE HYPOTHESIS TO TEST NEXT, not a conclusion: the corrected height
// query passes more rows, so sis_sight's emit cursor advances further,
// and a kind-2 run starting at slot+$2C overruns its five triples at
// +$4A into way_head, way_cur, span, target and seq_cur. Count the
// emits per call on both sides before believing it - five theories
// about the neighbouring $19E42 byte were wrong for exactly the reason
// that they were reasoned rather than counted.
//
// What this file settles either way is the OUTPUT: these vectors come
// from Atari's own entry, so whatever replaces fixture C cannot be
// tuned to our port the way fixture C was.
//
// Call shape: `link.w A6,-$2C` then a movem of ten, so the arguments
// are at A6+$8 and A6+$C - $264B2 reads the slot and $264B6 the KIND as
// the second long's low word. A KIND ABOVE 2 TAKES ITS RECORD IN A1,
// which no stack-argument plant can reach, so this file covers kinds 0
// and 1 and says so rather than pretending; $19E42's path is the one
// left out and oracle_effects.rhai is where it is argued.
//
// The two pieces of loop state are RAM, not registers: $264BA puts
// $40074E's address in A3 and $264C0 puts $400988's - sis_probebias -
// in the frame. Both are read back here, which is what makes this file
// the witness for src/phys.c's write-through.

import "mach" as h;

fn clear_slot(m) {
    for i in 0..0xE2 {
        h::poke8(m, 0x400900 + i, 0);
    }
}

// Fill the emit run with a sentinel so a triple the ROM does NOT write
// is distinguishable from one it writes as zero. $264F6 clears ONE word
// per six-byte entry, and the board confirms it: an untouched triple
// comes back `[0 a5a5 a5a5]`, first word cleared and the other two
// still poison. A port that cleared all three - which ours did once -
// cannot produce that.
fn poison(m, base, n) {
    for i in 0..(n * 3) {
        h::poke16(m, 0x400900 + base + i * 2, 0xA5A5);
    }
}

fn trips(m, base, n) {
    let out = [];
    for i in 0..n {
        out.push([h::rd16(m, 0x400900 + base + i * 6),
                  h::rd16(m, 0x400900 + base + i * 6 + 2),
                  h::rd16(m, 0x400900 + base + i * 6 + 4)]);
    }
    out
}

fn fmt(got) {
    let s = "";
    for t in got {
        s += " [" + t[0].to_hex() + " " + t[1].to_hex() + " " +
             t[2].to_hex() + "]";
    }
    s
}

fn expect(label, got, want) {
    if got.len() != want.len() {
        throw label + ": length " + got.len() + " want " + want.len();
    }
    for i in 0..got.len() {
        if got[i][0] != want[i][0] || got[i][1] != want[i][1] ||
           got[i][2] != want[i][2] {
            throw label + ": triples differ\n  got " + fmt(got) +
                "\n  want" + fmt(want);
        }
    }
}

// Stage one slot and plant the entry. `mode` picks the count and the
// band; the position longs at +$0C/+$10/+$14 are fixed, and `sx`/`sy`
// are the +$1E pair whose HIGH word is the band base and LOW word the
// window $26972 compares the height against.
fn run(m, label, kind, mode, sx, sy) {
    h::budget(m, 5);
    clear_slot(m);
    h::poke32(m, 0x400900 + 0x0C, 0x00900000);
    h::poke32(m, 0x400900 + 0x10, 0x00900000);
    h::poke32(m, 0x400900 + 0x14, 0x003F8000);
    h::poke16(m, 0x400900 + 0x1E, sx);
    h::poke16(m, 0x400900 + 0x20, sy);
    h::poke8(m, 0x400900 + 0x1A, mode);
    h::poke8(m, 0x400900 + 0x1C, 9);
    // $26510's kind-0 guard: a nonzero +$58 that is neither $0A nor a
    // +$59 of $FF returns early with +$1C cleared. Both stay 0 here, so
    // every vector below reaches the walk.
    h::poke8(m, 0x400900 + 0x58, 0);
    h::poke8(m, 0x400900 + 0x59, 0);
    poison(m, 0x38, 5);
    h::poke32(m, 0x40074E, 0);
    h::poke32(m, 0x400988, 0);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x264AA, label, 20, [0x400900, kind]);
    #{
        "trips": trips(m, 0x38, 5),
        "cur": h::rd32(m, 0x40074E),
        "bias": h::rd32(m, 0x400988),
        "vis": m.read(0, 0x400900 + 0x1C),
    }
}

// TERRAIN FIRST, and this is the whole reason the file runs frames
// before it plants anything. The height query reads the playfield
// through $A00000 and the level record through $400474, so on a cold
// machine every row answers the same way and the walk sees nothing.
// Attract plays a real level, which is what gives it something to see -
// and is also why a host fixture cannot hold these vectors: its tables
// are invented, where these are the ROM's.
// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $264AA is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
//
// THE WARMUP COMES AFTER IT, not before: the 600 frames are what this
// file's vectors need the machine to have run, and running them on a
// machine that is then thrown away warms nothing.
let m = open_lenient("marblemadness", "build/romset-mod");

m.run_frames(600);
h::arm_trap(m);

let poisoned = [0, 0xA5A5, 0xA5A5];

// V0: kind 0 in mode 1, the five-row band. FOUR of the five triples
// are written and the fifth is left poisoned past its cleared first
// word, with the cursor ending at slot+$50 - $38 plus four sixes,
// which is $264F6's `addq.l #6` four times.
let v0 = run(m, "k0 mode1", 0, 1, 0x0040, 0x0040);
expect("k0 mode1", v0.trips, [
    [0x6CE0, 0x0030, 0x0031],
    [0x6CE0, 0x0038, 0x0031],
    [0x6CE0, 0x0048, 0x0031],
    [0x6CE0, 0x0050, 0x0031],
    poisoned,
]);
if v0.cur != 0x400950 {
    throw "k0 mode1: cursor " + v0.cur.to_hex() + " want $400950";
}
if v0.vis != 9 {
    throw "k0 mode1: visibility " + v0.vis + " want 9 kept";
}

// V1: kind 1 is the non-player flag and takes the THREE-row count,
// which $265FE sets for every kind under 2 outside modes 1/2/5/9 -
// two written, cursor at $44.
let v1 = run(m, "k1 mode0", 1, 0, 0x0040, 0x0040);
expect("k1 mode0", v1.trips, [
    [0x6CE0, 0x0038, 0x001F],
    [0x6CE0, 0x0048, 0x001F],
    poisoned, poisoned, poisoned,
]);
if v1.cur != 0x400944 {
    throw "k1 mode0: cursor " + v1.cur.to_hex() + " want $400944";
}

// V2: kind 0 in mode 0 takes that same three-row count, so the MODE
// and not the kind is what widens the band. Same answer as V1, which
// is the point of having both.
let v2 = run(m, "k0 mode0", 0, 0, 0x0040, 0x0040);
expect("k0 mode0", v2.trips, [
    [0x6CE0, 0x0038, 0x001F],
    [0x6CE0, 0x0048, 0x001F],
    poisoned, poisoned, poisoned,
]);

// V3: mode 4 is one of the three $26528 returns on - 4, 6 and $0A -
// and it returns AFTER the clear loop, so all five first words are
// zero, all ten other words keep their poison, and the cursor is left
// at the run's base having never advanced.
let v3 = run(m, "k0 mode4", 0, 4, 0x0040, 0x0040);
expect("k0 mode4", v3.trips,
       [poisoned, poisoned, poisoned, poisoned, poisoned]);
if v3.cur != 0x400938 {
    throw "k0 mode4: cursor " + v3.cur.to_hex() + " want $400938";
}

// V4: THE WINDOW MOVES THE ANSWER AND NOT THE COUNT. +$20's low word
// is the `local_c` that $26972 compares the height against; raising it
// from $40 to $300 keeps all four rows and changes every third word
// from $31 to $2F1. That is the arm the retired height query could not
// have reached correctly - its row bias was wired to zero where
// $17822 takes sis_probebias's low word.
let v4 = run(m, "k0 far", 0, 1, 0x0040, 0x0300);
expect("k0 far", v4.trips, [
    [0x6CE0, 0x0030, 0x02F1],
    [0x6CE0, 0x0038, 0x02F1],
    [0x6CE0, 0x0048, 0x02F1],
    [0x6CE0, 0x0050, 0x02F1],
    poisoned,
]);

print("264aa ok: 5 vectors, two kinds, the one-word clear and the " +
      "$40074E cursor");
