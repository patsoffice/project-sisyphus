// diff_144e4.rhai - ROM-vs-C differential for the $144E4 band
// crossing, ported as sis_scroll_cross in src/scroll.c. Derives the class pair from the
// two shorts and the $400474 word, then runs the entry
// arms and the level-gated arms. Stages the level word,
// the holder, the push cursor, the flag, the seed, and
// every sweep record dead, calls the entry with the two
// shorts, then asserts the gate effects. Throws on
// mismatch.
//
// The live level lists shape every case, all read out of
// the ROM above: marble L3 holds one (0x0C, 0x23) entry,
// marble L4 is empty, foe L3/L4 are empty, acid L3/L4 are
// empty, drive L3 has no 0x29 class, drive L4 has no 0x20
// or 0x10 class. The free tables are ROM ($1EFFE marble,
// $1F006 foe), so the per-entry free scans cannot fault.
// The seed case reuses the diff_18ffa F1 staging and
// expectations verbatim; the clear case reuses the
// diff_190ee N0 staging. $144E4 takes the two shorts on
// the stack: the trap goes first, then the two longs, like
// diff_17346.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_144e4.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every fixture byte
// the routine reads. The level tables stay live ROM.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $144E4 is substituted, so the entry
// patch has to be in the image under test. All four groups below were
// green against Atari's own code first.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// Stage the holder with a zeroed height word, so the
// derived pair is the shorts shifted by 4.
fn stage_holder(m) {
    h::poke32(m, 0x400474, 0x400380);
    h::poke16(m, 0x400390, 0);
}

// Stage the push cursor at the queue with a 0xFF tail. The
// cursor long itself spans $400408-$40040B, so the queue
// starts at $40040C; the live cap $40040F bounds four
// queue bytes. The host test pins longer queue order with
// its controlled table.
fn stage_push(m) {
    h::poke32(m, 0x400408, 0x40040C);
    for o in 0..4 {
        h::poke8(m, 0x40040C + o, 0xFF);
    }
}

// Stage every sweep record dead: two stride-$7C marble
// records, four stride-$60 foe records, seven stride-$42
// acid records, and twenty-five stride-$56 drive records.
fn stage_dead(m) {
    for k in 0..2 {
        h::poke8(m, 0x4009A4 + k * 0x7C + 0x18, 0);
    }
    for k in 0..4 {
        h::poke8(m, 0x401302 + k * 0x60 + 0x18, 0);
    }
    for k in 0..7 {
        h::poke8(m, 0x401482 + k * 0x42 + 0x18, 0);
    }
    for k in 0..25 {
        h::poke8(m, 0x400A9C + k * 0x56 + 0x18, 0);
    }
}

// Stage the nine seed records dead with id k, the seed,
// a -1-filled queue, and a zeroed spawn table: the
// diff_18ffa F1 staging.
fn stage_seed(m) {
    for k in 0..9 {
        let s = 0x401890 + k * 0x28;
        for o in [0x18, 0x1A, 0x1B, 0x25] {
            h::poke8(m, s + o, 0);
        }
        h::poke8(m, s + 0x19, k);
        h::poke32(m, s + 0x0C, 0);
        h::poke32(m, s + 0x10, 0);
    }
    for o in 0..0x1B2 {
        h::poke8(m, 0x4001DC + o, 0);
    }
    for o in 0..0x1F {
        h::poke8(m, 0x4003BC + o, 0xFF);
    }
    h::poke16(m, 0x4003A6, 0x1234);
}

// Stage the nine records live for the clearer with the
// queue hit on record 0: the diff_190ee N0 staging.
fn stage_clear(m, b0, i0) {
    for k in 0..9 {
        let s = 0x401890 + k * 0x28;
        h::poke8(m, s + 0x18, 1);
        h::poke8(m, s + 0x19, 0x10 + k);
        h::poke8(m, s + 0x25, 0x20 + k);
    }
    h::poke8(m, 0x401890 + 0x19, i0);
    h::poke8(m, 0x401890 + 0x25, b0);
    m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
}

// Call the $144E4 entry with the two shorts. The prologue
// reads the low words at (0x27,SP)/(0x2B,SP) after its
// register push, so with a7 set straight at the frame the
// trap goes first, then the two longs.
fn call_144e4(m, p1, p2) {
    h::plant(m, 0x401280, 0x144E4, "144e4", 300, [p1, p2]);
}

h::arm_trap(m);

// D0: equal shorts (0x10, 0x10) at level 3. Nothing runs:
// the cursor, flag, and seed keep their staged values.
stage_holder(m);
h::poke16(m, 0x400394, 3);
stage_push(m);
h::poke8(m, 0x400762, 0);
h::poke16(m, 0x4003A6, 0x1234);
call_144e4(m, 0x100, 0x100);
if h::rd32(m, 0x400408) != 0x40040C {
    throw "d0: want cursor kept";
}
if m.read(0, 0x40040C) != 0xFF {
    throw "d0: want queue kept";
}
if m.read(0, 0x400762) != 0 {
    throw "d0: want flag kept";
}
if h::rd16(m, 0x4003A6) != 0x1234 {
    throw "d0: want seed kept";
}
print("d0 ok");

// D1: level 3, pair (0, 0x29). The marble (0x0C, 0x23)
// entry misses, foe and acid lists are empty, and no
// drive L3 entry holds 0x29, so nothing plants; the
// sweeps find every record dead; push 9 lands.
stage_holder(m);
h::poke16(m, 0x400394, 3);
stage_push(m);
h::poke8(m, 0x400762, 0);
h::poke16(m, 0x4003A6, 0x1234);
stage_dead(m);
call_144e4(m, 0, 0x290);
if m.read(0, 0x40040C) != 9 {
    throw "d1: want push byte";
}
if h::rd32(m, 0x400408) != 0x40040D {
    throw "d1: want cursor stepped";
}
if m.read(0, 0x40040D) != 0xFF {
    throw "d1: want queue tail";
}
if m.read(0, 0x400762) != 0 {
    throw "d1: want flag kept";
}
if h::rd16(m, 0x4003A6) != 0x1234 {
    throw "d1: want seed kept";
}
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "d1: want marble kept";
}
if m.read(0, 0x401302 + 0x18) != 0 {
    throw "d1: want foe kept";
}
if m.read(0, 0x401482 + 0x18) != 0 {
    throw "d1: want acid kept";
}
if m.read(0, 0x400A9C + 0x18) != 0 {
    throw "d1: want drive kept";
}
print("d1 ok");

// D2: level 4, pair (0, 0x20). No drive L4 entry holds
// 0x20 and the clear and flag arms miss, so only the
// seeder fires: the F1 expectations below are the
// tests/models/dchain_model.py W1 vectors for seed
// 0x1234 against the live $24496 grid. The +$20 low
// word folds the live $40097E cell, read first.
stage_holder(m);
h::poke16(m, 0x400394, 4);
stage_push(m);
h::poke8(m, 0x400762, 0);
stage_seed(m);
stage_dead(m);
call_144e4(m, 0, 0x200);
if h::rd16(m, 0x4003A6) != 0xDCE4 {
    throw "d2: want stepped seed";
}
let h97e = h::rd16(m, 0x40097E);
let want_x = [0x02DE, 0x02EE, 0x0322, 0x02DA, 0x02E6, 0x02F2, 0x0332, 0x031A, 0x0336];
let want_y = [0x033E, 0x030E, 0x02E2, 0x02EA, 0x032A, 0x02F6, 0x02FA, 0x02FE, 0x02EE];
let want_kind = [7, 7, 7, 8, 8, 8, 9, 9, 9];
let want_face = [0x0E, 0x0F, 0x02, 0x08, 0x08, 0x08, 0x00, 0x00, 0x10];
let want_v0 = [0x0000B340, 0x0000ECC0, 0x0000B340, 0xFFFC0000, 0xFFFC0000, 0xFFFC0000, 0x00040000, 0x00040000, 0x00000000];
let want_v1 = [0xFFFF4CC0, 0xFFFF9E00, 0x0000B340, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000];
// THE NINE MINIS NAME FOUR OF OUR LISTS. These were Atari's $21F72,
// $219EA, $21D4E and $21F06; the port reads the C arrays, so a cursor
// into Atari's copy points where nothing looks, and the ELF is what
// knows where the linker put ours.
let face7 = m.address(0, "sis_mini_face7");
let face8_left = m.address(0, "sis_mini_face8_left");
let face9_right = m.address(0, "sis_mini_face9_right");
let face9_still = m.address(0, "sis_mini_face9_still");
let want_anim = [face7, face7, face7, face8_left, face8_left, face8_left,
                 face9_right, face9_right, face9_still];
let want_hi = [0x00E8, 0x00A8, 0x0048, 0x0098, 0x00CC, 0x008C, 0x0050, 0x006C, 0x0040];
for k in 0..9 {
    let s = 0x401890 + k * 0x28;
    if m.read(0, s + 0x18) != 1 {
        throw "d2: want status live";
    }
    if m.read(0, s + 0x1A) != 0 {
        throw "d2: want mode zero";
    }
    if m.read(0, s + 0x1B) != 0 {
        throw "d2: want flag zero";
    }
    if m.read(0, s + 0x25) != want_kind[k] {
        throw "d2: want kind third";
    }
    if m.read(0, s + 0x26) != want_face[k] {
        throw "d2: want facing";
    }
    if h::rd16(m, s + 0x0C) != want_x[k] {
        throw "d2: want x word";
    }
    if h::rd16(m, s + 0x10) != want_y[k] {
        throw "d2: want y word";
    }
    if h::rd32(m, s) != want_v0[k] {
        throw "d2: want vel0";
    }
    if h::rd32(m, s + 4) != want_v1[k] {
        throw "d2: want vel1";
    }
    if h::rd32(m, s + 0x14) != 0x3F6E0000 {
        throw "d2: want fixed long";
    }
    if h::rd32(m, s + 0x1C) != want_anim[k] {
        throw "d2: want anim";
    }
    let avg = (want_x[k] + want_y[k]) / 2;
    let lo = (0x3F6E + h97e + 0x54 - avg) % 0x10000;
    if h::rd32(m, s + 0x20) != want_hi[k] * 0x10000 + lo {
        throw "d2: want pack";
    }
    if m.read(0, 0x4001DC + k * 0x0E) != want_kind[k] {
        throw "d2: want spawn kind";
    }
    if m.read(0, 0x4001DC + k * 0x0E + 1) != k {
        throw "d2: want spawn id";
    }
}
if m.read(0, 0x4003BC) == 0xFF {
    throw "d2: want queue taken";
}
if h::rd16(m, 0x400690) != 0x0336 {
    throw "d2: want g690";
}
if h::rd16(m, 0x400692) != 0x02EE {
    throw "d2: want g692";
}
if h::rd32(m, 0x400408) != 0x40040C {
    throw "d2: want cursor kept";
}
if m.read(0, 0x400762) != 0 {
    throw "d2: want flag kept";
}
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "d2: want marble kept";
}
if m.read(0, 0x401302 + 0x18) != 0 {
    throw "d2: want foe kept";
}
if m.read(0, 0x401482 + 0x18) != 0 {
    throw "d2: want acid kept";
}
if m.read(0, 0x400A9C + 0x18) != 0 {
    throw "d2: want drive kept";
}
print("d2 ok");

// D3: level 4, pair (0x35, 0x10). The seeder misses, no
// drive L4 entry holds 0x10, so the clearer clears all
// nine records and the flag sets.
stage_holder(m);
h::poke16(m, 0x400394, 4);
stage_push(m);
h::poke8(m, 0x400762, 0);
h::poke16(m, 0x4003A6, 0x1234);
let e0 = h::rd32(m, 0x1F0E2);
let eb = m.read(0, e0);
stage_clear(m, eb, m.read(0, e0 + 1));
stage_dead(m);
call_144e4(m, 0x350, 0x100);
if m.read(0, e0) != 0 {
    throw "d3: want entry zeroed";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "d3: want queue shifted";
}
for k in 0..9 {
    if m.read(0, 0x401890 + k * 0x28 + 0x18) != 0 {
        throw "d3: want status cleared";
    }
}
if m.read(0, 0x400762) != 1 {
    throw "d3: want flag set";
}
if h::rd16(m, 0x4003A6) != 0x1234 {
    throw "d3: want seed kept";
}
if h::rd32(m, 0x400408) != 0x40040C {
    throw "d3: want cursor kept";
}
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "d3: want marble kept";
}
if m.read(0, 0x401302 + 0x18) != 0 {
    throw "d3: want foe kept";
}
if m.read(0, 0x401482 + 0x18) != 0 {
    throw "d3: want acid kept";
}
if m.read(0, 0x400A9C + 0x18) != 0 {
    throw "d3: want drive kept";
}
print("d3 ok");

// THE FOUR ENTRY ARMS, ONE GROUP EACH. D1 through D3 assert that every
// record family is KEPT, which a port that never called the spawners at
// all would also satisfy: a teeth run dropped each of the four calls in
// turn and this file passed four times. What follows gives each callee
// a crossing it acts on, taken from that callee's own differential, and
// asserts only that it acted. The exact plants are its file's business.
//
// Each uses a level that gates nothing here, except D7 at level 3,
// where both bands are above $29 and neither palette arm fires. That is
// also what proves the four calls come BEFORE the level gates.

// Count the live records of one family, all staged dead.
fn live_of(m, base, stride, count) {
    let n = 0;
    for k in 0..count {
        if m.read(0, base + k * stride + 0x18) != 0 {
            n += 1;
        }
    }
    n
}

// D4: $15A12, the marble spawner. Level 1 crossing ($20, $00) is the
// diff_15a12 B vector.
stage_holder(m);
h::poke16(m, 0x400394, 1);
stage_push(m);
stage_dead(m);
call_144e4(m, 0x200, 0x000);
if live_of(m, 0x4009A4, 0x7C, 2) == 0 {
    throw "d4: no marble record went live, so $15A12 was not called";
}
print("d4 ok");

// D5: $14C46, the actor spawner. Level 1 crossing ($00, $06) is the
// diff_14c46 B vector.
stage_holder(m);
h::poke16(m, 0x400394, 1);
stage_push(m);
stage_dead(m);
call_144e4(m, 0x000, 0x060);
if live_of(m, 0x401302, 0x60, 4) == 0 {
    throw "d5: no actor record went live, so $14C46 was not called";
}
print("d5 ok");

// D6: $17346, the acid spawner, which stays Atari's and reaches us as
// sis_rom_17346. Level 5 crossing ($1A, $00) is the diff_17346 GH0
// vector, and levels 3 and 4 carry no acid entries at all, which is why
// no earlier group here could see this call.
stage_holder(m);
h::poke16(m, 0x400394, 5);
stage_push(m);
stage_dead(m);
call_144e4(m, 0x1A0, 0x000);
if live_of(m, 0x401482, 0x42, 7) == 0 {
    throw "d6: no acid record went live, so $17346 was not called";
}
print("d6 ok");

// D7: $12DFA, the drive scroller. Level 3 crossing ($50, $40) opens
// three entries of that level's list, and both bands sit above $29 so
// the palette arms stay out of it.
stage_holder(m);
h::poke16(m, 0x400394, 3);
stage_push(m);
stage_dead(m);
m.write_bytes(0, 0x4003BC, [0xFF]);
call_144e4(m, 0x500, 0x400);
if live_of(m, 0x400A9C, 0x56, 25) == 0 {
    throw "d7: no drive record went live, so $12DFA was not called";
}
print("d7 ok");

// D8: THE ARENA'S LOW END, $1D EXACTLY. D2 enters at $20, three bands
// inside, so moving the end to $1E passed. $145C2 is a `blt` against
// $1D, which puts $1D itself inside.
stage_holder(m);
h::poke16(m, 0x400394, 4);
stage_push(m);
stage_seed(m);
stage_dead(m);
call_144e4(m, 0x000, 0x1D0);
if m.read(0, 0x401890 + 0x18) == 0 {
    throw "d8: the arena did not fill on a crossing to $1D, which is " +
        "inside the span and not past its end";
}
print("d8 ok");

// D9: AND ITS HIGH END, $38 EXACTLY. $145CA is a `ble`, so leaving
// FROM $38 is leaving from inside and clears the arena. D3 leaves from
// $35, so moving the end to $37 passed.
stage_holder(m);
h::poke16(m, 0x400394, 4);
stage_push(m);
h::poke8(m, 0x400762, 0);
let e9 = h::rd32(m, 0x1F0E2);
stage_clear(m, m.read(0, e9), m.read(0, e9 + 1));
stage_dead(m);
call_144e4(m, 0x380, 0x390);
for k in 0..9 {
    if m.read(0, 0x401890 + k * 0x28 + 0x18) != 0 {
        throw "d9: record " + k + " survived a crossing out of $38, " +
            "which is the last band inside the span";
    }
}
print("d9 ok");

// D10: THE PLANTER GATE'S LOW END, $03 EXACTLY. D3 arrives at $10, so
// moving the end to $04 passed. $14602 is a `blt` against 3.
stage_holder(m);
h::poke16(m, 0x400394, 4);
stage_push(m);
h::poke8(m, 0x400762, 0);
stage_dead(m);
call_144e4(m, 0x000, 0x030);
if m.read(0, 0x400762) != 1 {
    throw "d10: the gate did not open on a crossing to band 3, which " +
        "is inside the span";
}
print("d10 ok");

// D11: THE ORIGIN IS SUBTRACTED. Every group above stages it at zero,
// so a port that skipped $144FE's `sub.l` agreed with all of them. With
// the origin at $100 the bands are ($28, $29) and the palette turns
// over; without the subtraction they are ($38, $39) and nothing does.
// This pins the $29 boundary itself at the same time.
h::poke32(m, 0x400474, 0x400380);
h::poke16(m, 0x400390, 0x100);
h::poke16(m, 0x400394, 3);
stage_push(m);
call_144e4(m, 0x380, 0x390);
if m.read(0, 0x40040C) != 9 {
    throw "d11: no palette push: with the origin at $100 the crossing " +
        "is ($28, $29) and turns the set over";
}
print("d11 ok");

// D12: AND THE BAND BYTE IS SIGNED. $14502's `move.b` keeps the low
// byte and $14586's `cmpi.b`/`bge` reads it signed, so a position below
// the origin gives a NEGATIVE band that is below every boundary. With
// the origin at $400 the crossing is (-$40, $29): read unsigned the old
// band would be $C0, above $29, and neither arm would fire.
h::poke32(m, 0x400474, 0x400380);
h::poke16(m, 0x400390, 0x400);
h::poke16(m, 0x400394, 3);
stage_push(m);
call_144e4(m, 0x000, 0x690);
if m.read(0, 0x40040C) != 9 {
    throw "d12: no palette push: a band below the origin is negative " +
        "and below $29, not $C0 and above it";
}
print("d12 ok");

// D13: THE OTHER HALF OF THE SUBTRACTION. D11 pins it on the OLD
// position: dropping $14514's `sub.l` alone turns its ($28, $29) into
// ($38, $29) and the push goes away. This pins it on the NEW one, where
// the error goes the other way: ($10, $28) is short of the boundary and
// must push NOTHING, while the same positions read without the origin
// are ($10, $38) and would.
h::poke32(m, 0x400474, 0x400380);
h::poke16(m, 0x400390, 0x100);
h::poke16(m, 0x400394, 3);
stage_push(m);
stage_dead(m);
m.write_bytes(0, 0x4003BC, [0xFF]);
call_144e4(m, 0x200, 0x380);
if m.read(0, 0x40040C) != 0xFF {
    throw "d13: a palette set was pushed: with the origin at $100 the " +
        "crossing ends at $28 and never reaches $29";
}
if h::rd32(m, 0x400408) != 0x40040C {
    throw "d13: the push cursor moved";
}
print("d13 ok");

// D14: AN UNCHANGED BAND ANNOUNCES NOTHING, asked where a crossing
// does. D0 holds at band $10, where no list has an entry either way, so
// it cannot tell the early return from four calls that all declined.
// This holds at $40, which D7 showed opens three of level 3's drive
// entries, and asserts the table stays empty: if any of the four
// callees acted on a pair of equal bands, dropping $1451C's `beq` would
// show up right here.
stage_holder(m);
h::poke16(m, 0x400394, 3);
stage_push(m);
stage_dead(m);
m.write_bytes(0, 0x4003BC, [0xFF]);
call_144e4(m, 0x400, 0x400);
if live_of(m, 0x400A9C, 0x56, 25) != 0 {
    throw "d14: a drive record went live on an unchanged band";
}
if live_of(m, 0x4009A4, 0x7C, 2) != 0 {
    throw "d14: a marble record went live on an unchanged band";
}
if live_of(m, 0x401302, 0x60, 4) != 0 {
    throw "d14: an actor record went live on an unchanged band";
}
if live_of(m, 0x401482, 0x42, 7) != 0 {
    throw "d14: an acid record went live on an unchanged band";
}
print("d14 ok");
