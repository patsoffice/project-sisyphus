// diff_17230.rhai - ROM-vs-C differential for $17230, the acid
// table walk, ported as sis_acid_step_all. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_17230.rhai \
//     --machine marblemadness <roms>
//
// The acid-side twin of $1493C: no state and no answer, just
// the seven stride-$42 records from $401482 handed to $1725A in
// order. So the only thing a port can get wrong is WHICH
// addresses it passes and HOW MANY times.
//
// Same technique as diff_1493c.rhai and diff_10fce.rhai: break
// at the callee's entry, read the argument the caller pushed at
// (a7+4), then return by hand so the callee never runs. $1725A
// has its own differential, and keeping it out of this one means
// the records need no staging.
//
// BOTH LEGS, AND THE RETURN ADDRESS IS NOT COMPARED BETWEEN THEM.
// The dormant version of this script ran one machine on the stock
// set and asserted each call returned to $1724A, which is Atari's
// instruction after the jsr; our port returns into ROM3 instead,
// so that address is a fact about the leg and not about the walk.
// What IS the same on both legs is the sequence of record
// addresses and its length, so that is what the two legs compare.

import "mach" as h;

const RECS = 0x401482;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Enter the routine at its entry on whichever image is open and
// collect the record address of every call to the step, returning
// from each by hand. Stops at the planted trap, so an eighth call
// would have to come back as an eighth entry in the list.
//
// THE CALLEE IS AN ARGUMENT AND IT HAS TO BE. This stopped at the
// ROM address $1725A on both legs, which worked only while the step
// was still Atari's: our walk reached it through a thunk that jumped
// to the patched entry. $1725A is substituted now, so our walk calls
// sis_acid_step as a plain C call and never touches that address -
// the breakpoint would never fire and the ported leg would collect
// no records at all, while the stock leg collected seven. NAME THE
// EDIT: pass 0x1725A for the ported leg below and it fails on the
// call count, not on an address.
fn walk(m, label, callee) {
    h::arm_trap(m);
    h::budget(m, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x17230);

    let args = [];
    let guard = 0;
    while guard < 12 {
        guard += 1;
        // Either the next callee entry or the planted return,
        // whichever comes first.
        m.run_until(0, [callee, 0x400160], 40000);
        if m.pc(0) == 0x400160 {
            break;
        }
        let sp = m.regs(0)["A7"];
        args.push(h::rd32(m, sp + 4));
        m.set_reg(0, "a7", sp + 4);
        m.set_reg(0, "pc", h::rd32(m, sp));
    }
    h::check_clean(m, label);
    args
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

let seen = [];

for pass in 0..2 {
    let ported = pass == 1;
    let name = if ported { "ported" } else { "rom" };
    let mm = leg(ported);
    // Atari's walk reaches the ROM entry; ours reaches our own symbol.
    let callee = if ported { mm.address(0, "sis_acid_step") } else { 0x1725A };
    let args = walk(mm, "17230 " + name, callee);

    // Seven calls and no eighth: the counter at $1724E trips at 7,
    // and a port that walked SIS_ACIDREC_COUNT wrong shows up here
    // as a different length before any address is compared.
    want(args.len(), 7, name + ": call count");
    vectors += 1;

    for k in 0..7 {
        want(args[k], RECS + k * 0x42, name + " call " + k + " record");
        vectors += 1;
    }
    seen.push(args);
}

// The two legs against each other, which is the only comparison
// that can see a port whose walk agrees with a wrong constant in
// this file rather than with the ROM.
if seen[0] != seen[1] {
    throw "the two legs disagree: rom " + seen[0] + " vs ported " + seen[1];
}
vectors += 1;

print("diff_17230: " + vectors + " vectors ok across two legs");
