// ab_sub.rhai - is our routine correct, judged by the real game?
//
//   make romset-sub && phosphor-script run tests/phosphor/ab_sub.rhai \
//     --machine marblemadness <roms>
//
// Two cartridges, identical but for four bytes: a control carrying
// the genuine ROM, and one whose call site for a single routine has
// been redirected into the ROM3 window where our port is linked. Both
// are driven by the real game, so both see real inputs in the real
// order, and every call is compared.
//
// WHY THIS IS A BETTER ORACLE than anything else in this tree. Every
// other comparison here asks two DIFFERENT programs whether they
// agree, and needs an oracle built by hand - canonicalised PCs,
// aligned events, matched frames. Three conclusions died on exactly
// that. Here the two runs are the same program but for one routine,
// so a difference is attributable by construction, and the records
// are indexed BY CALL rather than by frame, so the cycle drift our
// code introduces cannot lie about anything.
//
// WHAT IT CANNOT SEE. Only what a run actually reaches, so coverage
// follows the attract path; and only the routine's interface - a
// wrong value that happens to produce the same answer for every input
// the game supplies is a pass here and a bug still.

const CONTROL_SET = "build/romset-stock";
const SUB_SET = "build/romset-mod";
const CALLS = 60;
// Default warmup, for a routine whose table entry names none.
const WARMUP = 300;

// THE ROUTINE TABLE IS SHARED with ab_cycles.rhai, which measures
// the cost of the same list this compares the behaviour of. Two
// copies would mean adding a routine in two places.
import "../../build/memmap" as mm;
import "routines" as rt;

let ROUTINES = rt::routines(mm::at(), mm::len());

// ONE ROUTINE, FOR THE DEVELOPMENT LOOP. `--define only=1A80A` compares
// that routine and skips the rest, which is the difference between a
// ten-second edit-and-check and a two-minute one. The cost of this
// comparison grows with every routine substituted - it opens two
// machines and runs them to each routine's own warmup - so the full
// table is the gate and one routine is the loop.
//
// Unset, empty or absent means all of them, so the gate is unchanged
// and nothing can silently narrow it: a build that forgets the flag
// checks everything rather than nothing.
let ONLY = "";
try { if params.only != () { ONLY = "" + params.only; } } catch { ONLY = ""; }
if ONLY != "" { print("ab_sub: ONLY " + ONLY); }

const ROM3_ELF = "build/rom3.elf";

// ---- the script stream's two addresses ------------------------
//
// A PLANTED SCRIPT POINTER CANNOT COMPARE EQUAL. Atari's stream sits
// at $1D40C and tools/scriptgen.py decodes it into sis_scripts, so the
// control leg writes $1DE9E where ours writes the same script's
// address inside our object. Both runs then read the same opcodes
// through them, which is the whole point, but the longs differ.
//
// A row asking for "scriptptr" has every value inside our stream
// mapped back to the address Atari's copy would carry, offset and all,
// so the rest of the written region is still compared byte for byte. A
// value outside it is left alone and still has to match.
//
// NAME THE EDIT THAT MAKES IT FAIL: plant a script one entry along,
// or at the stream's base rather than the entry's, and the mapped
// address stops matching the control's.
const SCRIPT_ROM_LO = 0x1D40C;
const SCRIPT_BYTES = 2740;

fn script_base(m) {
    let a = m.address(0, "sis_scripts");

    if a == () {
        throw "ab_sub: build/rom3.elf has no sis_scripts, so a " +
              "scriptptr row cannot map our pointers onto Atari's";
    }
    a
}

// A row asking for "levelptr" has our level headers mapped back onto
// Atari's before the compare. SINCE THE TERRAIN WAS CARRIED, a routine
// that reads sis_level_data sees sis_lN_header where the control leg
// sees $2BEE2, and the two legs differ on that value alone while every
// other read, the arguments and the written bytes all agree.
//
// A MAP AND NOT A MASK. Dropping the value would stop the row noticing
// that a leg took the WRONG header; translating keeps that, because a
// wrong entry maps to a different Atari address and still differs.
// Level 6's header is inside sis_l6_header_ext, whose first member is
// the header, so the symbol's own address is the one to map.
const LEVEL_ROM = [0x2BEE2, 0x2C54C, 0x2CD9E, 0x2D648, 0x2DE1E, 0x2E790];

fn level_pairs(m) {
    let out = [];
    let i = 0;
    while i < 6 {
        let sym = if i == 5 { "sis_l6_header_ext" } else {
            "sis_l" + (i + 1) + "_header"
        };
        let a = ();
        try { a = m.address(0, sym); } catch { a = (); }
        if a == () {
            throw "ab_sub: build/rom3.elf has no " + sym + ", so a " +
                  "levelptr row cannot map our headers onto Atari's";
        }
        out.push([a, global::LEVEL_ROM[i]]);
        i += 1;
    }
    out
}

fn level_xlate(vals, pairs) {
    let out = [];
    for v in vals {
        let got = v;
        for p in pairs {
            if v == p[0] { got = p[1]; }
        }
        out.push(got);
    }
    out
}

fn script_xlate(vals, base) {
    let out = [];
    for v in vals {
        if v >= base && v < base + global::SCRIPT_BYTES {
            out.push(global::SCRIPT_ROM_LO + (v - base));
        } else {
            out.push(v);
        }
    }
    out
}

fn rd(m, at, width) {
    let v = 0;
    let i = 0;
    while i < width { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

fn hexlist(xs) {
    let out = [];
    for x in xs { out.push("$" + x.to_hex()); }
    out
}

fn step_off(m, pc) {
    let g = 0;
    while g < 600 {
        m.step();
        if m.regs(0)["PC"] != pc { return true; }
        g += 1;
    }
    false
}

// A FUNCTION RATHER THAN A CONST, because a top-level const is not in
// scope inside a fn here; the routine table's header records the same
// constraint about imports.
fn movie() {
    "tests/phosphor/movies/marblemadness-1787708076.phmi"
}

// The diagnostic screens, and the only recording that actually drives a
// row. See the note at `r.movie` below for why a menu can and a played
// game cannot.
fn diag_movie() {
    "tests/phosphor/movies/marblemadness-diag-7450.phmi"
}

fn rdbytes(m, at, n) {
    let out = [];
    let i = 0;
    while i < n { out.push(m.read(0, at + i)); i += 1; }
    out
}

// An `outputs` or `before` spec's offset into the argument, when it has
// one. A routine that writes deep inside a big record - $28608
// accumulates at slot+$BC - would otherwise have to be witnessed by
// reading the whole 192 bytes up to it, which drags in whatever else
// the record holds and reports unrelated churn as a difference.
// A WITNESS THAT IS A POINTER INTO CARRIED DATA cannot be compared as a
// number. Once a ROM table becomes a C array the two legs hold
// addresses of two different objects with the same contents: $15A12's
// record held $2276E against our $40FA4 and every other byte of the
// comparison agreed, and $15D10's whole output is such a cursor, so
// narrowing the row would have left it comparing nothing.
//
// A row lists the carried objects its witnesses can point into, by cell
// name, and marks each such spec. ab_sub turns the value into
// "<cell>+<offset>" on both legs, so a cursor on the same node of the
// same object matches and one on a different node does not. The control
// base comes from the map and ours from the ELF, which is also what
// makes a missing symbol loud rather than a silent mismatch.
fn rebase_spans(m, r) {
    let spans = [];
    if r.rebase == () { return spans; }
    for nm in r.rebase {
        let ours = m.address(0, nm);
        if ours == () {
            throw "$" + r.name + ": rebase names " + nm +
                  ", which is not in build/rom3.elf";
        }
        let base = mm::at()[nm];
        let len = mm::len()[nm];
        if base == () || len == () {
            throw "$" + r.name + ": rebase names " + nm +
                  ", which the map does not hold";
        }
        spans.push([nm, base, ours, len]);
    }
    spans
}

// A spec opts in with a trailing "rebase": [arg, 4, off, "rebase"] for
// `before` and `outputs`, [addr, 4, "rebase"] for `inputs` and `after`.
fn spec_rebases(spec) {
    spec.len() > 0 && spec[spec.len() - 1] == "rebase"
}

fn rebase_val(spans, v) {
    for s in spans {
        if v >= s[1] && v < s[1] + s[3] { return s[0] + "+" + (v - s[1]); }
        if v >= s[2] && v < s[2] + s[3] { return s[0] + "+" + (v - s[2]); }
    }
    // NOT IN ANY SPAN IS STILL A DIFFERENCE, and reported as the raw
    // value: a witness the row expected to be a cursor and is not is
    // exactly what a reader should see.
    v.to_hex()
}

fn spec_off(spec) {
    if spec.len() > 2 { spec[2] } else { 0 }
}

// `shim` is the symbol to watch, or () to watch the ROM's own entry.
// Resolving it needs the machine, so it happens here rather than in the
// table: the ELF is loaded onto the substituted run and the address
// comes out of it.
fn record(set, r, shim, elf, calls, warmup, label, spans) {
    let m = open_lenient("marblemadness", set);
    // DRIVEN BY A RECORDED GAME, not by attract. Both sides replay the
    // same movie, so the inputs are identical and a difference is still
    // attributable to the one routine; what changes is HOW MUCH of the
    // game the comparison can reach. 152 of 216 ported entries fire in
    // attract and 170 under the movie, and everything behind a coin was
    // unreachable before.
    //
    // LENIENT ON THE ROM SET, and it has to be: the movie was recorded
    // against the stock set, our two sets each differ from it (ours by
    // the ROM3 chips in the empty sockets, the substituted one by the
    // patched entries as well), and an A/B needs the SAME movie on both
    // or it compares two different games. A strict check can therefore
    // never serve this, whichever set the movie was taken on.
    //
    // Throws rather than falling back to attract: a movie that silently
    // failed to load would quietly shrink the comparison back to where
    // it was, and every row would still pass.
    //
    // OPT-IN, AND NOT THE DEFAULT, which is the surprise here. Driving
    // every row from the movie broke $1ABD4 at 38 of 60 with both ports
    // correct: the ARGUMENTS differed, the control asking for
    // $FFFFF01C where ours asked $3F9C, the table bounds identical and
    // each answer right for the key it was given. Replay is open-loop.
    // Our substituted routines cost different cycles, that shifts when
    // things happen, and a played game with a marble in motion
    // amplifies the shift into different decisions, where attract -
    // being a scripted demo that reads no control - absorbs it.
    //
    // WHAT DECIDES IT IS WHETHER THE SESSION AMPLIFIES DRIFT, not
    // whether it is a recording, and that was learnt the hard way. A
    // row against the high-score movie failed one-sidedly - the control
    // reaching $1216A 60 times and the substituted run never - and the
    // same movie pointed at $1B5A6, 939 frames in, disagreed on its
    // first paired call with the control passing $FFFEA748 and ours
    // $FFFE598B. From that it looked as though no movie could ever
    // drive a row.
    //
    // IT CAN, IF THE SESSION IS A MENU. The diagnostic screens read
    // their controls but their state machine is a cursor, not physics,
    // so nothing amplifies the drift and the two builds stay in step -
    // $28468 agrees on all 60 calls under diag_movie(). A played game
    // with a marble in motion is the case that cannot work, and
    // "recorded" is not the distinction. So: `movie: true` for the
    // game recording, `movie: "diag"` for the menu one, and expect to
    // pair a game row by state if one is ever made to work at all.
    if r.movie == "diag" {
        m.load_movie_lenient(diag_movie());
    } else if r.movie == true {
        m.load_movie_lenient(movie());
    }
    let at = r.control;
    if shim != () {
        m.load_elf(elf);
        let a = ();
        try { a = m.address(0, shim); } catch { a = (); }
        if a == () {
            // Still a hard error HERE: by this point the caller has
            // established the shim is in the image, so a lookup failing
            // now means something is wrong rather than absent. The
            // not-substituted case is handled before either run.
            throw "no symbol " + shim + " in " + elf +
                  " - is the shim named rom3_" + r.name.to_lower() + "?";
        }
        at = a;
    }
    print(label + " $" + at.to_hex());
    m.run_frames(warmup);
    let out = [];
    while out.len() < calls {
        let ok = true;
        try { m.run_until(0, [at], 60); } catch { ok = false; }
        if !ok || m.regs(0)["PC"] != at { break; }
        let sp = m.regs(0)["A7"];
        let ret = rd(m, sp, 4);
        let args = [];
        let k = 0;
        while k < r.nargs { args.push(rd(m, sp + 4 + k * 4, 4)); k += 1; }
        let reads = [];
        for spec in r.inputs {
            // AN INPUT CAN BE A CURSOR TOO, and $13EE6 reads
            // sis_drawn_frame as one. Same opt-in as `before` and
            // `after`; without it the row compared Atari's $16658
            // against our own copy and called 60 of 60 calls different.
            if spec_rebases(spec) {
                reads.push(rebase_val(spans, rd(m, spec[0], spec[1])));
            } else {
                reads.push(rd(m, spec[0], spec[1]));
            }
        }
        // `before` is `outputs` read on the way IN: a region at one of
        // the arguments, in the state the routine found it. A routine
        // that MUTATES a record it is handed cannot be compared without
        // it - $28C38 counts down in place, so its answer depends on
        // the phase it was handed, and two runs that crossed the
        // enabling frame at different cycles sit one tick apart for the
        // rest of the run. Comparing those by index reports 23 of 60
        // differing when the port is right; pairing on `before` lines
        // the phases up instead. It joins `reads`, so it is part of the
        // state signature rather than a separate field to compare.
        if r.before != () {
            for spec in r.before {
                let at = args[spec[0]] + spec_off(spec);
                if spec_rebases(spec) {
                    reads.push(rebase_val(spans, rd(m, at, spec[1])));
                } else {
                    for b in rdbytes(m, at, spec[1]) { reads.push(b); }
                }
            }
        }
        step_off(m, at);
        let back = true;
        // SIXTY FRAMES UNLESS THE ROW SAYS OTHERWISE, and $16EC6 is why
        // the knob exists: that call spans about sixty frames on its own,
        // so the default window ends within a frame or two of the return
        // and which side of it a leg lands on is decided by cost. Both
        // legs used to time out, both recorded an EMPTY `wrote`, and the
        // row passed by comparing nothing - writing a wrong sis_camtotal
        // at the top of sis_level_enter left it green. Substituting
        // $1AD54 made our leg fast enough to return, which is what
        // finally reported it.
        let retwin = if r.retframes == () { 60 } else { r.retframes };
        try { m.run_until(0, [ret], retwin); } catch { back = false; }
        // AFTER the return, so a region the routine writes is read in
        // the state the caller will see it, not mid-write.
        let wrote = [];
        if back {
            for spec in r.outputs {
                let at = args[spec[0]] + spec_off(spec);
                if spec_rebases(spec) {
                    wrote.push(rebase_val(spans, rd(m, at, spec[1])));
                } else {
                    for b in rdbytes(m, at, spec[1]) { wrote.push(b); }
                }
            }
            // Fixed addresses, for a routine whose effect is not at an
            // address it was handed.
            for spec in r.after {
                if spec_rebases(spec) {
                    wrote.push(rebase_val(spans, rd(m, spec[0], spec[1])));
                } else {
                    wrote.push(rd(m, spec[0], spec[1]));
                }
            }
        }
        // THE ARGUMENTS COMPARED, which is not always the arguments
        // PASSED. A routine handed a pointer to its CALLER's stack
        // frame cannot match once that caller is ported: Atari's
        // $18E6C opens `link.w A6,-0xe` and a C frame has its own
        // size, so the box address differs by a fixed amount while
        // every byte in it agrees. `stackargs` names those indices
        // and they are masked out of the signature - the same
        // reasoning `answer: false` already uses for a void
        // routine's D0, and narrower, since it names the argument.
        //
        // IT IS NOT A WAY TO SILENCE A DIFFERENCE. The value is
        // still PRINTED on a failure, and a masked argument should
        // be paired with a `before` or `outputs` spec reading the
        // region it points at, which compares the bytes instead of
        // the pointer - a stronger check than the one it replaces.
        let cmpargs = args;
        if r.stackargs != () {
            for ix in r.stackargs { cmpargs[ix] = -1; }
        }
        out.push(#{
            "args": args,
            "cmpargs": cmpargs,
            "reads": reads,
            "wrote": wrote,
            "d0": if back && r.answer { m.regs(0)["D0"] } else { -1 },
            "returned": back
        });
    }
    print("    " + out.len() + " calls, frame " + m.frame_count());
    // A CALL THAT DID NOT RETURN RECORDED NO WINDOW, and a row that names
    // windows then compares an empty list against an empty list. That is
    // how $16EC6 passed for as long as both legs timed out. Fail here
    // instead, naming the knob: a row whose call is genuinely longer than
    // its window says so with `retframes`, and one whose call hangs is a
    // broken measurement either way.
    if r.outputs.len() > 0 || r.after.len() > 0 {
        for x in out {
            if !x.returned {
                throw "$" + r.name + ": a call did not return within " +
                      (if r.retframes == () { 60 } else { r.retframes }) +
                      " frames, so its window is empty and the row would " +
                      "compare nothing - widen it with `retframes`";
            }
        }
    }
    out
}

fn same(a, b) {
    if a.len() != b.len() { return false; }
    let i = 0;
    while i < a.len() { if a[i] != b[i] { return false; } i += 1; }
    true
}

let total = 0;
let checked = [];

for r in ROUTINES {
    if ONLY != "" && r.name.to_upper() != ONLY.to_upper() { continue; }
    // The control runs the GENUINE routine, so it is watched at the
    // ROM's own address; only the substituted set has a shim.
    //
    // WHICH SYMBOL TO WATCH on the substituted side is normally that
    // shim, because the shim IS the entry the patched ROM reaches.
    //
    // NOT ONCE ITS CALLER IS SUBSTITUTED TOO. $1ABD4's only call site
    // is at $1ABBE, inside $1AA38; substitute $1AA38 and the ROM's copy
    // of it never runs, so that patched site never executes and
    // rom3_1abd4 is entered zero times - while sis_1abd4 runs 22 times
    // per call, from inside our own $1AA38. The routine is more
    // exercised than before and less visible, which is a property of
    // climbing the call graph rather than a fault. `watch` names the
    // port symbol to break on when that has happened.
    // RETIRED ROWS. Pairing by call index assumes the nth call on one
    // machine is the nth on the other, and that holds only while a
    // routine's entry state is stable across the frame our cycle cost
    // shifts the substituted run by. For a routine fed by a CONTINUOUS
    // quantity - $160F6 takes the ground height, a ramp falling $8000
    // a frame - it never holds: the control's call N carries the value
    // of our call N-1, so every call differs with nothing wrong, and
    // the cells such a routine writes are that same trajectory one
    // step along. `pairing: "state"` does not help, because it matches
    // on the reads too and the reads are the drifting state.
    //
    // THE DRIFT ONLY GROWS as more routines are substituted, so this
    // list is expected to grow with it. A retired row is still
    // MEASURED by ab_cycles, which compares cost and not state and so
    // does not care when the two machines are; what it loses is the
    // correctness oracle, and the host differential is what carries
    // that routine instead. Retiring is not silencing: the reason
    // belongs in the row, and `make check-sub` prints the name.
    //
    // DRIFT IS NOT THE ONLY CAUSE, though it was every row's until
    // $11AD8. That routine's two machines agree; what it has not got
    // is an address to watch, the table it fills being reached through
    // a pointer in RAM. A row that names no window the routine writes
    // passes with the port's body deleted, so it is retired here
    // rather than left to report green.
    if r.abtest == false {
        print("  $" + r.name + " retired: not ab-testable, see the row");
        checked.push("$" + r.name);
        continue;
    }
    // A DIFFERENT DEATH, and worth telling apart from the one above: a
    // retired row is a routine whose two machines are at different
    // TIMES, and ab_cycles still costs it. An unreachable row is one
    // NOTHING ENTERS - its only caller was substituted, so the ROM
    // never reaches the shim, and if our port is inlined into that
    // caller the symbol is not entered either. Neither gate can see it,
    // so both skip it and say so.
    if r.unreachable == true {
        print("  $" + r.name + " unreachable: neither the shim nor the " +
              "port symbol is entered once its caller is substituted");
        checked.push("$" + r.name);
        continue;
    }
    let shim = if r.watch == () { "rom3_" + r.name.to_lower() } else { r.watch };
    let warm = if r.warmup == () { WARMUP } else { r.warmup };

    // A ROUTINE THAT IS NOT SUBSTITUTED IS SKIPPED, NOT FAILED, and the
    // check is here rather than inside record() so neither run is spent
    // on it. Most of this table's rows name routines that moved to
    // old-ports/: their shims left the image with them and come back one
    // at a time as each is rewritten. Failing on the first absent shim
    // would make this gate unusable for the whole rewrite, and deleting
    // the rows would throw away measured warmups and witnesses that are
    // the expensive part and are still true.
    //
    // IT PRINTS RATHER THAN PASSING QUIETLY, because "did not run" and
    // "agreed" must not read the same. The Makefile's summary fails on
    // any named routine that reported nothing, so a row that stops being
    // substituted without coming out of the table is still caught.
    let strbase = ();
    let lvlpairs = ();
    let spans = [];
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
        if r.scriptptr != () { strbase = script_base(probe); }
        if r.levelptr != () { lvlpairs = level_pairs(probe); }
        // BOTH LEGS SHARE ONE TABLE, built here because this is where
        // the ELF is open: the control leg runs Atari's image and still
        // needs OUR base to recognize a cursor into a carried array.
        spans = rebase_spans(probe, r);
    }
    let a = record(CONTROL_SET, r, (), ROM3_ELF, CALLS, warm,
                   "  $" + r.name + " control    ", spans);
    let b = record(SUB_SET, r, shim, ROM3_ELF, CALLS, warm,
                   "  $" + r.name + " substituted", spans);

    if a.len() == 0 {
        throw "the control never reached $" + r.control.to_hex() +
              " - is build/romset-stock built?";
    }
    if b.len() == 0 {
        throw "the substituted set never reached " + shim +
              " - is the call site patched and rom3.bin in the sockets?";
    }

    // PAIRING THE TWO RUNS. By call index, which is right for almost
    // every routine: the nth call on one machine is the nth on the
    // other, and a differing argument at the same index is exactly the
    // divergence worth catching.
    //
    // IT IS WRONG FOR A ROUTINE FED BY ANOTHER SUBSTITUTED ONE. Two
    // runs at the same FRAME are not at the same CYCLE - our $26B66
    // costs 2.23x the ROM's - so a consumer whose input is a cell the
    // producer fills asynchronously sees pushes land on a different
    // side of its own calls. $26B88 failed 7 of 60 that way with the
    // port UNMODIFIED, disagreeing about what was on the stack before
    // the call rather than about what it did with it.
    //
    // So "pairing": "state" matches each control call to the first
    // unconsumed substituted call with the SAME arguments and the same
    // reads, and compares the effects of those. It is weaker on
    // purpose - it cannot see a reordering - and it still catches a
    // wrong answer, because a matched pair had identical input by
    // construction. A routine only gets it by asking.
    // Our stream's pointers, mapped onto Atari's before the compare.
    // INDEXED AND NOT `for y in b`, which hands out a COPY of each
    // element: assigning through it leaves the list untouched and the
    // comparison below still sees our addresses.
    if strbase != () {
        let i = 0;
        while i < b.len() {
            b[i].wrote = script_xlate(b[i].wrote, strbase);
            b[i].reads = script_xlate(b[i].reads, strbase);
            i += 1;
        }
    }
    if lvlpairs != () {
        let i = 0;
        while i < b.len() {
            b[i].wrote = level_xlate(b[i].wrote, lvlpairs);
            b[i].reads = level_xlate(b[i].reads, lvlpairs);
            i += 1;
        }
    }
    let pairs = [];
    let unmatched = 0;
    if r.pairing == "state" {
        let used = [];
        for y in b { used.push(false); }
        for x in a {
            let j = -1;
            let k = 0;
            while k < b.len() {
                if !used[k] && same(x.cmpargs, b[k].cmpargs) &&
                   same(x.reads, b[k].reads) { j = k; break; }
                k += 1;
            }
            if j < 0 { unmatched += 1; }
            else { used[j] = true; pairs.push([x, b[j]]); }
        }
    } else {
        let n = if a.len() < b.len() { a.len() } else { b.len() };
        let i = 0;
        while i < n { pairs.push([a[i], b[i]]); i += 1; }
    }
    let n = pairs.len();
    let bad = 0;
    let i = 0;
    while i < n {
        let x = pairs[i][0];
        let y = pairs[i][1];
        if !same(x.cmpargs, y.cmpargs) || !same(x.reads, y.reads) ||
           !same(x.wrote, y.wrote) || x.d0 != y.d0 ||
           x.returned != y.returned {
            bad += 1;
            if bad <= 8 {
                print("$" + r.name + " call " + i + " DIFFERS");
                print("   control    args=" + hexlist(x.args) + " reads=" +
                      hexlist(x.reads) + " d0=$" + x.d0.to_hex() +
                      " wrote=" + x.wrote.len() + "B" +
                      (if x.returned { "" } else { " NO-RETURN" }));
                print("   substituted args=" + hexlist(y.args) + " reads=" +
                      hexlist(y.reads) + " d0=$" + y.d0.to_hex() +
                      " wrote=" + y.wrote.len() + "B" +
                      (if y.returned { "" } else { " NO-RETURN" }));
                if !same(x.wrote, y.wrote) {
                    print("   the written region differs: control " +
                          hexlist(x.wrote) + " against " + hexlist(y.wrote));
                }
            }
        }
        i += 1;
    }
    if bad != 0 {
        throw "$" + r.name + ": " + bad + " of " + n + " calls differ";
    }
    // STATE PAIRING CAN PASS BY MATCHING NOTHING, which is the vacuous
    // case in its own idiom: if only two calls out of sixty found a
    // partner, "both agreed" says almost nothing. Half the control's
    // calls, and at least eight, or the comparison did not happen.
    if r.pairing == "state" {
        print("  $" + r.name + " paired " + n + " of " + a.len() +
              " control calls by state, " + unmatched + " unmatched");
        if n < 8 || n * 2 < a.len() {
            throw "$" + r.name + ": only " + n + " of " + a.len() +
                  " calls could be paired by state - too few to mean anything";
        }
    }
    print("  $" + r.name + " ok: " + n + " calls agree");
    if a.len() != b.len() {
        print("  note: the two runs recorded " + a.len() + " and " +
              b.len() + " calls; only the shorter run was compared");
    }
    total += n;
    checked.push("$" + r.name);
}

print("ab_sub ok: " + checked.len() + " routines (" + checked +
      "), " + total + " calls, agreeing on arguments, reads, writes " +
      "and answer");
