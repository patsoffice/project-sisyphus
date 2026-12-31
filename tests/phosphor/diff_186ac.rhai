// diff_186ac.rhai - ROM-vs-C differential for the $186AC level-3
// spawn-table build and teardown, ported as sis_spawn3. Stages
// the level word, the slot table, the go flag and the RNG seed,
// calls the entry, then asserts all 36 records, the go flag and
// the published pointer. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_186ac.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of six registers and NO arguments - every
// address is a literal.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes:
//   lvl     $400394, compared as a WORD ($186BE)
//   slots   $400018, stride $E2
//   nslots  the word at $400396, re-read every iteration
//   go      $400760          go64     $400764
//   rec     $401650, stride $10 for $24 records, running to
//           $401890 where the acid table starts
//   t6      $243E6    t7   $242C6    t8   $24406
//   t9      $2442A    t11  $2444E    t9b  $243F6
//   rng     the word at $4003A6, inside $13A98
//
// PORT BUG this script's bead found, already fixed in
// src/slots.c: $186BE compares the $400394 WORD against 3. The
// port read mem[t->lvl] as a byte, which on the real layout is
// the word's high half and so 0 at level 3 - the level-3 spawn
// table would never have built on the board. Last of the five
// level gates; see diff_19d94, diff_14e92 and diff_1924e.
//
// What the entry does. On level 3, look for a live slot whose
// +$1B is 4 or 5. Then:
//
//   go clear and one found: draw r from $13A98, publish
//     $243E6[r] into go64, build all $24 records - index byte at
//     +0, a word at +2 from $242C6 for the first $18 and from
//     the go64 table beyond that, bytes at +4 and +5 from
//     $24406 and $2442A, a $1BB28 publish, and a word at +6 from
//     $2444E - then REPUBLISH go64 from $243F6[r] and set go.
//   none found and go set: for every record whose +2 is -1,
//     unqueue it as bank $29 with its index byte, then zero +2
//     through +7, and clear go.
//   anything else: nothing.
//
// The r draw. Rather than modelling $13A98, the script stages
// the seed, calls $13A98 directly with its 4 to learn r, then
// re-stages the SAME seed before calling $186AC. The generator
// is a pure function of the $4003A6 word, so the entry draws the
// same r - which the go64 assertion then confirms, since it is
// $243F6[r] and the four table entries differ.
//
// Note go64 is written TWICE: $243E6[r] first, because records
// $18 and up read their word through it, and $243F6[r] at
// $187B8 on the way out. Only the second value survives, so a
// port that published only one of them would still look right
// in go64 and build the wrong words - which is why the records
// are asserted against the live $243E6[r] table too.
//
// Scope. $1BB28 (publish) and $18F46 (unqueue) have their own
// differentials, diff_1bb28.rhai and diff_18f46.rhai; whatever
// they write outside the record is theirs. This script asserts
// the record's +0, +2, +4, +5 and +6, the go flag and go64.

import "mach" as h;

const LVL = 0x400394;
const SLOTS = 0x400018;
const NSLOTS = 0x400396;
// "go" is a Rhai reserved keyword, so the parameter carrying
// this flag is spelled gof throughout.
const GO = 0x400760;
// THE DELAY CURSOR IS OURS NOW, not a RAM cell. Atari's linker put it
// at $400764; it is a variable, so the address was its choice and not
// part of the structure. CUR is resolved from the ELF below, and the
// halves it should hold are computed from sis_enemy_delaypick's own
// address, so a poke at $400764 would prove nothing here.
const REC = 0x401650;
const RNG = 0x4003A6;
// THE SIX TABLE ADDRESSES THAT USED TO SIT HERE ARE GONE. Every one of
// them was declared and never read: once the halves came from the ELF
// nothing needed Atari's addresses, and T6 was sis_enemy_delaysel's
// base, which a carried table of POINTERS makes unusable anyway.

fn s8(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

// slots is a list of [s18, s1b].
fn stage(m, lvl, slots, gof, seed, recs, cur_at) {
    h::budget(m, 5);
    h::poke16(m, 0x400394, lvl);
    h::poke16(m, 0x400396, slots.len());
    for i in 0..slots.len() {
        let at = 0x400018 + i * 0xE2;
        for j in 0..0xE2 {
            h::poke8(m, at + j, 0);
        }
        h::poke8(m, at + 0x18, slots[i][0]);
        h::poke8(m, at + 0x1B, slots[i][1]);
    }
    h::poke8(m, 0x400760, gof);
    h::poke32(m, cur_at, 0x5A5A5A5A);
    h::poke16(m, 0x4003A6, seed);
    for i in 0..0x24 {
        let at = 0x401650 + i * 0x10;
        for j in 0..0x10 {
            h::poke8(m, at + j, 0x5A);
        }
        if recs.len() > 0 {
            h::poke8(m, at, recs[i][0]);
            h::poke16(m, at + 2, recs[i][1]);
        }
    }
    // The slot table runs over $400160.
    h::arm_trap(m);
}

// Learn the draw the entry will make from this seed, by making
// it ourselves and then putting the seed back.
fn draw(m, seed) {
    h::poke16(m, 0x4003A6, seed);
    let r = h::plant(m, 0x401280, 0x13A98, "186ac-rng", 6, [4]);
    h::poke16(m, 0x4003A6, seed);
    r & 0xFF
}

fn check_build(m, label, lvl, slots, gof, seed, cur_at, pick_at) {
    stage(m, lvl, slots, gof, seed, [], cur_at);
    let r = draw(m, seed);
    h::arm_trap(m);
    h::plant(m, 0x401280, 0x186AC, label, 6, []);

    let found = false;
    for s in slots {
        if (s[0] & 0xFF) == 1 && ((s[1] & 0xFF) == 4 ||
                                  (s[1] & 0xFF) == 5) {
            found = true;
        }
    }
    let acts = (lvl & 0xFFFF) == 3 && (gof & 0xFF) == 0 && found;

    if !acts {
        if m.read(0, 0x400760) != (gof & 0xFF) {
            throw label + ": gof moved, want " + (gof & 0xFF) +
                " got " + m.read(0, 0x400760);
        }
        if h::rd32(m, cur_at) != 0x5A5A5A5A {
            throw label + ": the delay cursor was published";
        }
        if m.read(0, 0x401650) != 0x5A {
            throw label + ": a record was built";
        }
        return false;
    }

    if m.read(0, 0x400760) != 1 {
        throw label + ": gof want 1 got " + m.read(0, 0x400760);
    }
    // THE RELOAD HALF, COMPUTED FROM OUR ARRAY. Atari's own selector
    // at $243F6 names $24326 + r * $30 + $18, and ours must name the
    // same place in sis_enemy_delaypick: the offset is the shared fact
    // and the base is per-image.
    let off = h::rd32(m, 0x243F6 + r * 4) - 0x24326;
    let want64 = pick_at + off;
    if h::rd32(m, cur_at) != want64 {
        throw label + ": the delay cursor wants " + want64 + " got " +
            h::rd32(m, cur_at) + " for r " + r;
    }
    // The word source for records $18 and up is the FIRST go64,
    // which no longer exists by now - read it from the table.
    let src = h::rd32(m, 0x243E6 + r * 4);
    for i in 0..0x24 {
        let at = 0x401650 + i * 0x10;
        if m.read(0, at) != i {
            throw label + ": record " + i + " +0 want " + i +
                " got " + m.read(0, at);
        }
        let w = if i < 0x18 { h::rd16(m, 0x242C6 + i * 2) }
                else { h::rd16(m, src + (i - 0x18) * 2) };
        if h::rd16(m, at + 2) != w {
            throw label + ": record " + i + " +2 want " + w +
                " got " + h::rd16(m, at + 2);
        }
        if m.read(0, at + 4) != m.read(0, 0x24406 + i) {
            throw label + ": record " + i + " +4 want " +
                m.read(0, 0x24406 + i) + " got " + m.read(0, at + 4);
        }
        if m.read(0, at + 5) != m.read(0, 0x2442A + i) {
            throw label + ": record " + i + " +5 want " +
                m.read(0, 0x2442A + i) + " got " + m.read(0, at + 5);
        }
        let w6 = h::rd16(m, 0x2444E + i * 2);
        if h::rd16(m, at + 6) != w6 {
            throw label + ": record " + i + " +6 want " + w6 +
                " got " + h::rd16(m, at + 6);
        }
    }
    true
}

// The teardown half: no live slot, go set.
fn check_tear(m, label, lvl, slots, gof, recs, cur_at) {
    stage(m, lvl, slots, gof, 0x1234, recs, cur_at);
    h::plant(m, 0x401280, 0x186AC, label, 6, []);

    let found = false;
    for s in slots {
        if (s[0] & 0xFF) == 1 && ((s[1] & 0xFF) == 4 ||
                                  (s[1] & 0xFF) == 5) {
            found = true;
        }
    }
    let acts = (lvl & 0xFFFF) == 3 && !found && (gof & 0xFF) != 0;

    if !acts {
        if m.read(0, 0x400760) != (gof & 0xFF) {
            throw label + ": gof moved in the idle case";
        }
        if h::rd16(m, 0x401650 + 2) != (recs[0][1] & 0xFFFF) {
            throw label + ": a record was zeroed in the idle case";
        }
        return false;
    }
    if m.read(0, 0x400760) != 0 {
        throw label + ": gof want 0 got " + m.read(0, 0x400760);
    }
    for i in 0..0x24 {
        let at = 0x401650 + i * 0x10;
        // The index byte at +0 is NOT cleared; only +2 to +7 are.
        if m.read(0, at) != (recs[i][0] & 0xFF) {
            throw label + ": record " + i + " +0 was cleared";
        }
        for k in 2..8 {
            if m.read(0, at + k) != 0 {
                throw label + ": record " + i + " +" + k +
                    " want 0 got " + m.read(0, at + k);
            }
        }
        // +8 and up are outside the cleared span.
        if m.read(0, at + 8) != 0x5A {
            throw label + ": record " + i + " +8 was cleared";
        }
    }
    true
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $186AC is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// THE CURSOR AND THE BLOCKS, from the ELF. Without these every vector
// below would poke and read $400764, which nothing writes any more, so
// the quiet case would pass by never being touched and the acting case
// would fail for the wrong reason.
let cur_at = ();
let pick_at = ();
try { cur_at = m.address(0, "sis_enemy_delaycur"); } catch { cur_at = (); }
try { pick_at = m.address(0, "sis_enemy_delaypick"); } catch { pick_at = (); }
if cur_at == () || pick_at == () {
    throw "no sis_enemy_delaycur or sis_enemy_delaypick in "
        + "build/rom3.elf: $186AC plants the cursor into a variable of "
        + "ours and points it into the carried blocks, and without both "
        + "addresses this script cannot see either";
}

h::arm_trap(m);

// B0: the build. A live class-4 slot on level 3 with go clear.
let vectors = 0;
if !check_build(m, "186ac-build4", 3, [[1, 4], [1, 2]], 0, 0x1234, cur_at, pick_at) {
    throw "a live class-4 slot did not build the table";
}
if !check_build(m, "186ac-build5", 3, [[1, 2], [1, 5]], 0, 0x4321, cur_at, pick_at) {
    throw "a live class-5 slot did not build the table";
}
vectors += 2;

// B1: four different seeds, so more than one r is drawn and the
// go64 assertion is not satisfied by a single table entry.
let seeds = [];
for seed in [0x0001, 0x1357, 0x7FFF, 0xACE1, 0xFFFF, 0x8000] {
    stage(m, 3, [[1, 4]], 0, seed, [], cur_at);
    let r = draw(m, seed);
    if !seeds.contains(r) { seeds.push(r); }
    check_build(m, "186ac-seed" + seed, 3, [[1, 4]], 0, seed, cur_at, pick_at);
    vectors += 1;
}
if seeds.len() < 2 {
    throw "every seed drew the same r (" + seeds +
        "), so go64 and the tail words are unproven";
}

// B2: THE LEVEL GATE. Only a word of 3 builds; a word of $0300 -
// the byte 3 in the high half - must not.
for lvl in [0, 1, 2, 4, 5, 0x0300, 0x0103, 0xFFFF] {
    if check_build(m, "186ac-lvl" + lvl, lvl, [[1, 4]], 0, 0x1234, cur_at, pick_at) {
        throw "level word " + lvl + " built the table";
    }
    vectors += 1;
}

// B3: the slot search. Only +$18 of 1 with +$1B of 4 or 5
// counts, and an empty table counts as nothing found.
for probe in [[0, 4], [2, 4], [1, 0], [1, 3], [1, 6], [1, 0xFF]] {
    if check_build(m, "186ac-slot" + probe[0] + "c" + probe[1], 3,
                   [[probe[0], probe[1]]], 0, 0x1234, cur_at, pick_at) {
        throw "a slot " + probe + " counted as found";
    }
    vectors += 1;
}
if check_build(m, "186ac-noslots", 3, [], 0, 0x1234, cur_at, pick_at) {
    throw "an empty slot table built";
}
vectors += 1;

// B4: go already set means the build is skipped even with a live
// slot, which is what makes this a one-shot.
if check_build(m, "186ac-goset", 3, [[1, 4]], 1, 0x1234, cur_at, pick_at) {
    throw "the build ran with gof already set";
}
if check_build(m, "186ac-goff", 3, [[1, 4]], 0xFF, 0x1234, cur_at, pick_at) {
    throw "the build ran with gof at $FF";
}
vectors += 2;

// T0: the teardown. No live slot, go set. Records carrying -1 at
// +2 get unqueued; every record has +2 through +7 zeroed and its
// index byte left alone.
let recs = [];
for i in 0..0x24 {
    // Every third record carries the -1 that triggers an
    // unqueue, so both sides of that branch run.
    recs.push([i, if i % 3 == 0 { 0xFFFF } else { 0x1000 + i }]);
}
if !check_tear(m, "186ac-tear", 3, [[1, 2]], 1, recs, cur_at) {
    throw "the teardown did not run";
}
// None carrying -1, so the unqueue never fires but the zeroing
// still does.
let plain = [];
for i in 0..0x24 {
    plain.push([i, 0x1000 + i]);
}
if !check_tear(m, "186ac-tearplain", 3, [[1, 2]], 1, plain, cur_at) {
    throw "the teardown did not run without any -1 records";
}
// All carrying -1.
let allneg = [];
for i in 0..0x24 {
    allneg.push([i, 0xFFFF]);
}
if !check_tear(m, "186ac-tearneg", 3, [[1, 2]], 1, allneg, cur_at) {
    throw "the teardown did not run with every record at -1";
}
vectors += 3;

// T1: the teardown's own gates - a live slot, or go already
// clear, and both leave everything alone.
if check_tear(m, "186ac-tearlive", 3, [[1, 4]], 1, recs, cur_at) {
    throw "the teardown ran with a live class-4 slot";
}
if check_tear(m, "186ac-tearoff", 3, [[1, 2]], 0, recs, cur_at) {
    throw "the teardown ran with gof already clear";
}
if check_tear(m, "186ac-tearlvl", 5, [[1, 2]], 1, recs, cur_at) {
    throw "the teardown ran off level 3";
}
vectors += 3;

print("186ac ok: " + vectors + " vectors, " + seeds.len() +
      " distinct draws, build and teardown");
