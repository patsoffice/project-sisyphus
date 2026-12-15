// ab_cycles.rhai - how much slower is our port, in cycles?
//
//   make check-cycles MAME_ROMS=/path/to/roms
//
// The same two cartridges ab_sub.rhai compares for correctness, timed
// instead: enter the routine, step until it returns, count the cycles.
// The control runs Atari's routine and the substituted set runs ours,
// both reached from the real game with real arguments, so the ratio is
// measured on the inputs that actually occur.
//
// THE SAME ROUTINE TABLE, imported from routines.rhai, so a routine
// added for correctness is measured for cost without a second edit.
// Only `name`, `control` and `warmup` are used here.
//
// WHY NOT SIZEDIFF. `make sizediff` compares BYTES, and bytes mislead
// on this CPU: a variable-count `rol.l` is two bytes and 28 cycles,
// while the `clr.w`/`or.w` pair standing in for one `or.w` is four
// bytes and 8. Bytes also miss a routine's helpers - sizediff flags
// $1AD54 as `split?` and reports 0.45x, which is the measurement being
// wrong rather than our painter being half the size. `make rom3`
// reports the true closure; this reports the true cost.
//
// MIN AND MAX, and the gap between them is the point. Stepping counts
// every cycle that elapses, and an interrupt taken during the call is
// some of them - the ROM's $1A9CC measures 1881 four times out of five
// and 7623 once, which is a VBLANK landing inside it. So the MINIMUM is
// the routine alone. The MAXIMUM is reported beside it because a
// routine that branches spends different amounts on different inputs,
// and a min alone would quietly report the cheapest path through one:
// the painter branches heavily. A wide spread on BOTH sides means
// branchiness; a wide spread on one means an interrupt landed.

const CONTROL_SET = "build/romset-stock";
const SUB_SET = "build/romset-mod";
const ROM3_ELF = "build/rom3.elf";
const CALLS = 12;
const WARMUP = 300;
// A call that has not returned within this many cycles is reported
// rather than hanging the run. Generous: the painter's run takes tens
// of thousands on its own, a frame is about 119,000 at 7.159MHz, and an
// interrupt landing inside a call adds its handler to the count.
const CEILING = 400000;

import "../../build/memmap" as mm;
import "routines" as rt;

let ROUTINES = rt::routines(mm::at(), mm::len());

// One routine, for the development loop: `--define only=1A80A`. Same
// contract as ab_sub.rhai's, including that unset means all, so the
// report stays whole-table unless somebody asks for less.
let ONLY = "";
try { if params.only != () { ONLY = "" + params.only; } } catch { ONLY = ""; }
if ONLY != "" { print("ab_cycles: ONLY " + ONLY); }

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

fn lowest(xs) {
    let lo = xs[0];
    for x in xs { if x < lo { lo = x; } }
    lo
}

fn highest(xs) {
    let hi = xs[0];
    for x in xs { if x > hi { hi = x; } }
    hi
}

// Scaled by 100, because rhai has integers here and a ratio wants two
// decimal places.
fn ratio(ours, rom) {
    if rom > 0 { (ours * 100) / rom } else { 0 }
}

fn show(pct) {
    "" + (pct / 100) + "." + (if pct % 100 < 10 { "0" } else { "" }) +
        (pct % 100) + "x"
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

let worst = 0;
let worst_name = "";

for r in ROUTINES {
    if ONLY != "" && r.name.to_upper() != ONLY.to_upper() { continue; }
    // The shim, unless the row names a symbol to watch instead: once a
    // routine's caller is substituted too, its shim is no longer the
    // entry anyone reaches and the port symbol is. ab_sub.rhai carries
    // the long version of why.
    let shim = if r.watch == () { "rom3_" + r.name.to_lower() } else { r.watch };
    let warm = if r.warmup == () { WARMUP } else { r.warmup };
    let a = measure(CONTROL_SET, r, (), ROM3_ELF, CALLS, warm, CEILING);
    let b = measure(SUB_SET, r, shim, ROM3_ELF, CALLS, warm, CEILING);

    if a.len() == 0 || b.len() == 0 {
        print("  $" + r.name + ": not reached - warmup " + warm +
              " may be too early, or the set is unbuilt");
        continue;
    }

    let ra = lowest(a);
    let rb = lowest(b);
    let pct = ratio(rb, ra);
    print("  $" + r.name + ": ROM " + ra + " cycles, ours " + rb +
          " -- " + show(pct) + "   (" + a.len() + "/" + b.len() +
          " calls)");
    // The spread, which says whether the minimum means much: equal
    // min and max is a routine that does the same work every time.
    print("      spread: ROM " + ra + ".." + highest(a) +
          ", ours " + rb + ".." + highest(b));
    if pct > worst {
        worst = pct;
        worst_name = "$" + r.name;
    }
}

print("ab_cycles: worst ratio " + show(worst) + " at " + worst_name);
