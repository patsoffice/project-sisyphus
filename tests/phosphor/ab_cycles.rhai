// ab_cycles.rhai - how much slower is our port, in cycles?
//
//   phosphor-script run tests/phosphor/ab_cycles.rhai \
//     --machine marblemadness <roms>
//
// The same two cartridges ab_sub.rhai compares for correctness, timed
// instead: enter the routine, step until it returns, count the cycles.
// The control runs Atari's routine and the substituted set runs ours,
// both reached from the real game with real arguments, so the ratio is
// measured on the inputs that actually occur.
//
// WHY NOT SIZEDIFF. `make sizediff` compares BYTES, and bytes are a
// proxy that misleads here: a variable-count `rol.l` is two bytes and
// 28 cycles on a 68010, while the `clr.w`/`or.w` pair that replaces one
// `or.w` is four bytes and 8. Optimising the ratio this prints is
// optimising the thing that made the A/B runs drift apart.
//
// FEW CALLS, BY DESIGN. Stepping is per cycle, so a call costs about as
// many steps as cycles; a handful of calls is enough for a routine
// whose work does not depend on its arguments, and 60 would be slow for
// no extra information.

const CONTROL_SET = "build/romset-stock";
const SUB_SET = "build/romset-mod";
const ROM3_ELF = "build/rom3.elf";
const CALLS = 5;
const WARMUP = 300;
// A call that has not returned within this many cycles is reported
// rather than hanging the run.
const CEILING = 20000;

const ROUTINES = [
    #{ "name": "1ABD4", "control": 0x1ABD4 },
    #{ "name": "1A9CC", "control": 0x1A9CC }
];

fn rd_l(m, at) {
    let v = 0;
    let i = 0;
    while i < 4 { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

// Cycles from the entry instruction to the instruction after the call.
// Measured by stepping, because that is the only clock a script has.
// `ceiling` is a parameter, not the constant: a top-level `const` is
// not visible inside a rhai `fn`.
fn cycles_at(m, at, calls, ceiling, label) {
    let seen = [];
    while seen.len() < calls {
        let ok = true;
        try { m.run_until(0, [at], 60); } catch { ok = false; }
        if !ok || m.regs(0)["PC"] != at { break; }
        let ret = rd_l(m, m.regs(0)["A7"]);
        let n = 0;
        while m.regs(0)["PC"] != ret && n < ceiling { m.step(); n += 1; }
        if n >= ceiling {
            throw label + ": a call did not return within " + ceiling +
                  " cycles";
        }
        seen.push(n);
    }
    seen
}

// THE MINIMUM, NOT THE MEAN. Stepping from entry to return counts
// every cycle that elapses, and an interrupt taken during the call is
// some of them: the ROM's $1A9CC measures 1881 cycles four times out of
// five and 7623 once, which is a VBLANK landing inside it, not the
// routine doing four times the work. The cheapest call is the only one
// guaranteed to be the routine alone.
fn fastest(xs) {
    if xs.len() == 0 { return 0; }
    let lo = xs[0];
    for x in xs { if x < lo { lo = x; } }
    lo
}

fn measure(set, r, shim, elf, calls, warmup, ceiling) {
    let m = open_lenient("marblemadness", set);
    let at = r.control;
    if shim != () {
        m.load_elf(elf);
        let a = ();
        try { a = m.address(0, shim); } catch { a = (); }
        if a == () { throw "no symbol " + shim + " in " + elf; }
        at = a;
    }
    m.run_frames(warmup);
    cycles_at(m, at, calls, ceiling, r.name)
}

for r in ROUTINES {
    let shim = "rom3_" + r.name.to_lower();
    let a = measure(CONTROL_SET, r, (), ROM3_ELF, CALLS, WARMUP, CEILING);
    let b = measure(SUB_SET, r, shim, ROM3_ELF, CALLS, WARMUP, CEILING);
    if a.len() == 0 || b.len() == 0 {
        throw "$" + r.name + ": no calls reached - are both sets built?";
    }
    let ra = fastest(a);
    let rb = fastest(b);
    // Integer arithmetic only, so the ratio is scaled by 100.
    let pct = if ra > 0 { (rb * 100) / ra } else { 0 };
    print("$" + r.name + ": ROM " + ra + " cycles, ours " + rb +
          " -- " + (pct / 100) + "." + (pct % 100) + "x");
    print("   ROM  " + a);
    print("   ours " + b);
}
