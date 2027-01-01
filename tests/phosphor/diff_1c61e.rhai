// diff_1c61e.rhai - ROM-vs-C differential for $1C61E, the table
// interpolation, ported as sis_1c61e. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1c61e.rhai \
//     --machine marblemadness <roms>
//
// A leaf and a pure function: the argument's top six bits pick
// an entry of the table at $1EE6E and its low ten interpolate
// toward the next one.
//
//     idx  = (v >> 10) - $C        the shift is LOGICAL
//     frac = v & $3FF
//     answer = tab[idx] + ((tab[idx+1] - tab[idx]) * frac >> 10)
//
// THE SHIFT IS LOGICAL AND THE BIAS IS SIGNED. A negative
// argument therefore indexes from the top of the range rather
// than below the bottom, which a port using an arithmetic shift
// would get wrong in exactly the cases that matter.
//
// AND IT IS TESTED IN RANGE. J4 used to pass $F000, whose index is
// 48 against a 25-entry table, so the ROM read whatever followed
// $1EE6E and our port read its own transcription's neighbors: the
// vector could only ever disagree, and the file sat on the stock set
// for it. The top bit is what the vector is actually about, and
// $8000 through $8FFF sets it while still landing inside the table,
// so the arithmetic-shift port is caught without reading past the
// end.
//
// $8000 IS NOT A FABRICATED INPUT. Breaking at $1C61E across a full
// playthrough gives 5876 calls with arguments from $3EEC to $8000,
// none of them below $3000 or above $93FF, so the measured maximum
// is exactly the value J4 now passes.
//
// THE DELTA IS A WORD SUBTRACT, so a pair that straddles the
// 16-bit wrap gives a wrapped difference rather than a wide
// one. J3 picks an index where the table falls, so the delta is
// negative and the interpolation runs downhill.
//
// The expectations are computed from the ROM table itself.

import "mach" as h;

// THE PATCHED IMAGE, AND NOT THE ONE ON THE COMMAND LINE. check-phosphor
// runs this with --machine marblemadness $(MAME_ROMS), which is Atari's
// stock set, so a script that never opens a romset compares Atari with
// the model and says nothing about our port. This line was missing when
// $13D38 was ported: its differential passed green with a deliberate bug
// in the port, which is how the omission came to light.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

let TAB = m.address(0, "sis_sqrttab");

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

fn s16(v) {
    if v > 32767 { v - 65536 } else { v }
}

fn fdiv(v, d) {
    let q = v / d;

    if v < 0 && q * d != v { q - 1 } else { q }
}

// The routine's own arithmetic, in the widths it uses.
fn model(m, tab, v) {
    let idx = s16(((v & 0xFFFF) / 1024 - 0xC) & 0xFFFF);
    let frac = v & 0x3FF;
    let base = s16(h::rd16(m, tab + ((idx * 2) & 0xFFFFFFFF)));
    let next = s16(h::rd16(m, tab + (((idx + 1) * 2) & 0xFFFFFFFF)));
    let d = s16((next - base) & 0xFFFF);

    s16((fdiv(frac * d, 1024) + base) & 0xFFFF)
}

// Not `call`: Rhai reserves that word.
fn lerp(m, tab, v, label) {
    let got = h::plant(m, 0x401280, 0x1C61E, label, 20000, [v]);

    want(s16(got & 0xFFFF), model(m, tab, v), label);
    want(got & 0xFFFF0000, if model(m, tab, v) < 0 { 0xFFFF0000 } else { 0 },
         label + " sign-extended to a long");
}

h::arm_trap(m);

// J0: a fraction of zero lands exactly on an entry.
lerp(m, TAB, 0xC << 10, "j0 frac 0");
lerp(m, TAB, 0x10 << 10, "j0 another entry");
vectors += 1;
print("j0 ok");

// J1: a half fraction is halfway between two entries.
lerp(m, TAB, (0xC << 10) + 0x200, "j1 half");
lerp(m, TAB, (0x10 << 10) + 0x200, "j1 half again");
vectors += 1;
print("j1 ok");

// J2: the top of the fraction, one short of the next entry.
lerp(m, TAB, (0xC << 10) + 0x3FF, "j2 frac $3FF");
vectors += 1;
print("j2 ok");

// J3: a scattering across the range, which takes whatever
// slopes the table happens to have including downhill ones.
for k in 0..12 {
    lerp(m, TAB, ((0xC + k) << 10) + k * 0x37, "j3 step " + k);
}
vectors += 1;
print("j3 ok");

// J4: a high argument, where the LOGICAL shift puts the index
// near the top rather than negative.
lerp(m, TAB, 0x8000, "j4 top bit, the measured maximum");
lerp(m, TAB, 0x8C00, "j4 top bit, index 23");
vectors += 1;
print("j4 ok");

print("diff_1c61e: " + vectors + " vectors ok");
