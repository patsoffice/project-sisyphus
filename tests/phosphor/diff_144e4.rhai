// diff_144e4.rhai - ROM-vs-C differential for the $144E4
// transition dispatcher. Derives the class pair from the
// two shorts and the $400474 word, then runs the entry
// arms and the level-gated arms. Stages the level word,
// the holder, the push cursor, the flag, the seed, and
// every sweep record dead, lays a trap return plus the
// two shorts, sets pc to the entry, runs until the trap,
// then asserts the gate effects. Throws on mismatch.
//
// The live level lists shape every case, all read out of
// the ROM above: marble L3 holds one (0x0C, 0x23) entry,
// marble L4 is empty, foe L3/L4 are empty, ghost L3/L4 are
// empty, drive L3 has no 0x29 class, drive L4 has no 0x20
// or 0x10 class. The free tables are ROM ($1EFFE marble,
// $1F006 foe), so the per-entry free scans cannot fault.
// The seed case reuses the diff_18ffa F1 staging and
// expectations verbatim; the clear case reuses the
// diff_190ee N0 staging. $144E4 takes the two shorts on
// the stack: the trap goes first, then the two longs,
// like diff_17346. The stack sits at $401280; the trap
// cell holds $4AFC and run_until stops before executing
// it. A fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_144e4.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every fixture byte
// the routine reads. The level tables stay live ROM.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Stage the holder with a zeroed height word, so the
// derived pair is the shorts shifted by 4.
fn stage_holder(m) {
    poke32(m, 0x400474, 0x400380);
    poke16(m, 0x400390, 0);
}

// Stage the push cursor at the queue with a 0xFF tail. The
// cursor long itself spans $400408-$40040B, so the queue
// starts at $40040C; the live cap $40040F bounds four
// queue bytes. The host test pins longer queue order with
// its controlled table.
fn stage_push(m) {
    poke32(m, 0x400408, 0x40040C);
    for o in 0..4 {
        poke8(m, 0x40040C + o, 0xFF);
    }
}

// Stage every sweep record dead: two stride-$7C marble
// records, four stride-$60 foe records, seven stride-$42
// ghost records, and twenty-five stride-$56 drive records.
fn stage_dead(m) {
    for k in 0..2 {
        poke8(m, 0x4009A4 + k * 0x7C + 0x18, 0);
    }
    for k in 0..4 {
        poke8(m, 0x401302 + k * 0x60 + 0x18, 0);
    }
    for k in 0..7 {
        poke8(m, 0x401482 + k * 0x42 + 0x18, 0);
    }
    for k in 0..25 {
        poke8(m, 0x400A9C + k * 0x56 + 0x18, 0);
    }
}

// Stage the nine seed records dead with id k, the seed,
// a -1-filled queue, and a zeroed spawn table: the
// diff_18ffa F1 staging.
fn stage_seed(m) {
    for k in 0..9 {
        let s = 0x401890 + k * 0x28;
        for o in [0x18, 0x1A, 0x1B, 0x25] {
            poke8(m, s + o, 0);
        }
        poke8(m, s + 0x19, k);
        poke32(m, s + 0x0C, 0);
        poke32(m, s + 0x10, 0);
    }
    for o in 0..0x1B2 {
        poke8(m, 0x4001DC + o, 0);
    }
    for o in 0..0x1F {
        poke8(m, 0x4003BC + o, 0xFF);
    }
    poke16(m, 0x4003A6, 0x1234);
}

// Stage the nine records live for the clearer with the
// queue hit on record 0: the diff_190ee N0 staging.
fn stage_clear(m, b0, i0) {
    for k in 0..9 {
        let s = 0x401890 + k * 0x28;
        poke8(m, s + 0x18, 1);
        poke8(m, s + 0x19, 0x10 + k);
        poke8(m, s + 0x25, 0x20 + k);
    }
    poke8(m, 0x401890 + 0x19, i0);
    poke8(m, 0x401890 + 0x25, b0);
    m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
}

// Call the $144E4 entry with the two shorts. The prologue
// reads the low words at (0x27,SP)/(0x2B,SP) after its
// register push, so with a7 set straight at the frame the
// trap goes first, then the two longs.
fn call_144e4(m, p1, p2) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, p1);
    poke32(m, 0x401288, p2);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x144E4);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "144e4");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// D0: equal shorts (0x10, 0x10) at level 3. Nothing runs:
// the cursor, flag, and seed keep their staged values.
stage_holder(m);
poke16(m, 0x400394, 3);
stage_push(m);
poke8(m, 0x400762, 0);
poke16(m, 0x4003A6, 0x1234);
call_144e4(m, 0x100, 0x100);
if rd32(m, 0x400408) != 0x40040C {
    throw "d0: want cursor kept";
}
if m.read(0, 0x40040C) != 0xFF {
    throw "d0: want queue kept";
}
if m.read(0, 0x400762) != 0 {
    throw "d0: want flag kept";
}
if rd16(m, 0x4003A6) != 0x1234 {
    throw "d0: want seed kept";
}
print("d0 ok");

// D1: level 3, pair (0, 0x29). The marble (0x0C, 0x23)
// entry misses, foe and ghost lists are empty, and no
// drive L3 entry holds 0x29, so nothing plants; the
// sweeps find every record dead; push 9 lands.
stage_holder(m);
poke16(m, 0x400394, 3);
stage_push(m);
poke8(m, 0x400762, 0);
poke16(m, 0x4003A6, 0x1234);
stage_dead(m);
call_144e4(m, 0, 0x290);
if m.read(0, 0x40040C) != 9 {
    throw "d1: want push byte";
}
if rd32(m, 0x400408) != 0x40040D {
    throw "d1: want cursor stepped";
}
if m.read(0, 0x40040D) != 0xFF {
    throw "d1: want queue tail";
}
if m.read(0, 0x400762) != 0 {
    throw "d1: want flag kept";
}
if rd16(m, 0x4003A6) != 0x1234 {
    throw "d1: want seed kept";
}
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "d1: want marble kept";
}
if m.read(0, 0x401302 + 0x18) != 0 {
    throw "d1: want foe kept";
}
if m.read(0, 0x401482 + 0x18) != 0 {
    throw "d1: want ghost kept";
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
poke16(m, 0x400394, 4);
stage_push(m);
poke8(m, 0x400762, 0);
stage_seed(m);
stage_dead(m);
call_144e4(m, 0, 0x200);
if rd16(m, 0x4003A6) != 0xDCE4 {
    throw "d2: want stepped seed";
}
let h97e = rd16(m, 0x40097E);
let want_x = [0x02DE, 0x02EE, 0x0322, 0x02DA, 0x02E6, 0x02F2, 0x0332, 0x031A, 0x0336];
let want_y = [0x033E, 0x030E, 0x02E2, 0x02EA, 0x032A, 0x02F6, 0x02FA, 0x02FE, 0x02EE];
let want_kind = [7, 7, 7, 8, 8, 8, 9, 9, 9];
let want_face = [0x0E, 0x0F, 0x02, 0x08, 0x08, 0x08, 0x00, 0x00, 0x10];
let want_v0 = [0x0000B340, 0x0000ECC0, 0x0000B340, 0xFFFC0000, 0xFFFC0000, 0xFFFC0000, 0x00040000, 0x00040000, 0x00000000];
let want_v1 = [0xFFFF4CC0, 0xFFFF9E00, 0x0000B340, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000];
let want_anim = [0x00021F72, 0x00021F72, 0x00021F72, 0x000219EA, 0x000219EA, 0x000219EA, 0x00021D4E, 0x00021D4E, 0x00021F06];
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
    if rd16(m, s + 0x0C) != want_x[k] {
        throw "d2: want x word";
    }
    if rd16(m, s + 0x10) != want_y[k] {
        throw "d2: want y word";
    }
    if rd32(m, s) != want_v0[k] {
        throw "d2: want vel0";
    }
    if rd32(m, s + 4) != want_v1[k] {
        throw "d2: want vel1";
    }
    if rd32(m, s + 0x14) != 0x3F6E0000 {
        throw "d2: want fixed long";
    }
    if rd32(m, s + 0x1C) != want_anim[k] {
        throw "d2: want anim";
    }
    let avg = (want_x[k] + want_y[k]) / 2;
    let lo = (0x3F6E + h97e + 0x54 - avg) % 0x10000;
    if rd32(m, s + 0x20) != want_hi[k] * 0x10000 + lo {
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
if rd16(m, 0x400690) != 0x0336 {
    throw "d2: want g690";
}
if rd16(m, 0x400692) != 0x02EE {
    throw "d2: want g692";
}
if rd32(m, 0x400408) != 0x40040C {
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
    throw "d2: want ghost kept";
}
if m.read(0, 0x400A9C + 0x18) != 0 {
    throw "d2: want drive kept";
}
print("d2 ok");

// D3: level 4, pair (0x35, 0x10). The seeder misses, no
// drive L4 entry holds 0x10, so the clearer clears all
// nine records and the flag sets.
stage_holder(m);
poke16(m, 0x400394, 4);
stage_push(m);
poke8(m, 0x400762, 0);
poke16(m, 0x4003A6, 0x1234);
let e0 = rd32(m, 0x1F0E2);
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
if rd16(m, 0x4003A6) != 0x1234 {
    throw "d3: want seed kept";
}
if rd32(m, 0x400408) != 0x40040C {
    throw "d3: want cursor kept";
}
if m.read(0, 0x4009A4 + 0x18) != 0 {
    throw "d3: want marble kept";
}
if m.read(0, 0x401302 + 0x18) != 0 {
    throw "d3: want foe kept";
}
if m.read(0, 0x401482 + 0x18) != 0 {
    throw "d3: want ghost kept";
}
if m.read(0, 0x400A9C + 0x18) != 0 {
    throw "d3: want drive kept";
}
print("d3 ok");
