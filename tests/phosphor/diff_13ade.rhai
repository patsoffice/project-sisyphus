// diff_13ade.rhai - ROM-vs-C differential for $13ADE, the
// particle ring, ported as sis_ring_step. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13ade.rhai \
//     --machine marblemadness <roms>
//
// A leaf, and the largest one left: eight particles laid out
// around a ring whose angle advances $32 of 402 steps each
// time, with a sine table at $1EDA2 folded through four
// quadrants and a per-particle offset pair at $1EF32.
//
// THE THREE SEED VALUES. A +0x57 byte of $64, $65 or $66 is a
// request rather than a count: it reseeds to $30, $18 or $24
// respectively and zeroes the angle at +0x2E. Anything else is
// already a count. The byte is then decremented whatever it
// held, and the routine answers 1 only when that leaves zero.
//
// MODE $0B RUNS THE RADIUS BACKWARDS. With +0x1A holding $0B
// the working count becomes $24 minus itself, so the ring grows
// instead of shrinking. J2 takes it.
//
// THE TWO OUTPUT ARRAYS ARE CROSSED. Particles 0 to 3 are
// written at +0xA4 and 4 upwards at +0x38, which is the reverse
// of the order the arrays appear in, and only particles that
// pass the screen bounds are written at all. The index that
// picks the array counts ACCEPTED particles, not loop turns.
//
// The expected triples are computed here from the same ROM
// tables the routine reads, so this pins the arithmetic rather
// than recording whatever the board happened to produce.

import "mach" as h;

// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop this and every
// vector below passes with sis_ring_step deleted.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

const REC = 0x401E00;
let SINE = m.address(0, "sis_sine");
let OFFS = m.address(0, "sis_partoffs");

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn s16(v) {
    if v > 32767 { v - 65536 } else { v }
}

fn s8(v) {
    if v > 127 { v - 256 } else { v }
}

// ASR floors; Rhai's division truncates toward zero. They part
// company on every negative product, which is most of the ring.
fn fdiv(v, d) {
    let q = v / d;

    if v < 0 && q * d != v { q - 1 } else { q }
}

// The sine table entry for a step, folded through the quadrant
// the step falls in. Answers [cos-ish, sin-ish] as the routine
// names them, d2 and d4.
fn ring(m, tab, d3) {
    if d3 <= 0x64 {
        [s16(h::rd16(m, tab + d3 * 2)), s16(h::rd16(m, tab + (0x64 - d3) * 2))]
    } else if d3 < 0xC9 {
        [-s16(h::rd16(m, tab + (0xC8 - d3) * 2)),
         s16(h::rd16(m, tab + (d3 - 0x64) * 2))]
    } else if d3 <= 0x12D {
        [-s16(h::rd16(m, tab + (d3 - 0xC9) * 2)),
         -s16(h::rd16(m, tab + (0x12D - d3) * 2))]
    } else {
        [s16(h::rd16(m, tab + (0x191 - d3) * 2)),
         -s16(h::rd16(m, tab + (d3 - 0x12D) * 2))]
    }
}

// Lay out one record the way the routine does, and check it.
fn check_ring(m, rec, sine, offs, seed, mode, pos, label) {
    check_ring_p(m, rec, sine, offs, seed, mode, pos, label, false)
}

// `poison` writes a sentinel into the eight tag words before the
// call, so a slot the routine never places into can be told from one
// it cleared. Without it the fixture's own zeroing stands in for the
// routine's and the clear at $13B8E cannot be seen at all.
fn check_ring_p(m, rec, sine, offs, seed, mode, pos, label, poison) {
    for k in 0..0xC0 {
        h::poke8(m, rec + k, 0);
    }
    if poison {
        for e in 0..4 {
            h::poke16(m, rec + 0xA4 + e * 6, 0x7777);
            h::poke16(m, rec + 0x38 + e * 6, 0x7777);
        }
    }
    h::poke8(m, rec + 0x57, seed & 0xFF);
    h::poke8(m, rec + 0x1A, mode);
    h::poke32(m, rec + 0x1E, pos);
    h::poke16(m, rec + 0x2E, 0);
    let ret = h::plant(m, 0x401280, 0x13ADE, label, 200000, [rec]);

    // What the routine should have made of the seed.
    let cnt = seed;

    if seed == 0x64 { cnt = 0x30; }
    if seed == 0x65 { cnt = 0x18; }
    if seed == 0x66 { cnt = 0x24; }
    want(h::rd16(m, rec + 0x56) & 0xFF, (cnt - 1) & 0xFF,
         label + " the count steps down");
    want(h::rd16(m, rec + 0x1C) / 0x100, 1, label + " the +0x1C flag sets");
    want(ret & 0xFF, if cnt - 1 == 0 { 1 } else { 0 },
         label + " the answer is the count reaching zero");

    let ang = cnt;

    if mode == 0x0B { ang = 0x24 - cnt; }
    let d6 = ang / 2;
    let hx = s16((pos / 65536) & 0xFFFF);
    let lx = s16(pos & 0xFFFF);
    let d3 = 0x0A;
    let idx = 0;

    for i in 0..8 {
        let p = ring(m, sine, d3);
        let a1 = fdiv(d6 * p[0], 4096);
        let d0 = fdiv(d6 * p[1], 4096);
        let ox = s8(h::rd16(m, offs + i * 2) / 0x100);
        let oy = s8(h::rd16(m, offs + i * 2) & 0xFF);
        let x = s16((ox + d0 + hx - a1) & 0xFFFF);
        let y = s16((oy + ang + lx - fdiv(d0 + a1, 2)) & 0xFFFF);

        if x > -8 && x < 0x120 && y > -8 && y < 0xF0 {
            let at = if idx < 4 { rec + 0xA4 + idx * 6 }
                     else { rec + 0x38 + (idx - 4) * 6 };

            want(h::rd16(m, at), 0x10B + i, label + " id " + i);
            want(s16(h::rd16(m, at + 2)), x, label + " x " + i);
            want(s16(h::rd16(m, at + 4)), y, label + " y " + i);
            idx += 1;
        }
        d3 += 0x32;
        if d3 >= 0x192 { d3 -= 0x192; }
    }
    if idx == 0 {
        throw label + ": no particle passed the bounds, so this case "
              + "proves nothing";
    }
    idx
}

h::arm_trap(m);

// J0: the $64 seed, which reseeds to $30.
check_ring(m, REC, SINE, OFFS, 0x64, 0, 0x00400040, "j0");
want(h::rd16(m, REC + 0x2E), 0x0A, "j0 the angle advanced by ten");
vectors += 1;
print("j0 ok");

// J1: the $65 and $66 seeds take their own counts.
check_ring(m, REC, SINE, OFFS, 0x65, 0, 0x00400040, "j1");
check_ring(m, REC, SINE, OFFS, 0x66, 0, 0x00400040, "j1b");
vectors += 1;
print("j1 ok");

// J2: mode $0B runs the radius backwards.
check_ring(m, REC, SINE, OFFS, 0x66, 0x0B, 0x00400040, "j2");
vectors += 1;
print("j2 ok");

// J3: a plain count is used as it stands, not reseeded.
check_ring(m, REC, SINE, OFFS, 0x20, 0, 0x00500050, "j3");
vectors += 1;
print("j3 ok");

// J4: THE PRE-CLEAR AT $13B8E, which nothing above could see. The
// routine zeroes the FIRST WORD of four entries in each array before
// it places anything, and the driver's own zeroing hid that: with
// the clear deleted every vector above stayed green, measured.
//
// The center sits near the right edge so some particles fall outside
// and leave their slots unplaced. A sentinel goes in first, so an
// unplaced slot reads $7777 if the routine never cleared it and zero
// if it did.
let placed4 = check_ring_p(m, REC, SINE, OFFS, 0x64, 0, 0x01100040,
                           "j4", true);
if placed4 >= 8 {
    throw "j4: every particle passed, so the clear is still unwitnessed";
}
for e in placed4..8 {
    let at = if e < 4 { REC + 0xA4 + e * 6 }
             else { REC + 0x38 + (e - 4) * 6 };

    want(h::rd16(m, at), 0, "j4 slot " + e + " was cleared");
}
vectors += 1;
print("j4 ok (" + placed4 + " placed, " + (8 - placed4) + " slots cleared)");

// J5: THE BOUNDS ARE STRICT, which no vector above could see either
// because none landed a particle ON one. $13CB2 is `cmpi.w #$120`
// with a BGE, so exactly $120 is OUT.
//
// Where particle 0 lands is worked out first and the center chosen to
// put it exactly on the right edge, rather than hoping a round number
// falls there. An inclusive port accepts it, every later particle
// shifts down one slot, and the tags stop matching.
let p0 = ring(m, SINE, 0x0A);
let a1z = fdiv((0x30 / 2) * p0[0], 4096);
let d0z = fdiv((0x30 / 2) * p0[1], 4096);
let k0 = s8(h::rd16(m, OFFS) / 0x100) + d0z - a1z;
let edge = 0x120 - k0;

check_ring_p(m, REC, SINE, OFFS, 0x64, 0,
             (edge * 65536) + 0x40, "j5", false);
vectors += 1;
print("j5 ok (center column $" + edge.to_hex()
      + " puts particle 0 on $120 exactly)");

print("diff_13ade: " + vectors + " vectors ok");
