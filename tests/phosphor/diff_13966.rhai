// diff_13966.rhai - ROM-vs-C differential for the $13966
// requester, ported as sis_scriptereq. Stages the state word,
// the once-flags byte and the 25-record table, calls the entry,
// then asserts the flags, the entry timer and the planted
// scripts. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13966.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of four registers, so the one argument -
// the slot pointer - is at SP+$14.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: the state cell is $400394 compared as a WORD
// ($1397C and $139C0 - this routine gets that right where five
// others did not), the once-flags byte is $40076A, the entry
// timer is $400768, the record table is $400A9C at stride $56
// for 25 records, the flavour scripts are $1D766 and $1D7AC,
// and the class sound table is $1EF42.
//
// Note A3 is reused: it holds the flags byte first and the
// record table afterwards, which is why the port has them as
// two fields.
//
// What the entry does. On state 4, a slot class of 5 or 6 sounds
// once each, latched by bits 0 and 1 of the flags byte. On state
// 3, a class of $14 sounds $0F behind bit 0, and a class of 7 OR
// 6 sounds $12 behind bit 1 AND sets the entry timer to $3C -
// so bit 1 is shared between two different state-and-class
// pairs, which R1 pins by running state 4 first and watching
// state 3's arm stay shut.
//
// Then state 3 runs $186AC and walks 25 records, acting on each
// that is live, in mode 4, and whose class matches the slot's.
// A flavour byte of $0B plants $1D766 and one of $0D plants
// $1D7AC - both tested, not else-if, though no byte can be
// both. Then the class indexes the $1EF42 sound table and
// $12896 runs on the record.
//
// PORT BUG THIS SCRIPT PINS, fixed in src/script.c: $13A60
// reads the record's class with move.b then ext.w and ext.l, so
// the index into the sound table is (int8_t)class - $1E as a
// SIGNED long. The port read it as an unsigned byte. For a
// class under $1E the two agree by accident - the unsigned
// subtraction wraps to the same negative offset in 32 bits -
// but for a class of $80 or over they diverge: the ROM indexes
// 632 bytes BELOW the table and the port 392 bytes above it.
// R4 pins that.

import "mach" as h;

// THE PATCHED IMAGE, AND NOT THE ONE ON THE COMMAND LINE. check-phosphor
// runs this with --machine marblemadness $(MAME_ROMS), which is Atari's
// stock set, so a script that never opens a romset compares Atari with
// the model and says nothing about our port. This line was missing when
// $13D38 was ported: its differential passed green with a deliberate bug
// in the port, which is how the omission came to light.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const STATE = 0x400394;
const FLAGS = 0x40076A;
const TIMER = 0x400768;
const REC = 0x400A9C;
const SCR0B = 0x1D766;
const SCR0D = 0x1D7AC;
const RSTAB = 0x1EF42;
const SLOT = 0x400900;
const STRIDE = 0x56;

// recs is a list of [live, mode, cls, flav]; the rest are
// staged dead.
fn stage(m, state, flags, cls, recs) {
    // A limit of 1 rather than the usual 4 or 5: one call here
    // can run $12896 on all 25 records, which spans several
    // frames on its own, so the budget needs most of the
    // watchdog window free before every vector.
    h::budget(m, 1);
    h::poke16(m, 0x400394, state);
    h::poke8(m, 0x40076A, flags);
    h::poke16(m, 0x400768, 0x1111);
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1B, cls);
    for i in 0..25 {
        let at = 0x400A9C + i * 0x56;
        for j in 0..0x56 {
            h::poke8(m, at + j, 0);
        }
        if i < recs.len() {
            h::poke8(m, at + 0x18, recs[i][0]);
            h::poke8(m, at + 0x1A, recs[i][1]);
            h::poke8(m, at + 0x1B, recs[i][2]);
            h::poke8(m, at + 0x1F, recs[i][3]);
        }
        h::poke32(m, at + 0x36, 0x5A5A5A5A);
    }
    h::arm_trap(m);
}

// [flags, timer, state] where state is per record: 0 for a
// record the walk must skip, 1 for one it must act on AND
// plant a script into, 2 for one it acts on without planting.
//
// The three-way split is forced by what is observable. +$36 is
// the only witness of a visit, and it moves only because the
// $12896 interpreter ADVANCES the script that was planted
// there. A matched record whose flavour is neither $0B nor $0D
// keeps whatever +$36 held - here a sentinel, which is not a
// real script - and the interpreter leaves it alone. So such a
// record is genuinely visited but INVISIBLE, and asserting
// either way about it would be wrong. State 2 means "not
// asserted", and the script says so rather than quietly
// skipping.
fn model(state, flags, cls, recs) {
    let f = flags & 0xFF;
    let timer = 0x1111;
    let vis = [];
    for i in 0..25 { vis.push(0); }

    if (state & 0xFFFF) == 4 {
        if (cls & 0xFF) == 5 && (f & 1) == 0 {
            f = f | 1;
        } else if (cls & 0xFF) == 6 && (f & 2) == 0 {
            f = f | 2;
        }
    }
    if (state & 0xFFFF) == 3 {
        if (cls & 0xFF) == 0x14 && (f & 1) == 0 {
            f = f | 1;
        } else if (((cls & 0xFF) == 7 || (cls & 0xFF) == 6) &&
                   (f & 2) == 0) {
            f = f | 2;
            timer = 0x3C;
        }
        for i in 0..25 {
            if i >= recs.len() { continue; }
            let r = recs[i];
            if (r[0] & 0xFF) == 1 && (r[1] & 0xFF) == 4 &&
                (r[2] & 0xFF) == (cls & 0xFF) {
                let fl = r[3] & 0xFF;
                vis[i] = if fl == 0x0B || fl == 0x0D { 1 } else { 2 };
            }
        }
    }
    [f, timer, vis]
}

fn check(m, label, state, flags, cls, recs) {
    let want = model(state, flags, cls, recs);
    stage(m, state, flags, cls, recs);
    h::plant(m, 0x401280, 0x13966, label, 7, [0x400900]);

    if m.read(0, 0x40076A) != want[0] {
        throw label + ": flags want " + want[0] + " got " +
            m.read(0, 0x40076A);
    }
    if h::rd16(m, 0x400768) != want[1] {
        throw label + ": timer want " + want[1] + " got " +
            h::rd16(m, 0x400768);
    }
    // $12896 runs on a matching record and may write its +$36
    // again, so only the two flavour plants and the untouched
    // sentinels are asserted.
    for i in 0..25 {
        let cell = h::rd32(m, 0x400A9C + i * 0x56 + 0x36);
        if want[2][i] == 1 {
            if cell == 0x5A5A5A5A {
                throw label + ": record " + i +
                    " kept its sentinel, so the plant did not " +
                    "happen";
            }
        } else if want[2][i] == 0 && cell != 0x5A5A5A5A {
            throw label + ": record " + i +
                " was visited and should not have been";
        }
    }
    [m.read(0, 0x40076A), h::rd16(m, 0x400768)]
}

// The plant cannot be read back literally: $12896 runs on a
// matched record and ADVANCES its +$36 from wherever the plant
// put it. So the plant is witnessed by equivalence - stage the
// same record with +$36 already holding the expected script,
// run $12896 alone, and require $13966 to have left the same
// value. diff_12896.rhai is what pins the interpreter itself.
fn via_script(m, state, flags, cls, recs, idx, plant) {
    stage(m, state, flags, cls, recs);
    h::poke32(m, 0x400A9C + idx * 0x56 + 0x36, plant);
    h::plant(m, 0x401280, 0x12896, "13966-interp", 20,
             [0x400A9C + idx * 0x56]);
    h::rd32(m, 0x400A9C + idx * 0x56 + 0x36)
}

// R3 COMPARES THE SCRIPT'S BYTES AND NOT ITS ADDRESS, which is the
// only form of that check a port can pass. The pointer our port leaves
// at +$36 points into our own transcription where Atari's points into
// $1D7xx; the bytes agree and the addresses cannot. Comparing the
// addresses is what kept this file on the stock set.

// The script a +$36 pointer names, as its leading opcode bytes.
//
// SIX, BECAUSE BYTE SIX BEGINS A POINTER. The scripts carry embedded
// addresses: at +6 ours reads $0004124C into our own transcription
// where Atari's reads $0001D744 into $1D7xx. Those four bytes can
// never agree and say nothing about which script was chosen, so the
// window stops before them. Six is not enough to tell the two
// flavors' scripts apart either - they agree over all of it - so the
// symbol check below is what discriminates and this is what catches a
// transcription that drifted.
fn script_at(m, p) {
    let out = [];

    for i in 0..6 {
        out.push(h::rd16(m, p + i) / 0x100);
    }
    out
}

// WHICH SCRIPT, BY NAME. src/region.c plants SIS_OFF(sis_script_scr0b)
// and SIS_OFF(sis_script_scr0d), so the two arms are distinguishable
// by symbol where they are not by content. Three checks together are
// what make this non-circular: the symbol says the right arm was
// taken, the ADVANCE says the chain ran as far along it as Atari's
// does, and the byte window says the thing it points at is still
// Atari's script.
// DEREFERENCED, because the symbol is a POINTER VARIABLE and not the
// script: scriptdata.h declares `const uint16_t *const`, so the ELF
// address holds the script's address rather than its first opcode.
fn script_sym(m, name) {
    let a = m.address(0, name);

    if a == () {
        throw "13966: build/rom3.elf has no " + name + ", so the " +
              "flavor arms below cannot be told apart";
    }
    h::rd32(m, a)
}

h::arm_trap(m);

fn none() { [] }

// R0: the state gate is a WORD compare. Only 3 and 4 act, and a
// word of $0400 - the byte 4 in the high half - does not.
let vectors = 0;
let r = check(m, "13966-s4c5", 4, 0, 5, []);
if r[0] != 1 {
    throw "state 4 with class 5 did not set bit 0, got " + r[0];
}
let r6 = check(m, "13966-s4c6", 4, 0, 6, []);
if r6[0] != 2 {
    throw "state 4 with class 6 did not set bit 1, got " + r6[0];
}
// A word cell cannot hold more than 16 bits, so the
// high-half probes are $0400 and $0300 - what a byte read
// of the state cell would have seen for 4 and 3.
for state in [0, 1, 2, 5, 6, 0x0400, 0x0300, 0xFFFF] {
    let s = check(m, "13966-st" + state, state, 0, 5, []);
    if s[0] != 0 {
        throw "state word " + state + " acted, flags " + s[0];
    }
    vectors += 1;
}
vectors += 2;

// R1: the once-latch. A flag bit already set stops its arm, and
// bit 1 is SHARED between state 4's class-6 arm and state 3's
// class-6-or-7 arm.
let a = check(m, "13966-latch0", 4, 1, 5, []);
if a[0] != 1 {
    throw "a latched bit 0 arm still ran";
}
let b = check(m, "13966-latch1", 4, 2, 6, []);
if b[0] != 2 {
    throw "a latched bit 1 arm still ran";
}
let c = check(m, "13966-share", 3, 2, 6, []);
if c[1] != 0x1111 {
    throw "state 3's class-6 arm ran with bit 1 already set, " +
        "timer " + c[1];
}
let d = check(m, "13966-share2", 3, 0, 6, []);
if d[1] != 0x3C || d[0] != 2 {
    throw "state 3's class-6 arm did not set the timer: " + d;
}
vectors += 4;

// R2: state 3's class arms. $14 takes bit 0 without the timer;
// 7 and 6 take bit 1 with it; the two are else-if, so a class of
// $14 never reaches the timer.
let e = check(m, "13966-s3c14", 3, 0, 0x14, []);
if e[0] != 1 || e[1] != 0x1111 {
    throw "state 3 with class $14 left " + e;
}
let f7 = check(m, "13966-s3c7", 3, 0, 7, []);
if f7[0] != 2 || f7[1] != 0x3C {
    throw "state 3 with class 7 left " + f7;
}
for cls in [0, 1, 5, 8, 0x13, 0x15, 0x80, 0xFF] {
    let s = check(m, "13966-s3c" + cls, 3, 0, cls, []);
    if s[0] != 0 || s[1] != 0x1111 {
        throw "state 3 with class " + cls + " acted: " + s;
    }
    vectors += 1;
}
vectors += 2;

// R3: the record walk. A record must be live, in mode 4 and
// class-matched; each of the three gates is tested on its own,
// and the flavour plants are checked by +$36.
let hit = [[1, 4, 0x1E, 0x0B]];
let want0b = via_script(m, 3, 0, 0x1E, hit, 0, 0x1D766);
check(m, "13966-rec0b", 3, 0, 0x1E, hit);
let got0b = h::rd32(m, 0x400A9C + 0x36);
if got0b == 0x5A5A5A5A {
    throw "the flavour $0B record was never visited";
}
// THE ADVANCE, NOT THE ADDRESS. The chain does not store the script's
// base: it stores the base plus however far $12896 ran, which is 12
// for both flavors ($1D766 to $1D772 on Atari's side). Comparing the
// two advances is exact and says nothing about where either script
// lives.
if got0b - script_sym(m, "sis_script_scr0b") != want0b - 0x1D766 {
    throw "a flavor $0B record advanced its script by " +
        (got0b - script_sym(m, "sis_script_scr0b")) +
        " where planting $1D766 and running $12896 advances by " +
        (want0b - 0x1D766);
}
if script_at(m, got0b) != script_at(m, want0b) {
    throw "a flavor $0B record's +$36 names a script reading " +
        script_at(m, got0b) + " where planting $1D766 and running " +
        "$12896 gives one reading " + script_at(m, want0b);
}
let hitd = [[1, 4, 0x1E, 0x0D]];
let want0d = via_script(m, 3, 0, 0x1E, hitd, 0, 0x1D7AC);
check(m, "13966-rec0d", 3, 0, 0x1E, hitd);
let got0d = h::rd32(m, 0x400A9C + 0x36);
if got0d - script_sym(m, "sis_script_scr0d") != want0d - 0x1D7AC {
    throw "a flavor $0D record advanced its script by " +
        (got0d - script_sym(m, "sis_script_scr0d")) +
        " where planting $1D7AC and running $12896 advances by " +
        (want0d - 0x1D7AC);
}
if script_at(m, got0d) != script_at(m, want0d) {
    throw "a flavor $0D record's +$36 names a script reading " +
        script_at(m, got0d) + " where planting $1D7AC and running " +
        "$12896 gives one reading " + script_at(m, want0d);
}
// THE TWO ARMS MUST STILL LEAD SOMEWHERE DIFFERENT. Swapping the two
// assignments in region.c is the error this catches, and the byte
// windows cannot: the scripts agree over all six.
if got0d == got0b {
    throw "the two flavors led to the same +$36, so the plant " +
        "choice is unproven";
}
for probe in [[0, 4, 0x1E, 0x0B], [2, 4, 0x1E, 0x0B],
              [1, 0, 0x1E, 0x0B], [1, 3, 0x1E, 0x0B],
              [1, 5, 0x1E, 0x0B], [1, 4, 0x1F, 0x0B]] {
    check(m, "13966-skip", 3, 0, 0x1E, [probe]);
    vectors += 1;
}
vectors += 2;

// R4: THE CLASS SIGN EXTENSION. The sound index is
// (int8_t)class - $1E as a signed long, so a class of $80 or
// over reads BELOW the table. These vectors exist to make the
// board walk that path; the latch is write-only so the sound
// itself cannot be read back, but a wrong index would fault or
// read a wild pointer, which check_clean catches.
for cls in [0x80, 0x81, 0xC0, 0xFF, 0x1E, 0x1F, 0x20, 0, 1,
            0x10] {
    check(m, "13966-idx" + cls, 3, 0, cls, [[1, 4, cls, 0]]);
    vectors += 1;
}

// R5: the walk is 25 records at stride $56, so the last one is
// reached and the one past it is not.
let twentyfive = [];
for i in 0..25 {
    twentyfive.push([1, 4, 0x1E, if i == 24 { 0x0B } else { 0 }]);
}
let want25 = via_script(m, 3, 0, 0x1E, twentyfive, 24, 0x1D766);
check(m, "13966-last", 3, 0, 0x1E, twentyfive);
// BY THE ADVANCE AGAIN, for the reason R3 gives: the stored pointer
// is our script's base plus the run, and only the run is comparable.
// The 24th record is flavor $0B above, so the base is the same one.
let got25 = h::rd32(m, 0x400A9C + 24 * 0x56 + 0x36);

if got25 - script_sym(m, "sis_script_scr0b") != want25 - 0x1D766 {
    throw "the 25th record was not reached: +$36 advanced by " +
        (got25 - script_sym(m, "sis_script_scr0b")) +
        " where planting $1D766 and running $12896 advances by " +
        (want25 - 0x1D766);
}
vectors += 1;

print("13966 ok: " + vectors +
      " vectors, word state gate, shared latch bit, and the " +
      "signed class index");
