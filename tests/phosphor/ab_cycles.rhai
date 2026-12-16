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
// PAIRED PER CALL, which is the correction to how this script used to
// report. Stepping counts every cycle that elapses, and an interrupt
// taken during a call is some of them - the ROM's $1A9CC measures 1881
// four times out of five and 7623 once, which is a VBLANK landing
// inside it - so the headline was min(ours) over min(ROM), the idea
// being that the minimum is the routine alone.
//
// THAT PAIRS UNLIKE CALLS. The two runs make the same twelve calls in
// the same order, but a branchy routine costs a different amount on
// each, so min(ours) and min(ROM) are usually DIFFERENT CALLS and
// their ratio is not a ratio of anything. $1AD54 reported 0.83x before
// its `mem` drop and 0.92x after, while the paired numbers say it got
// faster on eleven of the twelve and 7% faster over all of them: the
// ROM's cheapest call is its eighth and ours moved to its twelfth.
//
// So the ratios are taken call by call and the MEDIAN is reported. The
// median rather than the mean because about one call in twelve carries
// an interrupt and a mean would carry it too.
//
// AN INTERRUPT COSTS ABOUT 5,850 CYCLES here, and it lands in whatever
// call the phase puts it in, so WHICH pairs are spoiled changes from
// build to build even though each build is deterministic. That moves
// the median by a slot when several are spoiled at once: $1AA38 read
// 1.02x with no spoiled pair and 1.06x with three, on code whose
// clean pairs were 1.01x and 1.07x in both. So a median that moves
// without a matching change in the code is checked against the pairs,
// which `ONLY=` prints: a spoiled pair is one side of one call sitting
// about 5,850 above where its neighbors put it.
//
// Min and max cycles are
// still printed as the spread - equal min and max is a routine that
// does the same work every time, and for one of those the old metric
// was right all along - and the spread of the per-call RATIOS is
// printed beside them, where a lone outlier is an interrupt rather
// than a slow path.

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

// THE MIDDLE RATIO OF THE PAIRED CALLS. Both runs reach the same
// twelve calls - the game's logic does not depend on our cycle
// counts, and the control array is identical build to build - so call
// i on one side is call i on the other and the ratios can be taken
// per call. The MEDIAN of those is the headline because one call in
// twelve tends to carry an interrupt, on one side or the other, and a
// mean would carry it too.
fn median(xs) {
    let s = [];
    for x in xs { s.push(x); }
    let i = 1;
    while i < s.len() {
        let v = s[i];
        let j = i - 1;
        while j >= 0 && s[j] > v { s[j + 1] = s[j]; j -= 1; }
        s[j + 1] = v;
        i += 1;
    }
    s[s.len() / 2]
}

fn paired_ratios(ours, rom) {
    let n = if ours.len() < rom.len() { ours.len() } else { rom.len() };
    let out = [];
    let i = 0;
    while i < n { out.push(ratio(ours[i], rom[i])); i += 1; }
    out
}

fn show(pct) {
    "" + (pct / 100) + "." + (if pct % 100 < 10 { "0" } else { "" }) +
        (pct % 100) + "x"
}

// The diagnostic recording, as ab_sub.rhai spells it. A row reached
// only with the service switch held has to be driven the same way here
// or it reports nothing - and reporting nothing is not silent, because
// tools/ab_summary.py's completeness check fails on a routine that was
// asked for and did not answer. That is how this was caught.
fn diag_movie() {
    "tests/phosphor/movies/marblemadness-diag-7450.phmi"
}

fn measure(set, r, shim, elf, calls, warmup, ceiling) {
    let m = open_lenient("marblemadness", set);
    if r.movie == "diag" {
        m.load_movie_lenient(diag_movie());
    }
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
    let rs = paired_ratios(b, a);
    let pct = median(rs);
    print("  $" + r.name + ": ROM " + ra + " cycles, ours " + rb +
          " -- " + show(pct) + "   (" + a.len() + "/" + b.len() +
          " calls)");
    // The spread, which says whether one number means much: equal
    // min and max is a routine that does the same work every time.
    // The RATIO spread is the one to read for a branchy routine - a
    // single outlier there is an interrupt, not a slow path.
    print("      spread: ROM " + ra + ".." + highest(a) +
          ", ours " + rb + ".." + highest(b) +
          ", per call " + show(lowest(rs)) + ".." + show(highest(rs)));
    // UNDER ONLY, the calls themselves. Asking for one routine is
    // asking for the detail, and a wide ratio spread is only readable
    // against the pairs that produced it: an interrupt shows up as one
    // side of one pair being several times its neighbors.
    if ONLY != "" {
        print("      ROM  per call: " + a);
        print("      ours per call: " + b);
    }
    if pct > worst {
        worst = pct;
        worst_name = "$" + r.name;
    }
}

print("ab_cycles: worst ratio " + show(worst) + " at " + worst_name);
