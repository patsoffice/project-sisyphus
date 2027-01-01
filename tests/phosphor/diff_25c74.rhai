// diff_25c74.rhai - ROM-vs-C differential for the $25C74
// animation worker, ported as sis_ranim. Stages a slot and a
// damage word, calls the entry, then asserts the mode, the two
// counter bytes and the planted script. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_25c74.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of five registers, so the slot pointer is
// at SP+$18 and the damage is read as the WORD at SP+$1E - the
// LOW WORD of the second long argument, not the whole long. The
// port's int argument is narrowed with (int16_t)(uint16_t) where
// the word is wanted and (uint8_t) where the byte is, and both
// spellings appear in the same routine, which D5 pins.
//
// Addresses the port carries as struct fields but the ROM
// hardcodes: the player slot base is $400018 and the second
// player slot $4000FA (both literals at $25C8C and $25C96),
// scr_faa is $20FAA ($25DA2), and the spawn planter it tails
// into is $25BAE, held in A3.
//
// What the entry does. It splits on whether the slot IS one of
// the two player addresses.
//
// A player slot: a mode of 6 becomes a +$18 of 3, then the mode
// is forced to 1. The damage word is added to +$57 as a signed
// word and CLAMPED at $7F. Then the midpoint of +$56 and +$57 -
// +$56 plus half their signed difference - decides: above $1F
// and the slot dies, by one of three routes depending on the
// mode it had on ENTRY (saved before the force to 1) and on the
// word at +$20; at or below $1F it either returns outright when
// the entry mode was 1, or plants $20FAA with period 2 and
// sounds $39.
//
// A non-player slot: the mode becomes $24, the damage is added
// to +$57 as above, and then the damage's LOW BYTE is added to
// +$56. If that byte sum exceeds $50 as a SIGNED byte, or the
// damage WORD exceeds $1F, the slot is killed through $15BD0,
// +$18 becomes 2, and $25BAE runs with sub-op 2.
//
// The two adds use different widths on purpose: +$57 takes the
// signed word ($25CCA's add.w) and +$56 takes the byte
// ($25DBC's add.b). D5 stages a damage of $0180 - byte $80,
// word $180 - where the two disagree.
//
// Scope. $15BD0 (kill) and $2591A (setup, under sub-op 4) have
// their own beads. $25BAE does not: diff_25bae.rhai pins it, so
// its effects are modelled inline here rather than left opaque -
// sub-op 2 clears +$5F, sets period 2, plants $20FDE, sets +$56
// to 2 and the mode to 2.

import "mach" as h;

const P0 = 0x400018;
const P1 = 0x4000FA;
const NPC = 0x400900;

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

// st is [mode, f18, f56, f57, c5f, p60, p5a, w20].
fn stage(m, slot, st) {
    h::budget(m, 5);
    for i in 0..0xE2 {
        h::poke8(m, slot + i, 0);
    }
    h::poke8(m, slot + 0x1A, st[0]);
    h::poke8(m, slot + 0x18, st[1]);
    h::poke8(m, slot + 0x56, st[2]);
    h::poke8(m, slot + 0x57, st[3]);
    h::poke8(m, slot + 0x5F, st[4]);
    h::poke8(m, slot + 0x60, st[5]);
    h::poke32(m, slot + 0x5A, st[6]);
    h::poke16(m, slot + 0x20, st[7]);
    h::arm_trap(m);
}

// [mode, f18, f56, f57, c5f, p60, p5a, opaque]
// opaque marks the arms where a callee other than $25BAE runs.
fn model(m, slot, st, d) {
    let saved = s8(st[0]);
    let player = slot == 0x400018 || slot == 0x4000FA;
    let mode = st[0] & 0xFF;
    let f18 = st[1] & 0xFF;
    let f56 = st[2] & 0xFF;
    let f57 = st[3] & 0xFF;
    let c5f = st[4] & 0xFF;
    let p60 = st[5] & 0xFF;
    let p5a = st[6] & 0xFFFFFFFF;

    if player {
        if saved == 6 { f18 = 3; }
        mode = 1;
    } else {
        mode = 0x24;
    }
    // +$57 takes the signed WORD, clamped at $7F.
    let sv = (s8(f57) + s16(d)) & 0xFFFF;
    if s16(sv) > 0x7F { sv = 0x7F; }
    f57 = sv & 0xFF;

    // $25BAE with sub-op 2, whose effects diff_25bae pins.
    let spawn2 = || {
        if s8(mode) == 6 { f18 = 3; }
        c5f = 0;
        p60 = 2;
        p5a = m.address(0, "sis_anim_break");
        f56 = 2;
        mode = 2;
    };

    if player {
        let mid = s8(f56) + ((s8(f57) - s8(f56)) >> 1);
        if mid > 0x1F {
            let w = s16(st[7]);
            if saved == 1 || saved == 5 {
                c5f = 0;
                f56 = 1;
                p60 = 2;
                p5a = m.address(0, "sis_anim_short");
                if w > -16 && w < 0xF0 {
                    // rspawn 2 on top of the above.
                    if s8(mode) == 6 { f18 = 3; }
                    c5f = 0; p60 = 2; p5a = m.address(0, "sis_anim_break"); f56 = 2;
                    mode = 2;
                    return [mode, f18, f56, f57, c5f, p60, p5a, false];
                }
                // rspawn sub-op 4: $2591A runs, then the
                // script pointer is cleared and the mode
                // becomes 4. diff_25bae pins both.
                f57 = 100;
                mode = 4;
                p5a = 0;
                return [mode, f18, f56, f57, c5f, p60, p5a, true];
            }
            if w > -16 && w < 0xF0 {
                if s8(mode) == 6 { f18 = 3; }
                c5f = 0; p60 = 2; p5a = m.address(0, "sis_anim_break"); f56 = 2;
                mode = 2;
                return [mode, f18, f56, f57, c5f, p60, p5a, false];
            }
            f57 = 100;
            mode = 4;
            p5a = 0;
            return [mode, f18, f56, f57, c5f, p60, p5a, true];
        }
        if saved == 1 {
            return [mode, f18, f56, f57, c5f, p60, p5a, false];
        }
        c5f = 0;
        p60 = 2;
        p5a = m.address(0, "sis_anim_caught");
        return [mode, f18, f56, f57, c5f, p60, p5a, false];
    }

    // Non-player: the LOW BYTE goes into +$56.
    f56 = (f56 + (d & 0xFF)) & 0xFF;
    if s8(f56) > 0x50 || s16(d) > 0x1F {
        // $15BD0 then +$18 of 2 then rspawn 2.
        f18 = 2;
        if s8(mode) == 6 { f18 = 3; }
        c5f = 0; p60 = 2; p5a = m.address(0, "sis_anim_break"); f56 = 2;
        mode = 2;
        return [mode, f18, f56, f57, c5f, p60, p5a, true];
    }
    [mode, f18, f56, f57, c5f, p60, p5a, false]
}

fn check(m, label, slot, st, d) {
    let want = model(m, slot, st, d);
    stage(m, slot, st);
    h::plant(m, 0x401280, 0x25C74, label, 8, [slot, d]);

    let got = [m.read(0, slot + 0x1A), m.read(0, slot + 0x18),
               m.read(0, slot + 0x56), m.read(0, slot + 0x57),
               m.read(0, slot + 0x5F), m.read(0, slot + 0x60),
               h::rd32(m, slot + 0x5A)];
    let names = ["+$1A", "+$18", "+$56", "+$57", "+$5F", "+$60",
                 "+$5A"];
    for i in 0..7 {
        // The second player slot's +$66 is the trap cell, and
        // the opaque arms let $15BD0 or $2591A move the counter
        // bytes, so those assert the mode and the script only.
        if want[7] && i != 0 && i != 6 { continue; }
        if got[i] != want[i] {
            throw label + ": " + names[i] + " want " + want[i] +
                " got " + got[i] + " (d " + d + ", state " + st +
                ")";
        }
    }
    got
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $25C74 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE LISTS THESE CASES NAME ARE CARRIED, so their addresses come
// from the ELF and not from Atari's ROM.
m.load_elf("build/rom3.elf");

h::arm_trap(m);

// D0: a non-player slot takes mode $24 and, under the
// thresholds, nothing else happens.
let vectors = 0;
let r = check(m, "25c74-npc", 0x400900,
              [0, 0x5A, 0, 0, 7, 9, 0x1234, 0], 1);
if r[0] != 0x24 {
    throw "a non-player slot did not take mode $24, got " + r[0];
}
if r[2] != 1 || r[3] != 1 {
    throw "the damage did not land in both counters: " + r;
}
vectors += 1;

// D1: a player slot takes mode 1, and a mode of 6 on entry also
// sets +$18 to 3.
for slot in [0x400018, 0x4000FA] {
    let a = check(m, "25c74-p" + slot, slot,
                  [0, 0x5A, 0, 0, 7, 9, 0x1234, 0], 1);
    if a[0] != 1 {
        throw "a player slot did not take mode 1, got " + a[0];
    }
    let b = check(m, "25c74-p6-" + slot, slot,
                  [6, 0x5A, 0, 0, 7, 9, 0x1234, 0], 1);
    if b[1] != 3 {
        throw "a mode-6 player slot did not set +$18, got " + b[1];
    }
    vectors += 2;
}

// D2: the +$57 clamp at $7F. The add is a signed WORD, so a
// damage of $7FFF saturates and one of $FF80 goes negative.
for probe in [[0, 1, 1], [0x70, 0x10, 0x7F], [0x7F, 1, 0x7F],
              [0, 0x7FFF, 0x7F], [0x10, 0xFF80, 0x90],
              [0x80, 0x10, 0x90], [0, 0xFFFF, 0xFF]] {
    let s = check(m, "25c74-cl" + probe[0] + "-" + probe[1],
                  0x400900, [0, 0, 0, probe[0], 7, 9, 0x1234, 0],
                  probe[1]);
    if s[3] != probe[2] {
        throw "+$57 of " + probe[0] + " plus " + probe[1] +
            " gave " + s[3] + ", want " + probe[2];
    }
    vectors += 1;
}

// D3: the non-player kill thresholds, both of them. A +$56 sum
// above $50 signed, or a damage word above $1F, kills.
let k1 = check(m, "25c74-k56", 0x400900,
               [0, 0, 0x50, 0, 7, 9, 0x1234, 0], 1);
if k1[0] != 2 {
    throw "a +$56 sum of $51 did not kill, mode " + k1[0];
}
let k0 = check(m, "25c74-nok56", 0x400900,
               [0, 0, 0x4F, 0, 7, 9, 0x1234, 0], 1);
if k0[0] != 0x24 {
    throw "a +$56 sum of $50 killed, mode " + k0[0];
}
let k2 = check(m, "25c74-kd", 0x400900,
               [0, 0, 0, 0, 7, 9, 0x1234, 0], 0x20);
if k2[0] != 2 {
    throw "a damage of $20 did not kill, mode " + k2[0];
}
let k3 = check(m, "25c74-nokd", 0x400900,
               [0, 0, 0, 0, 7, 9, 0x1234, 0], 0x1F);
if k3[0] != 0x24 {
    throw "a damage of $1F killed, mode " + k3[0];
}
vectors += 4;

// D4: the +$56 add is a BYTE and the kill test on it is SIGNED,
// so a sum of $80 is -128 and does NOT exceed $50.
let s80 = check(m, "25c74-s80", 0x400900,
                [0, 0, 0x70, 0, 7, 9, 0x1234, 0], 0x10);
if s80[0] != 0x24 {
    throw "a +$56 sum of $80 killed on the signed test, mode " +
        s80[0];
}
if s80[2] != 0x80 {
    throw "the byte add gave +$56 of " + s80[2];
}
vectors += 1;

// D5: THE TWO ADDS USE DIFFERENT WIDTHS. A damage of $0180 is
// byte $80 and word $180: +$56 takes the byte and +$57 takes the
// word, and the kill fires on the WORD exceeding $1F.
let w = check(m, "25c74-widths", 0x400900,
              [0, 0, 0, 0, 7, 9, 0x1234, 0], 0x0180);
if w[0] != 2 {
    throw "a damage word of $180 did not kill, mode " + w[0];
}
// Without the kill, so both adds are visible: byte $10, word
// $10 - the same - against byte $10, word $FF10.
let n1 = check(m, "25c74-same", 0x400900,
               [0, 0, 0, 0, 7, 9, 0x1234, 0], 0x10);
let n2 = check(m, "25c74-neg", 0x400900,
               [0, 0, 0, 0x20, 7, 9, 0x1234, 0], 0xFF10);
if n2[2] != 0x10 {
    throw "the byte add did not take $10 from $FF10, got " + n2[2];
}
if n2[3] != 0x30 {
    throw "the word add did not take -$F0 into +$57, got " + n2[3];
}
vectors += 3;

// D6: the player midpoint. +$56 plus half the signed difference
// to +$57, against $1F.
for probe in [[0, 0, false], [0x40, 0x40, true],
              [0, 0x40, true], [0, 0x3E, false],
              [0x20, 0x20, true], [0x1F, 0x1F, false],
              [0x80, 0x7F, false], [0x7F, 0x7F, true]] {
    let s = check(m, "25c74-mid" + probe[0] + "-" + probe[1],
                  0x400018,
                  [0, 0, probe[0], probe[1], 7, 9, 0x1234, 0], 0);
    let died = s[0] != 1;
    if died != probe[2] {
        throw "+$56 " + probe[0] + " and +$57 " + probe[1] +
            " gave mode " + s[0];
    }
    vectors += 1;
}

// D7: the three death routes, chosen by the ENTRY mode and the
// word at +$20. A mode of 1 or 5 takes the diesound route; the
// +$20 window is above -$10 and below $F0.
for mode in [1, 5, 0, 2, 4] {
    for w20 in [0, 0x40, 0xEF, 0xF0, 0xFFF0, 0xFFEF, 0x7FFF] {
        check(m, "25c74-die" + mode + "-" + w20, 0x400018,
              [mode, 0, 0x40, 0x40, 7, 9, 0x1234, w20], 0);
        vectors += 1;
    }
}

// D8: at or below the midpoint, an entry mode of 1 returns
// outright while anything else plants $20FAA.
let q1 = check(m, "25c74-quiet1", 0x400018,
               [1, 0, 0, 0, 7, 9, 0x1234, 0], 0);
if q1[6] != 0x1234 || q1[4] != 7 {
    throw "an entry mode of 1 did not return outright: " + q1;
}
for mode in [0, 2, 4, 5, 6] {
    let s = check(m, "25c74-quiet" + mode, 0x400018,
                  [mode, 0, 0, 0, 7, 9, 0x1234, 0], 0);
    if s[6] != m.address(0, "sis_anim_caught") || s[5] != 2 {
        throw "entry mode " + mode + " did not plant $20FAA: " + s;
    }
    vectors += 1;
}
vectors += 1;

print("25c74 ok: " + vectors +
      " vectors, both adds' widths, both kill thresholds and " +
      "every death route");
