// diff_13d38.rhai - ROM-vs-C differential for $13D38, the
// particle trail, ported as sis_trail_step. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_13d38.rhai \
//     --machine marblemadness <roms>
//
// $13ADE's sibling, and it shares that routine's offset table,
// its crossed output arrays and its answer. Where the ring puts
// eight particles around a circle, this strings them along a
// path from the record's own position to a target slot's, in
// THREE segments: before the path, the first half, the second.
//
// THE TARGET COMES THROUGH TWO INDIRECTIONS. The byte at +0x58
// indexes a pointer table at $1F016, and the slot that names
// supplies the destination in its +0x4E long. Its +0x1F byte of
// $0D then picks one of two offset pairs, which is the only
// branch in the setup.
//
// THE PHASE RUNS BACKWARDS. The working value is $20 minus the
// +0x57 count, less twice the particle number, so particles
// ahead of the phase sit at the source, those past 8 are
// skipped entirely, and the ones between interpolate. A skipped
// particle still advances the offset table by two, which is
// what a port drops.
//
// The expected triples are computed here from the same tables
// the routine reads.

import "mach" as h;

const REC = 0x401E00;
const PTRS = 0x1F016;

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

fn fdiv(v, d) {
    let q = v / d;

    if v < 0 && q * d != v { q - 1 } else { q }
}

fn check_trail(m, rec, offs, ptrs, seed, sub, kind, pos, label) {
    for k in 0..0xC0 {
        h::poke8(m, rec + k, 0);
    }
    h::poke8(m, rec + 0x57, seed);
    h::poke8(m, rec + 0x58, sub);
    h::poke32(m, rec + 0x1E, pos);

    // The slot the +0x58 byte names, and the destination it
    // supplies.
    let slot = h::rd32(m, ptrs + sub * 4);

    h::poke32(m, slot + 0x4E, 0x00800060);
    h::poke8(m, slot + 0x1F, kind);

    let ret = h::plant(m, 0x401280, 0x13D38, label, 200000, [rec]);

    want(h::rd16(m, rec + 0x56) & 0xFF, (seed - 1) & 0xFF,
         label + " the count steps down");
    want(h::rd16(m, rec + 0x1C) / 0x100, 1, label + " the +0x1C flag sets");
    want(ret & 0xFF, if seed - 1 == 0 { 1 } else { 0 }, label + " the answer");

    let d2 = 0x20 - seed;
    let dst = h::rd32(m, slot + 0x4E);
    let d4 = s16((dst / 65536) & 0xFFFF);
    let d3 = s16(dst & 0xFFFF);
    let hx = s16((pos / 65536) & 0xFFFF);
    let a4 = s16(pos & 0xFFFF);
    let d5 = 0;
    let d6 = 0;

    if kind == 0x0D {
        d4 -= 5; d3 += 5; d5 = d4 - 0x1C; d6 = d3 - 0x0E;
    } else {
        d4 += 3; d3 += 5; d5 = d4 + 0x1C; d6 = d3 - 0x0E;
    }
    let la = s16((d5 - hx) & 0xFFFF);
    let lb = s16((d6 - a4) & 0xFFFF);
    let lc = s16((d4 - d5) & 0xFFFF);
    let ld = s16((d3 - d6) & 0xFFFF);
    let idx = 0;
    let off = 0;

    for i in 0..8 {
        let d1 = s16((d2 - i * 2) & 0xFFFF);
        let px = 0;
        let py = 0;
        let place = true;

        if d1 < 0 {
            px = hx; py = a4;
        } else if d1 >= 8 {
            place = false;
        } else if d1 < 4 {
            px = s16((fdiv(d1 * la, 4) + hx) & 0xFFFF);
            py = s16((fdiv(d1 * lb, 4) + a4) & 0xFFFF);
        } else {
            let e = d1 - 4;

            px = s16((fdiv(e * lc, 4) + d5) & 0xFFFF);
            py = s16((fdiv(e * ld, 4) + d6) & 0xFFFF);
        }
        let ox = s8(h::rd16(m, offs + off) / 0x100);
        let oy = s8(h::rd16(m, offs + off) & 0xFF);

        off += 2;
        if place {
            let at = if idx < 4 { rec + 0xA4 + idx * 6 }
                     else { rec + 0x38 + (idx - 4) * 6 };

            want(h::rd16(m, at), 0x10B + i, label + " id " + i);
            want(s16(h::rd16(m, at + 2)), s16((ox + px) & 0xFFFF),
                 label + " x " + i);
            want(s16(h::rd16(m, at + 4)), s16((oy + py) & 0xFFFF),
                 label + " y " + i);
            idx += 1;
        }
    }
    idx
}

// THE MACHINE MUST BE THE PATCHED ONE. Without this the script runs on
// whatever romset the command line names, which is the STOCK set, and
// every vector below compares Atari's $13D38 with the model instead of
// ours. It passed that way with a deliberate offset-cursor bug in the
// port, which is how the omission was found.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");
// sis_ringoffs is carried as sis_partoffs, so the trail offsets
// come from our array; this moved below the open to resolve it.
let OFFS = m.address(0, "sis_partoffs");

h::arm_trap(m);

// J0: a mid phase, so the trail spans all three segments.
let n0 = check_trail(m, REC, OFFS, PTRS, 0x18, 0, 0, 0x00200030, "j0");
if n0 == 0 { throw "j0 placed nothing"; }
vectors += 1;
print("j0 ok");

// J1: the $0D kind takes the other offset pair.
check_trail(m, REC, OFFS, PTRS, 0x18, 0, 0x0D, 0x00200030, "j1");
vectors += 1;
print("j1 ok");

// J2: a high count puts the phase past 8 for the early
// particles, so they are skipped and the offset table still
// advances past them.
check_trail(m, REC, OFFS, PTRS, 0x08, 0, 0, 0x00200030, "j2");
vectors += 1;
print("j2 ok");

// J3: a count of $20 makes the phase zero, so the early
// particles sit at the source.
check_trail(m, REC, OFFS, PTRS, 0x20, 0, 0, 0x00200030, "j3");
vectors += 1;
print("j3 ok");

// J4: the last count, where the answer turns 1.
check_trail(m, REC, OFFS, PTRS, 0x01, 0, 0, 0x00200030, "j4");
vectors += 1;
print("j4 ok");

print("diff_13d38: " + vectors + " vectors ok");
