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
// Only `name`, `control`, `warmup`, `port` and `watch` are used here.
//
// BODY AND WRAPPER, REPORTED SEPARATELY, because the two are not the
// same question and only one of them is about our C. This script
// measures from the PATCHED ENTRY, which is the shim - so whatever the
// shim does to turn the ROM's arguments into the port's lands inside
// every row's window, while Atari's routine simply IS its own entry.
// A row naming a `port` is split at it: wrapper is entry to port, body
// is port to return, and the body ratio is the one a port should be
// optimized against. The totals are unchanged, so the headline still
// compares with every run taken before the split existed.
//
// IT IS NOT A SMALL CORRECTION ON A SMALL ROUTINE. $26B66 holds the
// worst total ratio in the table at 2.23x on a 97-cycle routine, where
// three pushes and a reload are most of the 120-cycle gap; three shims
// that are already a single `jmp` ($1B5A6, $12886, $28C38) gap 4, 12
// and 16 cycles against bodies at parity, which is what the wrapper
// costs when there is nothing left of it. The ports behind the three
// LARGEST gaps - $28468, $1CABA, $26B10 - sit behind the cheapest shim
// shape there is, so those gaps are body and no collapse will touch
// them.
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

// BOTH ARE PER-ROW OVERRIDABLE, with `ceiling` and `calls` in the row.
// A routine whose closure spans frames rather than instructions fits
// neither default: $16EC6 takes about 7.1 million cycles a call, sixty
// frames, because $1A444 builds the whole level inside it. Twelve such
// calls stepped twice over is minutes of wall clock for a figure whose
// last three digits are ours, so that row asks for one call and a
// ceiling that fits it.
//
// THE OVERRIDE DOES NOT WEAKEN THE MEASUREMENT, it is what makes one
// possible at all: without a ceiling the row throws, and the gate
// reports nothing rather than a number.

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

// Cycles from the entry instruction to the instruction after the call,
// and - when `port` is an address - how many of them had elapsed when
// the port was first entered. Measured by stepping, because that is the
// only clock a script has. `ceiling` is a parameter, not the constant: a
// top-level `const` is not visible inside a rhai `fn`.
//
// ONE WALK, NOT TWO RUNS. The split could be had by measuring the port
// in a second run with `watch`, and that misattributes on exactly the
// shared routines it matters for: sis_qpush is also reached from
// $13334's closure and sis_accum from $261BC's, so a port-side run
// records calls the shim-side run never made and the two sequences do
// not pair. Taking the inner break inside the same walk pairs by
// construction, and costs one substituted run instead of two.
//
// BOTH FACTS THE SPLIT RESTS ON ARE MEASURED, not assumed, and
// tests/phosphor/probe_step.rhai is where: that a step is a CYCLE and
// the PC is a prefetch pointer, and that the long at A7 as the port
// begins is the shim's own return address. Neither is obvious and the
// first reading of each was wrong.
//
// SO BODY IS TOTAL MINUS WRAPPER, derived and not separately measured.
// There is no drift to check between them and nothing here pretends to
// check one: what the identity is worth is that the TOTAL is still the
// number this script has always reported, so a decomposed row's
// headline is comparable with every run before this field existed.
fn cycles_at(m, at, port, calls, ceiling, label) {
    let seen = [];
    let wrap = [];
    while seen.len() < calls {
        // IN 60-FRAME HOPS, because run_until will not take a larger
        // max_frames - it throws above 60, which is filed as mzw1 - and
        // a routine can be sparser than that. A single wait reported
        // $1912C as "not reached" when its first call after a 9040
        // warmup is at frame 9332, nearly 300 frames out.
        //
        // NO ROW NEEDS THIS TODAY, which is worth saying: it was added
        // for $1912C and that row is gone, for a reason routines.rhai
        // gives. It stays because "not reached" on a merely SPARSE
        // routine is a wrong answer, and the next one will hit it.
        //
        // The budget is eight hops, about 480 frames - bounded, so an
        // unreachable row still reports "not reached" rather than
        // spinning to the end of the recording.
        let ok = true;
        let hops = 0;
        while hops < 8 {
            ok = true;
            try { m.run_until(0, [at], 60); } catch { ok = false; }
            hops += 1;
            if ok && m.regs(0)["PC"] == at { break; }
        }
        if !ok || m.regs(0)["PC"] != at { break; }
        let ret = rd_l(m, m.regs(0)["A7"]);
        let n = 0;
        let w = -1;
        let inner = ();
        let bend = -1;
        let arrived = false;
        let back = false;
        while m.regs(0)["PC"] != ret && n < ceiling {
            m.step();
            n += 1;
            if port != () {
                let pc = m.regs(0)["PC"];
                // THE PC IS A PREFETCH POINTER, so an address shows up
                // one cycle into the instruction that reaches it, with
                // that instruction's remaining cycles still to run.
                // Taking the FIRST step at the port as the boundary
                // charged those to the body: $12886, whose shim is a
                // bare `jmp`, read a 1-cycle wrapper and an 84-cycle
                // body against a 73-cycle ROM. The run of steps holding
                // the address IS that instruction finishing, so each
                // boundary is taken at the LAST of them. Corrected,
                // $12886 reads a 12-cycle wrapper - the `jmp` exactly -
                // and a 73-cycle body, which is parity with the ROM to
                // the cycle.
                if w < 0 {
                    // WHERE THE PORT WILL RETURN TO. Read on every step
                    // of the transfer instruction's tail, so the value
                    // that survives is A7 at its LAST cycle: the jsr has
                    // pushed by then and the port's first instruction
                    // has not run. Reading one cycle later instead -
                    // after that first instruction has begun - gets a
                    // stack that a port opening with a push has already
                    // moved, which is what $1A9CC, $1AA38 and $18FD0
                    // threw on. For a bare jump nothing is pushed and
                    // this is the ROM's own call site, so the shim has
                    // no teardown; for a `pea; jsr; addql; rts` forward
                    // it is the addql, and the cycles from there to the
                    // return are wrapper too.
                    if pc == port {
                        arrived = true;
                        inner = rd_l(m, m.regs(0)["A7"]);
                    } else if arrived {
                        w = n - 1;
                        if inner != ret &&
                           (inner <= at || inner >= at + 0x80) {
                            throw label + ": the port's return address $" +
                                  inner.to_hex() + " is neither the ROM's " +
                                  "call site nor inside the shim at $" +
                                  at.to_hex() + " - A7 was read at the " +
                                  "wrong cycle, or the shim's shape changed";
                        }
                    }
                } else if bend < 0 {
                    if pc == inner { back = true; }
                    else if back { bend = n - 1; }
                }
            }
        }
        if n >= ceiling {
            throw label + ": a call did not return within " + ceiling +
                  " cycles";
        }
        // THE CALL'S OWN RETURN IS THE CAP on the walk to the port, and
        // reaching it without having arrived means the shim no longer
        // forwards where the row says. Thrown rather than reported as a
        // zero wrapper, which would read as a collapse already done.
        if port != () && w < 0 {
            throw label + ": call " + seen.len() + " returned without " +
                  "entering its port - the shim's shape changed, or the " +
                  "row's `port` names the wrong symbol";
        }
        seen.push(n);
        // THE WRAPPER IS BOTH ENDS. A collapse to a tail jump removes
        // the marshalling before the port AND the teardown after it, so
        // the two are one number. `bend` unset means the port's return
        // ended the walk - a bare jump, where there is no teardown.
        if port != () {
            if bend < 0 { bend = n; }
            wrap.push(w + (n - bend));
        }
    }
    [seen, wrap]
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

// THE WHOLE GAME, AND IT DOES NOT SERVE A LEVEL-GATED ROUTINE. This was
// added to cost $1912C and $1844A, which are gated on the level word at
// 4 and 3 and so run in neither attract nor the diagnostic menu, and it
// does not work: warmed 9040 frames the control machine reads level
// word 4 and the substituted machine reads 1. The open-loop drift in a
// played game is wide enough to put the two builds in DIFFERENT LEVELS,
// so our port returns on its gate while Atari's walks nine records and
// the ratio compares a gate check with a full walk.
//
// That is where the `abtest: false` tolerance ends: drift that shifts
// WHEN a routine runs is survivable for cost, drift that changes WHICH
// BRANCH runs is not. Kept because the loader is correct and harmless
// and a future row may want a recording for a reason other than a level
// gate; routines.rhai says why no row uses it today.
// project-sisyphus-bb80.
fn game_movie() {
    "tests/phosphor/movies/marblemadness-all-levels-highscore.phmi"
}

fn measure(set, r, shim, elf, calls, warmup, ceiling) {
    let m = open_lenient("marblemadness", set);
    if r.movie == "diag" {
        m.load_movie_lenient(diag_movie());
    } else if r.movie == "all_levels" {
        m.load_movie_lenient(game_movie());
    }
    let at = r.control;
    let port = ();
    if shim != () {
        m.load_elf(elf);
        let a = ();
        try { a = m.address(0, shim); } catch { a = (); }
        if a == () { throw "no symbol " + shim + " in " + elf; }
        at = a;
        // The inner break, on the SUBSTITUTED SIDE ONLY: the control
        // runs Atari's routine, which has no wrapper to separate out.
        // A row carrying `watch` is entered at its port already, so it
        // has no wrapper either and asks for no split.
        if r.port != () && r.watch == () {
            let p = ();
            try { p = m.address(0, r.port); } catch { p = (); }
            if p == () { throw "no symbol " + r.port + " in " + elf; }
            port = p;
        }
    }
    m.run_frames(warmup);
    cycles_at(m, at, port, calls, ceiling, r.name)
}

let worst = 0;
let worst_name = "";
let worst_body = 0;
let worst_body_name = "";

for r in ROUTINES {
    if ONLY != "" && r.name.to_upper() != ONLY.to_upper() { continue; }
    // UNREACHABLE, WHICH IS NOT THE SAME AS RETIRED. A drift-retired
    // row is still costed here, because cost does not care when the two
    // machines are - that is why this gate has no `abtest` check. A row
    // nothing ENTERS cannot be costed at all: its only caller was
    // substituted, so the ROM never reaches the shim, and an inlined
    // port is not entered either.
    if r.unreachable == true {
        print("  $" + r.name + " unreachable: neither the shim nor the " +
              "port symbol is entered once its caller is substituted");
        continue;
    }
    // UNCALLABLE, WHICH IS A THIRD THING AGAIN. The row above is for a
    // routine nothing enters. This is for one that IS entered, every
    // frame, but never by a CALL: $10116 is the VBLANK handler and
    // leaves through `rte`, which pops a format-0 exception frame
    // rather than a return address. A paired call to it does not come
    // back, and this gate's own answer was to spend 400,000 cycles
    // waiting before saying so.
    //
    // It is kept apart from `unreachable` rather than folded into it
    // because that key states a reason - the caller was substituted -
    // which is false here, and a false reason that happens to silence a
    // gate is worse than a noisy gate. NAME THE EDIT THAT MAKES THIS
    // FAIL: take `uncallable` off the row and check-cycles hangs out
    // its 400,000 cycles and fails, which is exactly how it was found.
    if r.uncallable == true {
        print("  $" + r.name + " uncallable: it leaves through `rte`, so " +
              "no paired call returns and there is nothing to cost");
        continue;
    }
    // A ROUTINE THAT SPENDS FRAMES CANNOT BE COSTED IN CYCLES, which is
    // a third reason and not a variant of either above: $1464A returns,
    // and it is reached, but it holds for 60 frames at $1480A and waits
    // for more in both of its banner blocks, so its call is about 1.8
    // million cycles of which nearly all is the pacing. A ceiling wide
    // enough to admit it would measure the VBLANK period, and a ratio
    // off that measurement would read as a result.
    //
    // THE COST THAT MATTERS IS ALREADY WRITTEN DOWN, in $100E0's row
    // below: ours is 3.69x there and the reason is bios_perform, which
    // belongs to every BIOS call site rather than to any one routine.
    // $1464A makes six such calls, once, at power-up.
    //
    // NAME THE EDIT THAT MAKES THIS FAIL: take `framepaced` off the row
    // and check-cycles spends its 400,000 cycles and reports "a call
    // did not return", which is how this was found.
    if r.framepaced == true {
        print("  $" + r.name + " frame-paced: its call spends frames " +
              "waiting on the display, so a cycle count of it would be " +
              "a measurement of the frame period");
        continue;
    }
    // The shim, unless the row names a symbol to watch instead: once a
    // routine's caller is substituted too, its shim is no longer the
    // entry anyone reaches and the port symbol is. ab_sub.rhai carries
    // the long version of why.
    let shim = if r.watch == () { "rom3_" + r.name.to_lower() } else { r.watch };
    let warm = if r.warmup == () { WARMUP } else { r.warmup };

    // NOT SUBSTITUTED IS SKIPPED, NOT FAILED, and checked before either
    // measurement so neither warmup is spent on it. Most rows here name
    // routines now in old-ports/; each returns as its routine is
    // rewritten. ab_sub.rhai carries the long version of why the rows
    // stay rather than being deleted, and why this prints instead of
    // passing silently.
    {
        let probe = open_lenient("marblemadness", SUB_SET);
        probe.load_elf(ROM3_ELF);
        let have = ();
        try { have = probe.address(0, shim); } catch { have = (); }
        if have == () {
            print("  $" + r.name + " SKIPPED: no " + shim +
                  " in the image, so this routine is not substituted");
            continue;
        }
    }

    let ceil = if r.ceiling == () { CEILING } else { r.ceiling };
    let ncalls = if r.calls == () { CALLS } else { r.calls };

    let a = measure(CONTROL_SET, r, (), ROM3_ELF, ncalls, warm, ceil)[0];
    let sub = measure(SUB_SET, r, shim, ROM3_ELF, ncalls, warm, ceil);
    let b = sub[0];
    let wr = sub[1];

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
    // THE SPLIT, where the row asked for one. The body is what our C
    // actually costs against Atari's routine; the wrapper is argument
    // shuffling the ROM never does, because its routine IS its own
    // entry. On a small routine the wrapper is most of the gap, so the
    // headline above overstates how far behind the port is and the
    // BODY ratio is the one to optimize against.
    let bodies = [];
    if wr.len() > 0 {
        let i = 0;
        while i < wr.len() { bodies.push(b[i] - wr[i]); i += 1; }
        let bp = paired_ratios(bodies, a);
        let bpct = median(bp);
        // MINIMUM CYCLES, MEDIAN RATIO, which is the convention of the
        // two lines above: the minimum is the call with no interrupt in
        // it, and a ratio wants the median because about one call in
        // twelve carries one. Mixing them reads wrong - a median body
        // of 16000 printed beside a 9815-cycle minimum total, as this
        // first did on $1AA38, looks like a body longer than the call
        // that contains it.
        print("      body " + lowest(bodies) + " cycles -- " + show(bpct) +
              " vs ROM, wrapper " + lowest(wr) + " cycles at " + r.port);
        if r.delivery != () {
            print("      note: a DELIVERY shim - it tail-jumps onward " +
                  "instead of returning, so that call is counted on the " +
                  "wrapper side and none of this wrapper collapses");
        }
        if bpct > worst_body {
            worst_body = bpct;
            worst_body_name = "$" + r.name;
        }
    } else if r.watch != () {
        // Said rather than left blank: a reader comparing rows would
        // otherwise take a missing body line for a row that failed to
        // split, when it is a row with nothing to split.
        print("      body is the whole window: watched at " + r.watch +
              ", no shim is entered");
        if pct > worst_body {
            worst_body = pct;
            worst_body_name = "$" + r.name;
        }
    }
    // UNDER ONLY, the calls themselves. Asking for one routine is
    // asking for the detail, and a wide ratio spread is only readable
    // against the pairs that produced it: an interrupt shows up as one
    // side of one pair being several times its neighbors - in the
    // BODY column, since an interrupt inside the wrapper is rare
    // enough that a wrapper outlier is worth a second look.
    if ONLY != "" {
        print("      ROM  per call: " + a);
        print("      ours per call: " + b);
        if wr.len() > 0 {
            print("      wrapper per call: " + wr);
            print("      body    per call: " + bodies);
        }
    }
    if pct > worst {
        worst = pct;
        worst_name = "$" + r.name;
    }
}

print("ab_cycles: worst ratio " + show(worst) + " at " + worst_name);
// THE SECOND LINE IS THE ACTIONABLE ONE. The worst total ratio says
// which row reports worst; the worst body ratio says which PORT is
// actually slowest, with the wrapper the ROM never pays taken off.
// They are different routines, and optimizing the first is how a body
// at parity gets rewritten for nothing.
print("ab_cycles: worst body ratio " + show(worst_body) + " at " +
      worst_body_name);
