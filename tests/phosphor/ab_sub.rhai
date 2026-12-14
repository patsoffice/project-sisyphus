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
