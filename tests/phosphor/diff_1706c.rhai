// diff_1706c.rhai - ROM-vs-C differential for the $1706C slope
// push, ported as sis_tilt_apply. Stages the display block and
// a slot's velocity pair, calls the entry, then asserts both
// velocity longs. Throws on mismatch.
//
// THREE ANSWERS, NOT TWO. Every case runs on the stock set and
// on the patched one, and both are checked against `model`
// below, which recomputes the whole thing in Rhai and reads the
// order table live from the board. The two legs are then
// compared to each other as well, so a case the model happens
// to get wrong the same way twice still has to agree across the
// two images.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1706c.rhai \
//     --machine marblemadness <roms>
//
// One argument, the slot pointer at A6+8 behind the link.w.
//
// Addresses the port carries as parameters but the ROM
// hardcodes: the order table t0 is $23D40 ($17078) and the
// display block disp is $40066A ($1707E), with the two sub-tile
// bytes read as absolutes from $40069F and $4006A1 - which are
// disp+$35 and disp+$37, so the port's offsets agree.
//
// What the entry does. Four slope magnitudes come out of the
// $23D40 word table, indexed by the two sub-tiles and by their
// complements against 7:
//
//   s1 = t0[f9f]          s2 = t0[fa1]
//   s5 = -t0[7 - fa1]     s6 = -t0[7 - f9f]
//
// Then eight conditions, each gated on a flag, on the relevant
// index being under 4, and on the matching height word at
// +$0A..+$10 being strictly positive, add those magnitudes into
// the velocity longs at +0 and +4. The first four are the single
// edge flags at +$02..+$08, each wanting a flag of 1 or 2 (non-
// zero and under 3); the last four are bits 0 to 3 of the mask
// byte at disp+0, and each of those adds to BOTH axes.
//
// The pairings are not symmetric and are easy to get wrong, so
// they are spelled out at each site rather than looped: the
// +$02 flag adds s1 to x, +$04 adds s5 to y, +$06 adds s6 to x,
// +$08 adds s2 to y, and mask bit 0 adds s1 to x with s5 to y,
// bit 1 s5 to y with s6 to x, bit 2 s6 to x with s2 to y, and
// bit 3 s2 to y with s1 to x.
//
// The table is read live, so nothing about $23D40's contents is
// baked in. The indices are NOT masked by the entry, so a
// sub-tile reads past the table into whatever ROM follows; T4
// stages that deliberately and the model follows it by reading
// the same live address.
//
// IT IS FIVE WORDS, not the eight this said before. An index of 0
// to 7 wants eight, but $23D4A begins a table of long pointers
// that $17346 reads at $17360, so the words stop at $23D49 - and
// the run of $400 steps ending at $2000 agrees. The gates admit
// indices 0 to 3; index 4 is loaded and discarded; above that is
// the pointer table, which is what "past the table" now means.
// sis_tilttab in tools/memmap.py carries the measurement.

import "mach" as h;

const DISP = 0x40066A;
const SLOT = 0x400900;

// THE ORDER TABLE, IN WHICHEVER LEG IS ASKING. The ported leg loads
// rom3.elf and reads our sis_tilttab; the stock leg has no ELF of ours,
// so address() throws there and the literal below is Atari's own
// address. One helper
// rather than a flag threaded through, because the reads below are four
// levels down from leg().
fn tilttab(m) {
    let a = ();
    try { a = m.address(0, "sis_tilttab"); } catch { a = (); }
    if a == () { 0x23D40 } else { a }
}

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

fn s32(v) {
    let w = v & 0xFFFFFFFF;
    if w > 0x7FFFFFFF { return w - 0x100000000; }
    w
}

// d is [mask, f66c, f66e, f670, f672, h74, h76, h78, h7a,
//       f9f, fa1].
fn stage(m, d, vx, vy) {
    h::budget(m, 5);
    for i in 0..0x40 {
        h::poke8(m, 0x40066A + i, 0);
    }
    h::poke8(m, 0x40066A, d[0]);
    h::poke8(m, 0x40066A + 0x02, d[1]);
    h::poke8(m, 0x40066A + 0x04, d[2]);
    h::poke8(m, 0x40066A + 0x06, d[3]);
    h::poke8(m, 0x40066A + 0x08, d[4]);
    h::poke16(m, 0x40066A + 0x0A, d[5]);
    h::poke16(m, 0x40066A + 0x0C, d[6]);
    h::poke16(m, 0x40066A + 0x0E, d[7]);
    h::poke16(m, 0x40066A + 0x10, d[8]);
    h::poke8(m, 0x40066A + 0x35, d[9]);
    h::poke8(m, 0x40066A + 0x37, d[10]);
    for i in 0..0xC8 {
        h::poke8(m, 0x400900 + i, 0);
    }
    h::poke32(m, 0x400900, vx);
    h::poke32(m, 0x400900 + 4, vy);
    h::arm_trap(m);
}

fn model(m, d, vx, vy) {
    // EVERY byte here reaches a signed compare. The flag gate is
    // tst.b for non-zero and then cmpi.b #3 with a bge, so the
    // flag is tested SIGNED - a flag of $80 is non-zero and
    // negative, so it passes. The index gates are cmpi.b #4 with
    // a bge, also signed, and the table indices are ext.w of the
    // same bytes. Nothing here is an unsigned 0-to-255 value.
    let b6a = d[0] & 0xFF;
    let f66c = s8(d[1]);
    let f66e = s8(d[2]);
    let f670 = s8(d[3]);
    let f672 = s8(d[4]);
    let z66c = (d[1] & 0xFF) != 0;
    let z66e = (d[2] & 0xFF) != 0;
    let z670 = (d[3] & 0xFF) != 0;
    let z672 = (d[4] & 0xFF) != 0;
    let h74 = s16(d[5]);
    let h76 = s16(d[6]);
    let h78 = s16(d[7]);
    let h7a = s16(d[8]);
    let f9f = s8(d[9]);
    let fa1 = s8(d[10]);
    // $17092 and $1709A compute the complements with sub.b, so
    // they wrap in a BYTE and are then sign-extended. For
    // sub-tiles of 0 to 7 that is just 7 minus the tile, but a
    // sub-tile over $87 wraps back to a positive index.
    let c3 = s8(7 - fa1);
    let c4 = s8(7 - f9f);

    // Read the order table live at exactly the addresses the
    // entry reads, complements included, so an index past the
    // eight entries follows the board rather than a guess.
    let t0 = tilttab(m);
    let s1 = s16(h::rd16(m, t0 + f9f * 2));
    let s2 = s16(h::rd16(m, t0 + fa1 * 2));
    // A negative complement indexes BACKWARD from the table,
    // because the 68k sign-extends the word index: c4 of -1
    // reads $23D3E. The entry does not range-check, and neither
    // does the model.
    let s5 = -s16(h::rd16(m, t0 + c3 * 2));
    let s6 = -s16(h::rd16(m, t0 + c4 * 2));

    let x = s32(vx);
    let y = s32(vy);
    if z66c && f66c < 3 && f9f < 4 && h74 > 0 { x += s1; }
    if z66e && f66e < 3 && c3 < 4 && h76 > 0 { y += s5; }
    if z670 && f670 < 3 && c4 < 4 && h78 > 0 { x += s6; }
    if z672 && f672 < 3 && fa1 < 4 && h7a > 0 { y += s2; }
    if (b6a & 1) != 0 && f9f < 4 && c3 < 4 && h74 > 0 {
        x += s1; y += s5;
    }
    if (b6a & 2) != 0 && c3 < 4 && c4 < 4 && h76 > 0 {
        y += s5; x += s6;
    }
    if (b6a & 4) != 0 && c4 < 4 && fa1 < 4 && h78 > 0 {
        x += s6; y += s2;
    }
    if (b6a & 8) != 0 && fa1 < 4 && f9f < 4 && h7a > 0 {
        y += s2; x += s1;
    }
    [x & 0xFFFFFFFF, y & 0xFFFFFFFF]
}

fn check(m, label, d, vx, vy) {
    let want = model(m, d, vx, vy);
    stage(m, d, vx, vy);
    h::plant(m, 0x401280, 0x1706C, label, 6, [0x400900]);
    let gx = h::rd32(m, 0x400900);
    let gy = h::rd32(m, 0x400900 + 4);
    if gx != want[0] {
        throw label + ": +0 want " + want[0] + " got " + gx +
            " (disp " + d + ")";
    }
    if gy != want[1] {
        throw label + ": +4 want " + want[1] + " got " + gy +
            " (disp " + d + ")";
    }
    [gx, gy]
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported {
        mm.load_elf("build/rom3.elf");
    }
    mm
}

// ONE LEG'S WHOLE TABLE. `check` throws on any disagreement with
// the model, so a leg that returns at all has already agreed with
// it case for case; what comes back is the answers themselves, for
// the comparison between the two images.
fn run_leg(m) {
    h::arm_trap(m);
    let out = [];

    // T0: everything clear, so nothing is added and the velocities
    // come back as staged.
    let r = check(m, "1706c-inert", [0,0,0,0,0, 0,0,0,0, 0,0],
                  0x1234, 0x5678);
    if r[0] != 0x1234 || r[1] != 0x5678 {
        throw "an all-clear block still moved the velocity";
    }
    out.push(r);

    // T1: each of the four edge flags on its own, so the four
    // magnitude-to-axis pairings are separated. A positive height is
    // required, and the index must be under 4.
    // The index gate differs per flag and the four gates CONFLICT:
    // flag 0 wants f9f under 4 while flag 2 wants 7-f9f under 4, so
    // no single pair of sub-tiles opens all four. Each probe carries
    // the sub-tiles its own gate needs.
    //   [f9f, fa1] for flags +$02, +$04, +$06, +$08
    let subs = [[1, 1], [1, 5], [5, 1], [1, 1]];
    let moved = 0;
    let vectors = 1;
        let out = [];
    for i in 0..4 {
        let d = [0,0,0,0,0, 0,0,0,0, subs[i][0], subs[i][1]];
        d[1 + i] = 1;
        d[5 + i] = 0x40;
        let s = check(m, "1706c-edge" + i, d, 0, 0);
        if s[0] == 0 && s[1] == 0 {
            throw "edge flag " + i + " added nothing";
        }
        // Each edge flag touches exactly one axis.
        if s[0] != 0 && s[1] != 0 {
            throw "edge flag " + i + " moved both axes";
        }
        out.push(s);
        moved += 1;
        vectors += 1;
    }

    // T2: each mask bit on its own, which must move BOTH axes.
    // Each mask bit needs BOTH of its indices under 4, which again
    // means different sub-tiles per bit.
    let msubs = [[1, 5], [5, 5], [5, 1], [1, 1]];
    for i in 0..4 {
        let d = [1 << i, 0,0,0,0, 0,0,0,0, msubs[i][0], msubs[i][1]];
        d[5 + i] = 0x40;
        let s = check(m, "1706c-mask" + i, d, 0, 0);
        if s[0] == 0 || s[1] == 0 {
            throw "mask bit " + i + " did not move both axes: " + s;
        }
        out.push(s);
        vectors += 1;
    }

    // T2b: EACH CORNER'S HEIGHT AT EXACTLY ZERO, which T2 above
    // cannot reach: it stages $40 in every height it turns on, and
    // the LCG sweep draws heights over the whole word, so a height
    // of 0 under a set mask bit comes up about once in 65536. The
    // gate is `tst.w` with `ble`, so zero must add nothing, and
    // without these four a corner arm reading it as `>= 0` passes
    // every other case in this file.
    for i in 0..4 {
        let d = [1 << i, 0,0,0,0, 0,0,0,0, msubs[i][0], msubs[i][1]];
        let s = check(m, "1706c-corner0-" + i, d, 0x1111, 0x2222);
        if s[0] != 0x1111 || s[1] != 0x2222 {
            throw "corner " + i + " moved a velocity on a zero height";
        }
        out.push(s);
        vectors += 1;
    }

    // T2c: and the same four one short of zero, so the pair
    // separates "zero is shut" from "the whole arm is shut".
    for i in 0..4 {
        let d = [1 << i, 0,0,0,0, 0,0,0,0, msubs[i][0], msubs[i][1]];
        d[5 + i] = 1;
        let s = check(m, "1706c-corner1-" + i, d, 0x1111, 0x2222);
        if s[0] == 0x1111 && s[1] == 0x2222 {
            throw "corner " + i + " added nothing at a height of 1";
        }
        out.push(s);
        vectors += 1;
    }

    // T3: the three gates on each condition, one at a time, using
    // the +$02 flag as the witness.
    out.push(check(m, "1706c-flag0", [0,0,0,0,0, 0x40,0,0,0, 1,1], 0, 0));
    out.push(check(m, "1706c-flag3", [0,3,0,0,0, 0x40,0,0,0, 1,1], 0, 0));
    out.push(check(m, "1706c-flag2", [0,2,0,0,0, 0x40,0,0,0, 1,1], 0, 0));
    out.push(check(m, "1706c-idx4", [0,1,0,0,0, 0x40,0,0,0, 4,1], 0, 0));
    out.push(check(m, "1706c-idx3", [0,1,0,0,0, 0x40,0,0,0, 3,1], 0, 0));
    out.push(check(m, "1706c-h0", [0,1,0,0,0, 0,0,0,0, 1,1], 0, 0));
    out.push(check(m, "1706c-hneg", [0,1,0,0,0, 0xFFFF,0,0,0, 1,1], 0, 0));
    vectors += 7;

    // T4: BOTH INDEX PATHS ACROSS THE TABLE'S WHOLE IN-RANGE SPAN.
    // f9f under 4 opens the direct read and shuts the complement,
    // f9f of 4 to 7 does the reverse, and the same for fa1, so these
    // eight pairs reach tab[0] and tab[3] through s1, s2, s5 and s6.
    //
    // IT USED TO SWEEP SUB-TILES OVER 7 - [8,0], [0,8], [$0F,$0F],
    // [$7F,$7F], [$88,0], [0,$88], [$FF,$FF], [$80,$80] - to pin that
    // the entry does not mask, and all eight indexed OUTSIDE the
    // table. That worked while sis_tilt_apply read the image at
    // SIS_TILTTAB_ADDR + i*2: index -1 is $23D3E, which is the second
    // half of sis_timercol, and the board hands back $1913.
    //
    // WHY THEY ARE GONE. The table is sis_tilttab now, a declared
    // array, and the gate in src/tilt.c bounds the index below as well
    // as above. The reachable range was -128 to +3 - the ROM's gate is
    // cmpi.b #4 with a bge, so a negative passes, and $88 arrives as
    // -120 - which spans about 262 bytes across sis_awardlong,
    // sis_scorex, sis_timercol, sis_tilttab and sis_acidlevtab. Those
    // vectors therefore pin ATARI'S DATA ORDER, not this routine: our
    // own .rodata is laid out by the linker under -fdata-sections and
    // --gc-sections, which promises no order at all, so no declaration
    // can reproduce them. Reading the image would, and that is the one
    // thing the port is for getting rid of.
    //
    // WHAT IS LOST, SAID PLAINLY: out of range our port contributes
    // zero where the board contributes a neighbor's bytes. Nothing
    // here can see that any more.
    for probe in [[0, 0], [3, 3], [4, 4], [7, 7],
                  [0, 4], [4, 0], [3, 7], [7, 3]] {
        let d = [0x0F, 1,1,1,1, 0x40,0x40,0x40,0x40, probe[0], probe[1]];
        out.push(check(m, "1706c-wide" + probe[0] + "x" +
                       probe[1], d, 0, 0));
        vectors += 1;
    }

    // T5: negative velocities and a magnitude that carries into the
    // high word.
    out.push(check(m, "1706c-neg",
                   [0x0F, 1,1,1,1, 0x40,0x40,0x40,0x40, 0,0],
                   0xFFFF0000, 0x80000000));
    out.push(check(m, "1706c-carry",
                   [0x0F, 1,1,1,1, 0x40,0x40,0x40,0x40, 0,0],
                   0x7FFFFFFF, 0x7FFFFFFF));
    vectors += 2;

    // T6: an LCG sweep over the whole block, so every combination of
    // flags, heights and sub-tiles gets exercised rather than only
    // the ones chosen above.
    let seed = 0x1706C;
    let xs = [];
    for v in 0..180 {
        let d = [];
        for i in 0..11 {
            seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
            if i == 0 {
                d.push((seed >> 13) & 0xFF);
            } else if i <= 4 {
                // Flags drawn from both sides of the signed line, so
                // the sweep keeps hitting the $80-and-up cases the
                // gate treats as negative and therefore under 3.
                let pool = [0, 1, 2, 3, 4, 0x7F, 0x80, 0x81, 0x82, 0xFF];
                d.push(pool[(seed >> 13) % 10]);
            } else if i <= 8 {
                d.push((seed >> 11) & 0xFFFF);
            } else {
                // Sub-tiles over the 0-to-7 the game produces. It drew
                // from the whole byte range until sis_tilttab became a
                // declared array; see T4 for why an index outside the
                // table can no longer be compared. The complement path
                // is still swept, because 7 minus a sub-tile of 0 to 7
                // is itself 0 to 7.
                d.push((seed >> 13) % 8);
            }
        }
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
        let vx = (seed >> 7) & 0xFFFFFF;
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF;
        let vy = (seed >> 7) & 0xFFFFFF;
        let s = check(m, "1706c-lcg" + v, d, vx, vy);
        if s[0] != vx && !xs.contains(v) { xs.push(v); }
        out.push(s);
        vectors += 1;
    }
    if xs.len() < 30 {
        throw "only " + xs.len() +
            " of the sweep vectors moved the x velocity, too few";
    }

    out
}

let legs = [];
for pass in 0..2 {
    legs.push(run_leg(leg(pass == 1)));
}

if legs[0].len() != legs[1].len() {
    throw "the two legs ran different numbers of cases";
}
for i in 0..legs[0].len() {
    if legs[0][i] != legs[1][i] {
        throw "case " + i + ": rom " + legs[0][i] + " vs ported " +
            legs[1][i];
    }
}

// AND THE ANSWERS MUST NOT ALL BE THE SAME ONE. A table in which
// every case came back with the staged velocity untouched would
// agree across both legs and with the model while proving that
// nothing was ever added.
let distinct = [];
for r in legs[0] {
    let k = r[0].to_string() + "/" + r[1].to_string();
    if !distinct.contains(k) { distinct.push(k); }
}
if distinct.len() < 20 {
    throw "only " + distinct.len() + " distinct answers across " +
        legs[0].len() + " cases, so the table separates too little";
}

print("diff_1706c: " + legs[0].len() + " cases on two legs, " +
      distinct.len() + " distinct answers");
