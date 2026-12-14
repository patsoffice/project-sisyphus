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

// The ROM's own entry, and our shim's. Both take the same arguments
// on the stack and answer in D0 - the m68k C convention IS the ROM's
// convention, which is why no assembly shim was needed.
const CONTROL_AT = 0x1ABD4;
const SUB_AT = 0x30002;
const CONTROL_SET = "build/romset-stock";
const SUB_SET = "build/romset-mod";
// Stack arguments, as longs after the return address.
const NARGS = 1;
// Cells the routine reads from memory rather than off the stack.
const INPUTS = [[0x40065A, 4], [0x40065E, 4]];
const CALLS = 60;
const WARMUP = 300;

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

fn record(set, at, nargs, inputs, calls, warmup, label) {
    let m = open_lenient("marblemadness", set);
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
        while k < nargs { args.push(rd(m, sp + 4 + k * 4, 4)); k += 1; }
        let reads = [];
        for spec in inputs { reads.push(rd(m, spec[0], spec[1])); }
        step_off(m, at);
        let back = true;
        try { m.run_until(0, [ret], 60); } catch { back = false; }
        out.push(#{
            "args": args,
            "reads": reads,
            "d0": if back { m.regs(0)["D0"] } else { -1 },
            "returned": back
        });
    }
    print(label + ": " + out.len() + " calls, frame " + m.frame_count());
    out
}

fn same(a, b) {
    if a.len() != b.len() { return false; }
    let i = 0;
    while i < a.len() { if a[i] != b[i] { return false; } i += 1; }
    true
}

let a = record(CONTROL_SET, CONTROL_AT, NARGS, INPUTS, CALLS, WARMUP,
               "control    ");
let b = record(SUB_SET, SUB_AT, NARGS, INPUTS, CALLS, WARMUP,
               "substituted");

if a.len() == 0 {
    throw "the control never reached $" + CONTROL_AT.to_hex() +
          " - is build/romset-stock built?";
}
if b.len() == 0 {
    throw "the substituted set never reached $" + SUB_AT.to_hex() +
          " - is the call site patched and rom3.bin in the sockets?";
}

let n = if a.len() < b.len() { a.len() } else { b.len() };
let bad = 0;
let i = 0;
while i < n {
    let x = a[i];
    let y = b[i];
    if !same(x.args, y.args) || !same(x.reads, y.reads) || x.d0 != y.d0 ||
       x.returned != y.returned {
        bad += 1;
        if bad <= 8 {
            print("call " + i + " DIFFERS");
            print("   control    args=" + hexlist(x.args) + " reads=" +
                  hexlist(x.reads) + " d0=$" + x.d0.to_hex() +
                  (if x.returned { "" } else { " NO-RETURN" }));
            print("   substituted args=" + hexlist(y.args) + " reads=" +
                  hexlist(y.reads) + " d0=$" + y.d0.to_hex() +
                  (if y.returned { "" } else { " NO-RETURN" }));
        }
    }
    i += 1;
}
if bad == 0 {
    print("ab_sub ok: " + n + " calls agree on arguments, reads and answer");
    if a.len() != b.len() {
        print("note: the two runs recorded " + a.len() + " and " + b.len() +
              " calls; only the shorter run was compared");
    }
} else {
    throw "" + bad + " of " + n + " calls differ";
}
