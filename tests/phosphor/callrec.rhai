// callrec.rhai - what one routine was given and what it did, per call.
//
//   phosphor-script run tests/phosphor/callrec.rhai \
//     --machine marblemadness <roms>
//
// THE POINT. Every comparison in this tree so far asks "do the two
// machines agree", and each one needs an oracle built by hand -
// canonicalised PCs, aligned events, matched frames - which is where
// three separate conclusions died. This records one routine's
// behaviour instead: for each call, what it was handed and what came
// back. Two such records diff by CALL INDEX, so cycle drift between
// the runs cannot lie to you, and the first mismatch arrives with the
// inputs that caused it rather than an address to go hunting from.
//
// It is the recording half of the ROM3 substitution plan: run it
// against the stock ROM, run it again with a routine redirected into
// the expansion window, and compare. Run on its own against the stock
// ROM it is still useful, because it answers "what does this routine
// actually see" - the question a day of grid archaeology could not.
//
// WHAT A RECORD HOLDS. Stack arguments at entry, cells the routine
// reads out of memory rather than off the stack, D0 at return, and
// optionally a checksum of a memory region before and after, for a
// routine whose work is writes rather than a return value. For a pure
// leaf the arguments and D0 are the whole of it.
//
// CONFIGURED BY EDITING, because phosphor-script takes no script
// arguments. Set TARGET to a ROM address for the real machine, or use
// OURS to name a symbol in build/game.elf instead.

// The routine. $1ABD4 finds a word in a sorted table and answers its
// index: one long argument at 4(A7), bounds read from $40065A and
// $40065E, answer in D0 - a true leaf, which is why it is first.
const TARGET = 0x1ABD4;
// Name a symbol instead, for our own build. Empty means use TARGET.
const OURS = "";
// Stack arguments to record, as longs following the return address.
const NARGS = 1;
// Cells the routine reads from memory: [address, width in bytes].
const INPUTS = [[0x40065A, 4], [0x40065E, 4]];
// A region whose change is the routine's real output, or [0, 0].
const REGION = [0, 0];
const CALLS = 40;
// Walk forward to here first; the terrain build lands around 316.
const WARMUP = 300;

// Hex, because every value in a record is an address, a key or a
// register, and a record is meant to be read and diffed by eye.
fn hexlist(xs) {
    let out = [];
    for x in xs { out.push("$" + x.to_hex()); }
    out
}

fn rd(m, at, width) {
    let v = 0;
    let i = 0;
    while i < width { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

// A cheap rolling checksum, not a hash: enough to tell two region
// states apart, and order-sensitive so a shuffle shows up.
fn digest(m, base, len) {
    let h = 0;
    let i = 0;
    while i < len {
        h = (h * 31 + m.read(0, base + i)) % 0xFFFFFFF;
        i += 1;
    }
    h
}

// Step off an entry so the next run_until cannot re-hit the same one.
fn step_off(m, pc) {
    let g = 0;
    while g < 600 {
        m.step();
        if m.regs(0)["PC"] != pc { return true; }
        g += 1;
    }
    false
}

fn record(m, at, nargs, inputs, region, calls, warmup) {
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
        let before = if region[1] > 0 { digest(m, region[0], region[1]) } else { 0 };

        // Run to the return address this call pushed. A leaf cannot
        // re-enter, so the first arrival is the right one.
        step_off(m, at);
        let back = true;
        try { m.run_until(0, [ret], 60); } catch { back = false; }
        let d0 = if back { m.regs(0)["D0"] } else { 0 };
        let after = if region[1] > 0 { digest(m, region[0], region[1]) } else { 0 };

        out.push(#{
            "args": args,
            "reads": reads,
            "d0": d0,
            "before": before,
            "after": after,
            "returned": back
        });
    }
    out
}

let m = if OURS == "" {
    open("marblemadness", "/home/pjl/ws/mame-runtime/roms")
} else {
    let t = open_lenient("marblemadness", "build/romset");
    t.load_elf("build/game.elf");
    t
};
let at = if OURS == "" { TARGET } else { m.address(0, OURS) };

let recs = record(m, at, NARGS, INPUTS, REGION, CALLS, WARMUP);
print("callrec: $" + at.to_hex() + " (" + (if OURS == "" { "stock ROM" } else { OURS }) +
      "), " + recs.len() + " calls, frame " + m.frame_count());
let i = 0;
for r in recs {
    let line = "call " + i + " args=" + hexlist(r.args) +
               " reads=" + hexlist(r.reads) + " d0=$" + r.d0.to_hex();
    if r.before != r.after { line += " region=$" + r.before.to_hex() +
                                    "->$" + r.after.to_hex(); }
    if !r.returned { line += " NO-RETURN"; }
    print(line);
    i += 1;
}
