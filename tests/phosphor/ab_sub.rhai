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
// Default warmup. PER ROUTINE, because reachability is: $1ABD4 and
// $1A9CC run throughout the attract path, while $26B66's first call is
// at frame 1321 - a single global warmup either misses it or makes the
// other two wait for nothing.
const WARMUP = 300;

// ONE ENTRY PER SUBSTITUTED ROUTINE. `control` is the ROM's own entry,
// an address of Atari's that nothing here can derive.
//
// THE SHIM'S ADDRESS IS NOT LISTED. It is a linker output - it depends
// on how many shims precede it and how big they are - so this table
// resolves `rom3_<name>` out of build/rom3.elf instead, which is the
// same ELF the build reads the redirect list from. A hardcoded $3001A
// here and in the Makefile was two copies of a number neither file
// decides, and nothing checked they agreed.
//
//   nargs    stack arguments, as longs after the return address. The
//            m68k C convention IS the ROM's convention for these, which
//            is why no assembly shim is needed: $1A9CC reads its two at
//            $4(A7) and $8(A7), exactly where a C caller puts them.
//   inputs   cells the routine reads from memory rather than off the
//            stack, as [address, width].
//   outputs  regions the routine WRITES, as [argument index, length] -
//            the base is whatever that argument holds, so [0, 54] means
//            54 bytes at the address passed as the first argument. Read
//            back after the call returns.
//   answer   whether D0 carries a result. FALSE FOR A VOID ROUTINE, and
//            not a detail: our C and the ROM leave different scratch in
//            D0 when nothing is returned, so comparing it would fail on
//            a routine that is perfectly correct.
// The map, so this file stops being the one consumer that spells its
// own addresses. An offset off a named base says what is being
// described - "+$394 into the cell block" - where $400E30 says nothing.
import "../../build/memmap" as mm;

let AT = mm::at();
let LEN = mm::len();

let ROUTINES = [
    #{
        "name": "1ABD4",
        "control": 0x1ABD4,
        "nargs": 1,
        "inputs": [[AT.sis_tsearch_bounds, 4],
                   [AT.sis_tsearch_bounds + 4, 4]],
        "outputs": [],
        "after": [],
        "answer": true
    },
    #{
        "name": "1A9CC",
        "control": 0x1A9CC,
        "nargs": 2,
        "inputs": [],
        // Five rounds of ten bytes and one of four, at `dst`.
        "outputs": [[0, 54]],
        "after": [],
        "answer": false
    },
    #{
        // The queue push. Its whole effect is in sis_dispq - the
        // cursor long it advances and the byte it leaves behind - at a
        // FIXED address rather than one it was handed, so neither
        // `inputs` (read before the call) nor `outputs` (based on an
        // argument) can see it. That is what `after` is for.
        "name": "26B66",
        "control": 0x26B66,
        "nargs": 1,
        "inputs": [[AT.sis_dispq, 4]],
        "outputs": [],
        /* the cursor long, then the four bytes it fills */
        "after": [[AT.sis_dispq, 4], [AT.sis_dispq + 4, 4]],
        // Not reached in attract: the first call is at frame 1321.
        "warmup": 1280,
        "answer": false
    },
    #{
        // The sound trigger, and the first substituted routine that is
        // NOT a leaf: on the enabled path it calls BIOS slot $23C to
        // reach the sound board, which src/rom3.c's shim performs.
        //
        // WHAT THIS DOES NOT VERIFY, tested rather than assumed: that
        // the delivery happened. Removing the BIOS call from the shim
        // and returning 1 instead STILL PASSES - the BIOS leaves 1 in
        // D0 too, so D0 is not a witness. Agreement here covers the
        // argument, the suppression read and the answer; whether a
        // sound actually plays has to be judged by playing the game or
        // by watching the sound CPU, and neither is this test.
        "name": "158AC",
        "control": 0x158AC,
        "nargs": 1,
        "inputs": [[AT.sis_snd_disable, 2]],
        "outputs": [],
        "after": [],
        "answer": true
    },
    #{
        // The colour-RAM clear: no arguments at all, so the shim is a
        // bare jmp and the whole input is a HARD cell.
        //
        // WHAT THIS CANNOT VERIFY, and it is most of what matters: the
        // EXTENT. Clearing one long short still passes, because the
        // colour RAM is ALREADY ZERO when the game calls this - a
        // clear-to-zero over zeroed memory is unobservable, whatever is
        // read back. Tested, not assumed.
        //
        // So this entry proves the routine runs, returns, and leaves
        // the region and its neighbour matching the ROM. Whether it
        // cleared 512 longs or 511 is covered by the HOST test, which
        // stages a pattern and guards both ends first. A clearing
        // routine is a weak substitution candidate for exactly this
        // reason, which is worth knowing before picking the next one.
        "name": "121A6",
        "control": 0x121A6,
        "nargs": 0,
        "inputs": [],
        "outputs": [],
        /* first long, last long, and the long just past the end */
        "after": [[AT.sis_palette, 4],
                  [AT.sis_palette + LEN.sis_palette - 4, 4],
                  [AT.sis_palette + LEN.sis_palette, 4]],
        "answer": false
    },
    #{
        // THE PAINTER, and this entry is an experiment rather than a
        // regression guard. $1AD54's port has a standing bug whose
        // investigation never had a trustworthy source of inputs;
        // substituting it hands our code the real game's own arguments,
        // level record and step table. Agreement says the port is right
        // and the bug was in the data we fed it. Disagreement says the
        // bug is in the painter, and WHERE it first appears.
        //
        // The witness is the cell block it paints into. THE ADDRESSES
        // MATTER: the block starts at $400A9C but the attract path's
        // runs land from about $400E2C to $40169C, and sampling the
        // first sixteen longs compared ZEROS TO ZEROS and passed -
        // found by dumping the block in the emulator rather than by
        // the test, which is the third vacuous window today. These are
        // longs confirmed non-zero after a real call, spread across the
        // live region, plus two just outside it to catch a run that
        // paints where the ROM does not.
        "name": "1AD54",
        "control": 0x1AD54,
        "nargs": 5,
        "inputs": [],
        "outputs": [],
        /* Offsets INTO the cell block, which is what they are: the
           live region of the attract path's runs, plus +0 and +$FF0
           just outside it to catch a run that paints where the ROM
           does not. */
        "after": [[AT.sis_cells + 0x394, 4], [AT.sis_cells + 0x440, 4],
                  [AT.sis_cells + 0x4F0, 4], [AT.sis_cells + 0x5A0, 4],
                  [AT.sis_cells + 0x700, 4], [AT.sis_cells + 0x7A0, 4],
                  [AT.sis_cells + 0x860, 4], [AT.sis_cells + 0x900, 4],
                  [AT.sis_cells + 0x9C0, 4], [AT.sis_cells + 0xA70, 4],
                  [AT.sis_cells + 0xB20, 4], [AT.sis_cells + 0xBD0, 4],
                  [AT.sis_cells, 4], [AT.sis_cells + 0xFF0, 4]],
        "answer": false
    }
];

const ROM3_ELF = "build/rom3.elf";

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

fn rdbytes(m, at, n) {
    let out = [];
    let i = 0;
    while i < n { out.push(m.read(0, at + i)); i += 1; }
    out
}

// `shim` is the symbol to watch, or () to watch the ROM's own entry.
// Resolving it needs the machine, so it happens here rather than in the
// table: the ELF is loaded onto the substituted run and the address
// comes out of it.
fn record(set, r, shim, elf, calls, warmup, label) {
    let m = open_lenient("marblemadness", set);
    let at = r.control;
    if shim != () {
        m.load_elf(elf);
        let a = ();
        try { a = m.address(0, shim); } catch { a = (); }
        if a == () {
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
        for spec in r.inputs { reads.push(rd(m, spec[0], spec[1])); }
        step_off(m, at);
        let back = true;
        try { m.run_until(0, [ret], 60); } catch { back = false; }
        // AFTER the return, so a region the routine writes is read in
        // the state the caller will see it, not mid-write.
        let wrote = [];
        if back {
            for spec in r.outputs {
                for b in rdbytes(m, args[spec[0]], spec[1]) { wrote.push(b); }
            }
            // Fixed addresses, for a routine whose effect is not at an
            // address it was handed.
            for spec in r.after { wrote.push(rd(m, spec[0], spec[1])); }
        }
        out.push(#{
            "args": args,
            "reads": reads,
            "wrote": wrote,
            "d0": if back && r.answer { m.regs(0)["D0"] } else { -1 },
            "returned": back
        });
    }
    print("    " + out.len() + " calls, frame " + m.frame_count());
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
    // The control runs the GENUINE routine, so it is watched at the
    // ROM's own address; only the substituted set has a shim.
    let shim = "rom3_" + r.name.to_lower();
    let warm = if r.warmup == () { WARMUP } else { r.warmup };
    let a = record(CONTROL_SET, r, (), ROM3_ELF, CALLS, warm,
                   "  $" + r.name + " control    ");
    let b = record(SUB_SET, r, shim, ROM3_ELF, CALLS, warm,
                   "  $" + r.name + " substituted");

    if a.len() == 0 {
        throw "the control never reached $" + r.control.to_hex() +
              " - is build/romset-stock built?";
    }
    if b.len() == 0 {
        throw "the substituted set never reached " + shim +
              " - is the call site patched and rom3.bin in the sockets?";
    }

    let n = if a.len() < b.len() { a.len() } else { b.len() };
    let bad = 0;
    let i = 0;
    while i < n {
        let x = a[i];
        let y = b[i];
        if !same(x.args, y.args) || !same(x.reads, y.reads) ||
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
