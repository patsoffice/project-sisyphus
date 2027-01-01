// diff_14e92.rhai - ROM-vs-C differential for the $14E92
// marble-catch scan, ported as sis_caught. Stages the level, the
// published position, four enemy records and the marble slot,
// calls the entry, then asserts D0, the caught record and the
// slot. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14e92.rhai \
//     --machine marblemadness <roms>
//
// Call shape: link.w then movem.l of nine registers, so the slot
// pointer is at A6+8.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: the level cell is $400394, the record table is
// $401302 ($14EE8) at stride $60 for four records, and disp is
// $400684 - confirmed at $1503A and $15042, which copy the longs
// at $400684 and $400688 into the slot's +$0C and +$10. So
// disp+12, +14 and +16 are $400690, $400692 and $400694, and the
// port's offsets agree.
//
// PORT BUG THIS SCRIPT ONCE PINNED, in a port that is now gone:
// $14E9E loads A0 with $400394 and compares the WORD against 1, 2
// and 5, and that port read the cell as a byte. On the real
// layout that byte is the HIGH half of a big-endian word, which
// is 0 for every level the game has, so the gate would have been
// permanently shut on the board and the marble could never be
// caught. It was the third sighting of that shape. The port here
// reads sis_level, which recmap.h declares as an int16_t, so the
// mistake is no longer expressible.
//
// What the entry does. On levels 1, 2 and 5, test the marble's
// 6-by-6 box - position less 3 to position plus 3, with the
// height spanning z to z+$0E against the record's z to z+$10 -
// against four stride-$60 records. The record's own box comes
// from its +$58 long: -1 means the default -4,-4,8,8, and
// anything else is a pointer whose bytes at +4 to +7 are the
// signed x, y, width and height. A hit copies the marble
// velocity into the record at +0, +4, +$1C and +$20, parks the
// marble at the published position with zeroed velocity, and
// returns 1.
//
// The scan STOPS at the first catch - $14FC4's branch leads to
// the return at $150C2 - which is the opposite of $19D94. The
// two look alike and behave differently, so C5 pins it.
//
// Return value. On a catch, 1. With no catch, the LAST LIVE
// record's +$14 word truncated to a signed byte, which is why
// slots.h calls the no-catch return unreliable; with no live
// record at all it is 0. On a LEVEL MISS the return is 5,
// because $14EB4 branches past $150C2 to the epilogue with D0
// still holding the 5 that $14EB0's moveq put there - the port's
// "return 5" is faithful, not a guess.
//
// Scope. Records whose mode is 0 or 3 take a $15460 call
// (sis_actor_sequence, its own bead) before the velocity copy, so those
// vectors assert only the cells the catch itself writes and
// leave the rest to diff_15460. Every other mode is asserted in
// full.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $14E92 is substituted, so the
// entry patch has to be in the image under test.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE LISTS THESE CASES NAME ARE CARRIED, so their addresses come
// from the ELF and not from Atari's ROM.
m.load_elf("build/rom3.elf");

const LVL = 0x400394;
const REC = 0x401302;
const DISP = 0x400684;
const SLOT = 0x400900;
const BOXPP = 0x4009F8;
const BOXP = 0x4009FC;
const BOX = 0x400A00;
const STRIDE = 0x60;

fn s8(v) {
    let b = v & 0xFF;
    if b > 0x7F { return b - 0x100; }
    b
}

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

// recs: four entries of [r18, r1a, rx, ry, rz, use_box, r56].
//
// +$58 is a pointer TO A POINTER: $14EF8 loads it and $14EFC
// loads again through the result, and only that second value is
// tested against -1. So every record's +$58 points at $4009F8,
// and $4009F8 holds either -1 for the default box or $4009FC,
// whose bytes at +4 to +7 - that is $400A00 onward - are the
// descriptor.
fn stage(m, lvl, recs, pos, sl, box) {
    // A RESET PER VECTOR AND NOT A BUDGET, because the sound latch is
    // stateful. $4C6E tests the sound processor's busy bit before it
    // writes $FE0000 and gives up after 255 tries, so the FIRST vector
    // that asks for a sound gets one and the next does not - which is
    // README.md's third limit, and which showed up here as 14e92-lvl1
    // passing and 14e92-lvl2 failing on the same assertion. Resetting
    // clears the bit, and every vector then meets the same machine.
    m.reset();
    h::poke16(m, 0x400394, lvl);
    h::poke32(m, 0x400684, pos[0]);
    h::poke32(m, 0x400688, pos[1]);
    h::poke16(m, 0x400690, pos[2]);
    h::poke16(m, 0x400692, pos[3]);
    h::poke16(m, 0x400694, pos[4]);
    for i in 0..4 {
        h::poke8(m, 0x400A00 + i, box[i]);
    }
    // The indirection cell every record's +$58 points at. All
    // four records share it, so use_box is read off record 0.
    if recs[0][5] {
        h::poke32(m, 0x4009F8, 0x4009FC);
    } else {
        h::poke32(m, 0x4009F8, 0xFFFFFFFF);
    }
    for i in 0..4 {
        let at = 0x401302 + i * 0x60;
        for j in 0..0x60 {
            h::poke8(m, at + j, 0);
        }
        h::poke8(m, at + 0x18, recs[i][0]);
        h::poke8(m, at + 0x1A, recs[i][1]);
        h::poke16(m, at + 0x0C, recs[i][2]);
        h::poke16(m, at + 0x10, recs[i][3]);
        h::poke16(m, at + 0x14, recs[i][4]);
        h::poke32(m, at + 0x58, 0x4009F8);
        h::poke16(m, at + 0x56, recs[i][6]);
    }
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke8(m, 0x400900 + 0x1A, sl[0]);
    h::poke8(m, 0x400900 + 0x19, sl[1]);
    h::poke32(m, 0x400900, sl[2]);
    h::poke32(m, 0x400900 + 4, sl[3]);
    // +$5F IS STAGED NONZERO BECAUSE THE ENTRY CLEARS IT. Zeroing the
    // slot and then asserting a zero back would agree with a port that
    // never wrote the field at all, which is the one shape of check
    // that cannot fail. $AA here makes $1505A and $15082 visible.
    h::poke8(m, 0x400900 + 0x5F, 0xAA);
    // The sound id reaches write-only hardware, so a write-watch is
    // the only way to see it. README.md's first recurring limit.
    m.clear_watchpoints();
    m.watch(0xFE0000, "write");
    h::arm_trap(m);
}

// Which record catches, and what D0 should be:
// [caught index or -1, d0].
fn model(m, lvl, recs, pos, sl, box) {
    let lw = lvl & 0xFFFF;
    if lw != 1 && lw != 2 && lw != 5 {
        return [-1, 5, false, false];
    }
    let x0 = s16(s16(pos[2]) - 3);
    let y0 = s16(s16(pos[3]) - 3);
    let x1 = s16(x0 + 6);
    let y1 = s16(y0 + 6);
    let z0 = s16(pos[4]);
    let z = 0;

    for i in 0..4 {
        if (recs[i][0] & 0xFF) == 0 { continue; }
        let bx = -4; let by = -4; let bw = 8; let bh = 8;
        if recs[0][5] {
            bx = s8(box[0]); by = s8(box[1]);
            bw = s8(box[2]); bh = s8(box[3]);
        }
        let qx = s16(s16(recs[i][2]) + bx);
        let qy = s16(s16(recs[i][3]) + by);
        let qz = s16(recs[i][4]);
        z = qz;
        if ((qx <= x0 && x0 <= s16(qx + bw)) ||
            (qx <= x1 && x1 <= s16(qx + bw))) &&
           ((qy <= y0 && y0 <= s16(qy + bh)) ||
            (qy <= y1 && y1 <= s16(qy + bh))) &&
           ((qz <= z0 && z0 <= s16(qz + 0x10)) ||
            (qz <= s16(z0 + 0x0E) && s16(z0 + 0x0E) <= s16(qz + 0x10))) {
            let md = recs[i][1] & 0xFF;
            // The parking is gated too: $14FE2 onward only parks
            // when the record's mode is 1, 5 or 6 AND the
            // slot's +$19 disagrees with the record's +$56, or
            // when the mode is neither 1 nor 6. So a mode-1
            // record whose +$56 already matches catches without
            // moving the marble at all.
            let sidx = s16(s8(sl[1]));
            let park = ((md == 1 || md == 5 || md == 6) &&
                        sidx != s16(recs[i][6])) ||
                       (md != 1 && md != 6);
            return [i, 1, md == 0 || md == 3, park];
        }
    }
    [-1, s8(z), false, false]
}

fn check(m, label, lvl, recs, pos, sl, box) {
    let want = model(m, lvl, recs, pos, sl, box);
    stage(m, lvl, recs, pos, sl, box);
    let d0 = h::plant(m, 0x401280, 0x14E92, label, 6, [0x400900]);

    let wd0 = want[1];
    if wd0 < 0 { wd0 = wd0 + 0x100000000; }
    if d0 != wd0 {
        throw label + ": D0 want " + wd0 + " got " + d0;
    }

    let hit = want[0];
    if hit < 0 {
        // Nothing may have been copied into any record.
        for i in 0..4 {
            let at = 0x401302 + i * 0x60;
            if h::rd32(m, at) != 0 || h::rd32(m, at + 0x1C) != 0 {
                throw label + ": record " + i + " was written with " +
                    "no catch";
            }
        }
        if h::rd32(m, 0x400900 + 0x0C) != 0 {
            throw label + ": the slot was parked with no catch";
        }
        return want;
    }

    let at = 0x401302 + hit * 0x60;
    if want[2] {
        if h::rd32(m, at) != (sl[2] & 0xFFFFFFFF) ||
            h::rd32(m, at + 0x1C) != (sl[2] & 0xFFFFFFFF) {
            throw label + ": record " + hit + " +0/+$1C want " +
                sl[2] + " got " + h::rd32(m, at) + "/" +
                h::rd32(m, at + 0x1C);
        }
        if h::rd32(m, at + 4) != (sl[3] & 0xFFFFFFFF) ||
            h::rd32(m, at + 0x20) != (sl[3] & 0xFFFFFFFF) {
            throw label + ": record " + hit + " +4/+$20 want " +
                sl[3] + " got " + h::rd32(m, at + 4) + "/" +
                h::rd32(m, at + 0x20);
        }
    } else if h::rd32(m, at) != 0 || h::rd32(m, at + 0x1C) != 0 ||
        h::rd32(m, at + 4) != 0 || h::rd32(m, at + 0x20) != 0 {
        throw label + ": record " + hit + " got the velocity " +
            "copies with mode " + (recs[hit][1] & 0xFF);
    }
    if want[3] {
        if h::rd32(m, 0x400900 + 0x0C) != (pos[0] & 0xFFFFFFFF) ||
            h::rd32(m, 0x400900 + 0x10) != (pos[1] & 0xFFFFFFFF) {
            throw label + ": slot +$0C/+$10 want " + pos[0] + "/" +
                pos[1] + " got " + h::rd32(m, 0x400900 + 0x0C) +
                "/" + h::rd32(m, 0x400900 + 0x10);
        }
        if h::rd32(m, 0x400900) != 0 || h::rd32(m, 0x400900 + 4) != 0 {
            throw label + ": the parked marble kept its velocity";
        }
    } else {
        if h::rd32(m, 0x400900 + 0x0C) != 0 {
            throw label + ": the marble was parked when the gate " +
                "was shut";
        }
        if h::rd32(m, 0x400900) != (sl[2] & 0xFFFFFFFF) {
            throw label + ": the marble velocity was cleared when " +
                "the gate was shut";
        }
    }
    // THE DEATH BLOCK, $15020 to $150B2. The dormant script asserted
    // the parking and stopped there, which left the marble's mode,
    // drag, animation script and pacing bytes unread - five writes
    // and three branches that no vector could reach.
    let md = sl[0] & 0xFF;
    let rm = recs[hit][1] & 0xFF;
    let hits = m.hits();
    if want[3] {
        // $15020: the record takes aim at this marble unless either
        // side is in mode 5.
        let wt = recs[hit][6] & 0xFFFF;
        if md != 5 && rm != 5 {
            wt = s16(s8(sl[1])) & 0xFFFF;
        }
        if h::rd16(m, at + 0x56) != wt {
            throw label + ": record " + hit + " +$56 want " + wt +
                " got " + h::rd16(m, at + 0x56);
        }
        // $15052: which of the two death scripts, and the sound that
        // goes with the shorter one. A mode 5 marble gets neither.
        let ws = 0;
        let wsnd = 0;
        if md == 1 {
            ws = m.address(0, "sis_anim_long");
        } else if md != 5 {
            ws = m.address(0, "sis_anim_caught");
            wsnd = 1;
        }
        if h::rd32(m, 0x400900 + 0x5A) != ws {
            throw label + ": +$5A want " + ws + " got " +
                h::rd32(m, 0x400900 + 0x5A);
        }
        if ws != 0 {
            if h::rd8(m, 0x400900 + 0x5F) != 0 {
                throw label + ": +$5F was not cleared, got " +
                    h::rd8(m, 0x400900 + 0x5F);
            }
            if h::rd8(m, 0x400900 + 0x60) != 2 {
                throw label + ": +$60 want 2 got " +
                    h::rd8(m, 0x400900 + 0x60);
            }
        } else if h::rd8(m, 0x400900 + 0x5F) != 0xAA {
            throw label + ": +$5F was cleared with no death script";
        }
        if wsnd == 1 {
            if hits.len() < 1 {
                throw label + ": no sound reached the latch";
            }
            if hits[0]["value"] != 0x39 {
                throw label + ": sound id want 57 got " +
                    hits[0]["value"];
            }
        } else if hits.len() != 0 {
            throw label + ": " + hits.len() + " sounds on a death " +
                "that asks for none";
        }
        // $15096: mode 5 and a drag of $32, but a marble already in
        // mode 5 or 7 keeps both.
        if md != 5 && md != 7 {
            if h::rd8(m, 0x400900 + 0x1A) != 5 {
                throw label + ": +$1A want 5 got " +
                    h::rd8(m, 0x400900 + 0x1A);
            }
            if h::rd8(m, 0x400900 + 0x56) != 0x32 {
                throw label + ": +$56 want 50 got " +
                    h::rd8(m, 0x400900 + 0x56);
            }
        } else {
            if h::rd8(m, 0x400900 + 0x1A) != md {
                throw label + ": mode " + md + " was overwritten with " +
                    h::rd8(m, 0x400900 + 0x1A);
            }
            if h::rd8(m, 0x400900 + 0x56) != 0 {
                throw label + ": mode " + md + " took a drag of " +
                    h::rd8(m, 0x400900 + 0x56);
            }
        }
    } else {
        if h::rd32(m, 0x400900 + 0x5A) != 0 {
            throw label + ": a death script was planted with the " +
                "gate shut";
        }
        if h::rd8(m, 0x400900 + 0x56) != 0 {
            throw label + ": a drag was written with the gate shut";
        }
        if hits.len() != 0 {
            throw label + ": a sound was asked for with the gate shut";
        }
    }

    // Records after the catch must be untouched, since the scan
    // stops. THE MODE IS PART OF THAT and the velocity pair is not
    // enough on its own: a second catch under a marble this one has
    // already parked copies a velocity of zero over a zero, which is
    // the staging, so only the record's own mode moving to 2 says the
    // scan went on. The teeth test missed the missing `break` until
    // this line and the mode 0 group below went in together.
    for i in (hit + 1)..4 {
        let a2 = 0x401302 + i * 0x60;
        if h::rd32(m, a2) != 0 || h::rd32(m, a2 + 0x1C) != 0 {
            throw label + ": record " + i + " was written after " +
                "the catch at " + hit;
        }
        if h::rd8(m, a2 + 0x1A) != (recs[i][1] & 0xFF) {
            throw label + ": record " + i + " changed mode after " +
                "the catch at " + hit;
        }
        if h::rd16(m, a2 + 0x56) != (recs[i][6] & 0xFFFF) {
            throw label + ": record " + i + " took aim after the " +
                "catch at " + hit;
        }
    }
    want
}

h::arm_trap(m);

const DEAD = [0, 0, 0, 0, 0, false, 0];
const ZBOX = [0xFC, 0xFC, 8, 8];

// One live record sitting on the marble, three dead. Rhai
// function bodies cannot see script-level consts, so the dead
// record is spelled out here.
fn inbox(mode) {
    let d = [0, 0, 0, 0, 0, false, 0];
    [[1, mode, 0x100, 0x100, 0x40, false, 0], d, d, d]
}

// C0: THE LEVEL GATE. Words 1, 2 and 5 open it; everything else
// returns 5 without touching anything. A word of $0100 - the
// byte 1 in the HIGH half, exactly what a byte read of $400394
// would have seen - must NOT open it.
let vectors = 0;
for lvl in [1, 2, 5] {
    let r = check(m, "14e92-lvl" + lvl, lvl, inbox(2),
                  [0x11112222, 0x33334444, 0x100, 0x100, 0x40],
                  [2, 3, 0x1234, 0x5678], ZBOX);
    if r[0] != 0 {
        throw "level " + lvl + " did not catch the record in the box";
    }
    vectors += 1;
}
for lvl in [0, 3, 4, 6, 0x100, 0x200, 0x500, 0xFFFF] {
    let r = check(m, "14e92-lvlno" + lvl, lvl, inbox(2),
                  [0x11112222, 0x33334444, 0x100, 0x100, 0x40],
                  [2, 3, 0x1234, 0x5678], ZBOX);
    if r[0] >= 0 {
        throw "level word " + lvl + " opened the gate";
    }
    if r[1] != 5 {
        throw "a level miss returned " + r[1] + ", not 5";
    }
    vectors += 1;
}

// C1: a dead record never catches, and the no-catch return is
// the LAST LIVE record's +$14 as a signed byte.
let r = check(m, "14e92-alldead", 1, [DEAD, DEAD, DEAD, DEAD],
              [0, 0, 0x100, 0x100, 0x40],
              [2, 3, 0x1234, 0x5678], ZBOX);
if r[1] != 0 {
    throw "a fully dead table returned " + r[1] + ", not 0";
}
r = check(m, "14e92-lastz", 1,
          [[1, 2, 0x900, 0x900, 0x40, false, 0],
           [1, 2, 0x900, 0x900, 0x7F, false, 0],
           DEAD, DEAD],
          [0, 0, 0x100, 0x100, 0x40],
          [2, 3, 0x1234, 0x5678], ZBOX);
if r[1] != 0x7F {
    throw "the no-catch return did not carry the last live z, got " +
        r[1];
}
// The truncation to a signed byte, which is what makes the
// no-catch return unusable.
r = check(m, "14e92-ztrunc", 1,
          [[1, 2, 0x900, 0x900, 0x180, false, 0], DEAD, DEAD, DEAD],
          [0, 0, 0x100, 0x100, 0x40],
          [2, 3, 0x1234, 0x5678], ZBOX);
// check returns the model's signed value; the board's D0 was
// already compared against its unsigned form inside check.
if r[1] != -128 {
    throw "a z of $180 did not truncate to -128, got " + r[1];
}
vectors += 3;

// C2: the default box when +$58 is -1, against the descriptor
// box when it is a pointer. The descriptor bytes are signed.
for probe in [[false, 0x100, true], [true, 0x100, true],
              [false, 0x110, false], [true, 0x110, false]] {
    let rec = [[1, 2, probe[1], 0x100, 0x40, probe[0], 0],
               DEAD, DEAD, DEAD];
    let s = check(m, "14e92-box" + probe[1] + (probe[0]), 1, rec,
                  [0, 0, 0x100, 0x100, 0x40],
                  [2, 3, 0x1234, 0x5678], ZBOX);
    if probe[2] && s[0] != 0 {
        throw "the box at " + probe[1] + " should have caught";
    }
    if !probe[2] && s[0] >= 0 {
        throw "the box at " + probe[1] + " should have missed";
    }
    vectors += 1;
}
// A descriptor with negative width shuts the box entirely.
check(m, "14e92-negw", 1,
      [[1, 2, 0x100, 0x100, 0x40, true, 0], DEAD, DEAD, DEAD],
      [0, 0, 0x100, 0x100, 0x40], [2, 3, 0x1234, 0x5678],
      [0xFC, 0xFC, 0xF8, 0xF8]);
vectors += 1;

// C3: the z span, which is asymmetric - the record covers z to
// z+$10 and the marble covers z to z+$0E, and EITHER end of the
// marble inside the record's span is a hit.
for zp in [0x40, 0x4F, 0x50, 0x51, 0x32, 0x31, 0x30, 0x20] {
    check(m, "14e92-z" + zp, 1,
          [[1, 2, 0x100, 0x100, 0x40, false, 0], DEAD, DEAD, DEAD],
          [0, 0, 0x100, 0x100, zp], [2, 3, 0x1234, 0x5678], ZBOX);
    vectors += 1;
}

// C4: the x and y edges on both the near and far corner, since
// each axis tests BOTH ends of the marble box.
for d in [-12, -11, -10, -9, -8, -7, -6, -5, 0, 5, 6, 7, 8, 9,
          10, 11, 12] {
    check(m, "14e92-x" + d, 1,
          [[1, 2, 0x100 + d, 0x100, 0x40, false, 0],
           DEAD, DEAD, DEAD],
          [0, 0, 0x100, 0x100, 0x40], [2, 3, 0x1234, 0x5678], ZBOX);
    check(m, "14e92-y" + d, 1,
          [[1, 2, 0x100, 0x100 + d, 0x40, false, 0],
           DEAD, DEAD, DEAD],
          [0, 0, 0x100, 0x100, 0x40], [2, 3, 0x1234, 0x5678], ZBOX);
    vectors += 2;
}

// C5: THE SCAN STOPS AT THE FIRST CATCH, unlike $19D94's. Four
// records all in the box, and only the first may be written.
r = check(m, "14e92-first", 1,
          [[1, 2, 0x100, 0x100, 0x40, false, 0],
           [1, 2, 0x100, 0x100, 0x40, false, 0],
           [1, 2, 0x100, 0x100, 0x40, false, 0],
           [1, 2, 0x100, 0x100, 0x40, false, 0]],
          [0, 0, 0x100, 0x100, 0x40], [2, 3, 0x1234, 0x5678], ZBOX);
if r[0] != 0 {
    throw "the scan did not stop at record 0";
}
// A dead first record is stepped over and the second catches.
r = check(m, "14e92-second", 1,
          [DEAD, [1, 2, 0x100, 0x100, 0x40, false, 0],
           [1, 2, 0x100, 0x100, 0x40, false, 0], DEAD],
          [0, 0, 0x100, 0x100, 0x40], [2, 3, 0x1234, 0x5678], ZBOX);
if r[0] != 1 {
    throw "the walk did not reach record 1, caught " + r[0];
}
vectors += 2;

// C5b: THE SAME STOP, SEEN THROUGH THE MODE. The group above
// stages mode 2 records, which take neither the sequence call nor
// the velocity copy, so dropping the `break` wrote nothing any
// assertion could reach: the marble is parked by the first catch
// and every catch after it finds a marble with no velocity left to
// copy and a mode of 5 that shuts the rest of the block. Mode 0
// records move to 2, and that is the write that shows.
r = check(m, "14e92-firstmode", 1,
          [[1, 0, 0x100, 0x100, 0x40, false, 0],
           [1, 0, 0x100, 0x100, 0x40, false, 0],
           [1, 0, 0x100, 0x100, 0x40, false, 0],
           [1, 0, 0x100, 0x100, 0x40, false, 0]],
          [0x11112222, 0x33334444, 0x100, 0x100, 0x40],
          [2, 3, 0x1234, 0x5678], ZBOX);
if r[0] != 0 {
    throw "the mode 0 scan did not stop at record 0";
}
vectors += 1;

// C5c: AN ASYMMETRIC DESCRIPTOR BOX, which is what tells the two
// axes apart. Every other box here is square - the default is
// -4,-4,8,8 and ZBOX repeats it - so reading the frame's y offset
// where its x belongs agreed with all of them. This one is two
// units tall and eight wide, offset up rather than centered.
for d in [-6, -5, -4, 0, 3, 4, 5, 6] {
    check(m, "14e92-ax" + d, 1,
          [[1, 2, 0x100 + d, 0x100, 0x40, true, 0], DEAD, DEAD, DEAD],
          [0, 0, 0x100, 0x100, 0x40], [2, 3, 0x1234, 0x5678],
          [0xFC, 0x00, 8, 2]);
    check(m, "14e92-ay" + d, 1,
          [[1, 2, 0x100, 0x100 + d, 0x40, true, 0], DEAD, DEAD, DEAD],
          [0, 0, 0x100, 0x100, 0x40], [2, 3, 0x1234, 0x5678],
          [0xFC, 0x00, 8, 2]);
    vectors += 2;
}

// C6: every record mode, so the +$56 and mode branches are all
// walked. Modes 0 and 3 take the $15460 call, which this script
// deliberately does not model - check asserts only the velocity
// copies and the scan's stopping point for them, as for the
// rest.
//
// BOTH TARGET VALUES, AND THE SECOND ONE IS THE POINT. This group
// used to stage the record's +$56 at 3 and the marble's index at 3
// as well, which is the aimed case - and which meant the target
// write at $15036 could only ever store a 3 over a 3. Both of its
// guards were then unfalsifiable: dropping the marble-mode test,
// dropping the record-mode test and dropping the whole `if` all
// passed. $77 is a target this marble is not, so the write shows
// and so does each mode that suppresses it.
for mode in [0, 1, 2, 3, 4, 5, 6, 7] {
    for tgt in [3, 0x77] {
        for smode in [1, 2, 5, 7] {
            check(m, "14e92-m" + mode + "t" + tgt + "s" + smode, 1,
                  [[1, mode, 0x100, 0x100, 0x40, false, tgt],
                   DEAD, DEAD, DEAD],
                  [0x11112222, 0x33334444, 0x100, 0x100, 0x40],
                  [smode, 3, 0x1234, 0x5678], ZBOX);
            vectors += 1;
        }
    }
}

// C7: A MARBLE INDEX WITH ITS HIGH BIT SET, which is what makes
// the sign extension visible. $14FFE and $15030 both read the
// index with `move.b` and widen with `ext.w`, so an index of $FF
// is the word $FFFF at both the compare and the store - and every
// group above stages 3, where signed and unsigned agree. A target
// of $FFFF is then AIMED at this marble and one of $00FF is not,
// so the branch and the write are pinned together.
for mode in [1, 2, 6] {
    for tgt in [0xFFFF, 0x00FF] {
        check(m, "14e92-neg" + mode + "t" + tgt, 1,
              [[1, mode, 0x100, 0x100, 0x40, false, tgt],
               DEAD, DEAD, DEAD],
              [0x11112222, 0x33334444, 0x100, 0x100, 0x40],
              [2, 0xFF, 0x1234, 0x5678], ZBOX);
        vectors += 1;
    }
}

print("14e92 ok: " + vectors +
      " vectors, word level gate and the first-catch stop");
