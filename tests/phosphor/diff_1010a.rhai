// diff_1010a.rhai - ROM-vs-C differential for $1010A and $10110, the
// interrupt bracket, ported as sis_irq_unmask and sis_irq_mask.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1010a.rhai \
//     --machine marblemadness <roms>
//
// TWO INSTRUCTIONS EACH AND ONE WITNESS: the status register. $1010A is
// `move.w #$2000,SR` and $10110 is `move.w #$2700,SR`, so between them
// the only thing either can be said to do is leave SR holding a
// constant. There is nothing else to compare and nothing else to get
// wrong, which is why every vector below reads the WHOLE register
// rather than the mask.
//
// THE CONDITION CODES ARE THE PART A WRONG PORT KEEPS. Reaching for the
// mask alone - `ori.w #$0700,SR`, or an and of $F8FF - gives the right
// interrupt level and the wrong register, because `move.w #imm,SR`
// writes the low byte too and clears all five flags. Every vector here
// enters with all five SET, so a mask-only port fails on the first one
// instead of passing every test anybody would think to write.
//
// IT RUNS BOTH LEGS. The ROM leg opens the stock set and the ported leg
// opens romset-mod with rom3.elf over it; a script bound by --machine
// alone would compare Atari's two instructions with a reading of
// Atari's two instructions.

import "mach" as h;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Call one of the two with SR staged, and hand back the SR it left.
// The plant is spelled out rather than taken from mach because
// h::plant forces $2700 of its own, which is the very thing under
// test.
fn sr_call(m, entry, sr_in, label) {
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", sr_in);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", entry);
    m.run_until(0, 0x400160, 20000);
    h::check_clean(m, label);
    m.regs(0)["SR"]
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    h::arm_trap(mm);
    mm
}

for pass in 0..2 {
let m = leg(pass == 1);

// V0: $1010A from a fully masked level with every condition code set.
// $2000 and nothing else: mask down to 0, flags gone.
want(sr_call(m, 0x1010A, 0x271F, "v0"), 0x2000,
     "v0 $1010A writes the whole SR");
vectors += 1;

// V1: $10110 the other way, from mask 0 with the flags set. A port
// that or-ed $0700 in would answer $271F here and pass a test that
// only read the mask.
want(sr_call(m, 0x10110, 0x201F, "v1"), 0x2700,
     "v1 $10110 writes the whole SR");
vectors += 1;

// V2: from the middle. Level 6 is neither of the two constants, so
// this separates a write from any arithmetic on what was there.
want(sr_call(m, 0x1010A, 0x2600, "v2"), 0x2000, "v2 $1010A from level 6");
want(sr_call(m, 0x10110, 0x2600, "v2b"), 0x2700, "v2 $10110 from level 6");
vectors += 1;

// V3: and from each one's own answer, which is the call the game
// actually makes twice in a row. Idempotent, and a port that toggled
// rather than assigned would fail exactly here.
want(sr_call(m, 0x1010A, 0x2000, "v3"), 0x2000, "v3 $1010A is idempotent");
want(sr_call(m, 0x10110, 0x2700, "v3b"), 0x2700, "v3 $10110 is idempotent");
vectors += 1;

// V4: the two compose. Mask, then unmask, and the register is back to
// the enable constant rather than anywhere in between.
let once = sr_call(m, 0x10110, 0x201F, "v4");
want(once, 0x2700, "v4 the mask leg");
want(sr_call(m, 0x1010A, once, "v4b"), 0x2000, "v4 then the unmask leg");
vectors += 1;
}

print("1010a ok: " + vectors + " vectors across two legs");
