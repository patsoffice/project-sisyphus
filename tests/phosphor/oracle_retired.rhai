// oracle_retired.rhai - the snapshot-call oracle over the routines
// ab_sub had to retire.
//
//   phosphor-script run tests/phosphor/oracle_retired.rhai \
//     --machine marblemadness <roms>
//
// Six rows carry `abtest: false` because ab_sub pairs two machines by
// call index, our cycles put their timelines apart, and the entry state
// a physics routine is handed is itself a moving quantity. Each kept a
// host differential and lost its BOARD oracle. This asks the question
// retirement gave up on, by REMOVING the drift instead of tolerating
// it.
//
// BOTH ROUTINES LIVE IN ONE MACHINE, which is what makes that possible.
// build/romset-stock carries the ROM3 chips in the empty sockets with
// NO call site patched, so Atari's entry and our port are both
// addressable and neither has displaced the other. Each probe snapshots
// at the ROM's own call, runs Atari's routine, rewinds to that same
// snapshot, plants a call to ours, and compares. The two runs see
// byte-identical input BY CONSTRUCTION rather than by happening to be
// at the same frame, so there is no drift left to retire for.
//
// THE COMPARISON IS THE WRITE TRACE, not a before-and-after diff, and
// that is deliberate twice over. A diff cannot see a write that stores
// the value already present, and $160F6's dominant behaviour is
// IDEMPOTENT CLEARS - the design doc records 24 consecutive calls
// reporting "nothing changed" while a watch saw the writes. The trace
// sees them, and comparing the two runs' write SETS is a witness and a
// comparison in one.
//
// WHY NOT compare(): it is bound and it works, but it requires the
// chunk map and every snapshot to be the same byte length, and
// Pokey.resampler's length VARIES WITH CYCLES CONSUMED - 426 bytes at
// the call and 422 after the routine, measured. The two sides of this
// loop consume different cycles BY DEFINITION, so the check can never
// pass, and capture_audio() does not drain it.
// project-sisyphus-ase1 has it.
//
// TEETH, VERIFIED RATHER THAN ASSUMED, and re-verified after the
// comparison changed: $13ADE's reseed constant moved from $30 to $31
// reports six bytes differing on the one probe that takes that arm -
// `$40006f: rom=47 our=48` and five downstream cells each off by one,
// because the count feeds the sine-table angle. Earlier, with $160F6's
// `support_state = 0` changed to 3, 12 of 12 probes disagreed.
// Three earlier breaks came back GREEN and each was a lesson: two sat on
// arms attract never takes, and the third looked green only because
// `make build/rom3.elf` had rebuilt the ELF while the machine still ran
// the OLD chips. THE ROM SET IS WHAT EXECUTES - rebuild
// build/romset-stock/marble.zip, not just the ELF.

const SET = "build/romset-stock";
const ELF = "build/rom3.elf";

// A scratch stack for the planted call. The sentinel is a ROM address
// the routine cannot reach by itself, which is what makes "stopped at
// the sentinel" mean "returned".
const CALL_SP = 0x401C00;
const SENTINEL = 0x3FFFFE;

// WRITES AT OR ABOVE THIS ARE EACH RUN'S OWN STACK FRAME and are not
// comparable: Atari's call sits near $401BD0 and the planted one at
// $401C00 by construction, so the frames cannot coincide and their
// spills are not an effect of the routine. Everything the routines are
// FOR - the slot records from $400018, the drive array at $400A9C, the
// display block - is below.
const STACK_FLOOR = 0x401B00;

// THE VBLANK HANDLER'S OWN WRITES ARE NOT THE ROUTINE'S. $10116 bumps
// $400016 and $400014 on every interrupt, and a window that crosses one
// picks them up on the ROM side while the planted call - which runs with
// interrupts masked - does not. Filtering by the WRITING PC rather than
// by address is what keeps a real write to those cells visible.
const IRQ_LO = 0x10116;
const IRQ_HI = 0x10146;

// THE WARMUPS ARE MEASURED, NOT INHERITED. A row's ab_sub warmup only
// had to reach the routine; this has to reach a call that DOES
// something, which is a different and stricter question. Each `from`
// below is where a scan found calls writing below the stack floor, and
// `density` records what that scan saw - a routine firing constantly
// while writing nothing is a vacuous window a comparison cannot tell
// from agreement.
let rows = [
    #{
        // The settle state and support mask. In attract it only ever
        // takes the UNSUPPORTED path: the mask at +$37 is written in
        // NONE of the 316 calls between frames 690 and 1450, and the
        // `state = 2` arm behind the $60000 ground test never fires.
        // So each probe compares three writes and the mask arithmetic
        // stays diff_160f6's job. Warming to the row's own 555 is worse
        // than useless - every call from 556 to about 698 is handed
        // ground $0 and writes nothing but its 20 stack bytes.
        "name": "160F6", "at": 0x160F6, "port": "sis_support",
        "nargs": 2, "from": 690, "probes": 60,
        "density": "316 of 318 calls write from frame 700",
    },
    #{
        // The display-list sort's per-record publish. The densest of
        // the six: six cells in the drive array at $400A9C on every
        // call, 300 of 300 scanned.
        "name": "18DCA", "at": 0x18DCA, "port": "sis_18dca",
        "nargs": 0, "from": 1330, "probes": 60,
        "density": "300 of 300 calls write from frame 1341",
    },
    #{
        // Twenty-six cells across the player record and its windrose
        // on every call, 48 of 48 scanned. Sparse in TIME - the calls
        // are eight frames apart - which is why the probe count is
        // modest.
        "name": "13ADE", "at": 0x13ADE, "port": "sis_13ade",
        "nargs": 1, "from": 600, "probes": 60,
        "density": "48 of 48 calls write from frame 604",
    },
    #{
        // The velocity fold through the support flags. SPARSE: only 7
        // of 300 scanned calls write, because the fold is a no-op
        // unless the slot is actually supported, so the probe count is
        // what the window can supply rather than what would be nice.
        "name": "1B5C2", "at": 0x1B5C2, "port": "sis_bounce",
        "nargs": 1, "from": 555, "probes": 60,
        "density": "7 of 300 calls write from frame 562",
    },
];

// NOT HERE, AND THE REASONS ARE DIFFERENT. $1A80A is the sort COMPARE:
// its effect is its RETURN VALUE and it writes nothing of its own, so a
// write-trace oracle is the wrong instrument - 2 of 300 scanned calls
// recorded writes and both were the VBLANK handler's, picked up because
// the window crossed an interrupt. It needs the answer compared, not
// the writes. $14C46 is called 22 times between frames 300 and 1628 and
// writes below the stack in NONE of them, so no window has been found
// where it does anything. Both are filed.

fn rd(m, at, width) {
    let v = 0;
    let i = 0;
    while i < width { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

fn belong(v) {
    [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]
}

// WHAT THE ROUTINE LEFT BEHIND, not the sequence it took to get there.
// Every comparable write is folded BYTE BY BYTE in order, so the result
// is the final value of each byte the window touched.
//
// COMPARING THE SEQUENCE INSTEAD WAS THE FIRST VERSION AND IT WAS
// WRONG, which $13ADE caught on the first run. Its head reseeds +$57 to
// $30 when it holds $64, and then decrements: the ROM writes 48 and
// then 47, two stores. GCC knows the value and drops the dead first
// store, so our port writes 47 once. The final state is identical and
// nothing can observe the difference - the intermediate value is live
// for a few cycles inside a routine that holds no lock. A sequence
// comparison reports that as a divergence; a final-state comparison
// reports what correctness actually requires.
//
// The PC is not part of the key either - the two routines are different
// code at different addresses - and is used only to drop the interrupt
// handler's own writes.
fn final_state(outcome) {
    let st = #{};
    for w in outcome.writes() {
        if w.addr < global::STACK_FLOOR &&
           !(w.pc >= global::IRQ_LO && w.pc < global::IRQ_HI) {
            // Big-endian, most significant byte first, which is how the
            // 68000 lays a word or a long down.
            let i = 0;
            while i < w.width {
                let shift = (w.width - 1 - i) * 8;
                let byte = (w.value >> shift) & 0xFF;
                st["$" + (w.addr + i).to_hex()] = byte;
                i += 1;
            }
        }
    }
    st
}

// The number of comparable writes, kept apart from the state so a probe
// that wrote nothing cannot pass as agreement.
fn witness(outcome) {
    let n = 0;
    for w in outcome.writes() {
        if w.addr < global::STACK_FLOOR &&
           !(w.pc >= global::IRQ_LO && w.pc < global::IRQ_HI) { n += 1; }
    }
    n
}

// Rendered for a finding: every byte the two runs disagree on.
fn diff_state(a, b) {
    let out = [];
    for k in a.keys() {
        if !b.contains(k) { out.push(k + ": rom=" + a[k] + " our=-"); }
        else if a[k] != b[k] { out.push(k + ": rom=" + a[k] + " our=" + b[k]); }
    }
    for k in b.keys() {
        if !a.contains(k) { out.push(k + ": rom=- our=" + b[k]); }
    }
    out.sort();
    out
}

fn joined(xs) {
    let s = "";
    for x in xs { s += x + " "; }
    s
}

let fails = [];
let summary = [];

for r in rows {
    let m = open_lenient("marblemadness", SET);
    m.load_elf(ELF);
    // THE WITNESS IS BUILT ON THE TRACE, so this is not optional:
    // without it every outcome reports write_count 0 and each probe
    // looks agreed while establishing nothing.
    m.trace(true);
    m.detect_hangs();

    let port = m.address(0, r.port);
    m.run_frames(r.from);

    let probes = 0;
    let agreed = 0;
    let silent = 0;
    let scanned = 0;

    // THE SCAN CAP IS WHAT A SPARSE ROUTINE NEEDS. A probe costs about
    // 62ms measured, so the count is never time-bound - it is bound by
    // how many calls the window supplies that DO something. $1B5C2
    // writes on 7 calls in 300, so it needs to look at many to collect
    // a few, while $18DCA writes on every one.
    while probes < r.probes && scanned < 2000 {
        scanned += 1;
        let ok = true;
        try { m.run_until(0, [r.at], 300); } catch { ok = false; }
        if !ok || m.pc(0) != r.at { break; }

        let sp = m.regs(0)["A7"];
        let ret = rd(m, sp, 4);
        let args = [];
        let k = 0;
        while k < r.nargs { args.push(rd(m, sp + 4 + k * 4, 4)); k += 1; }

        let base = m.snapshot();

        // ATARI'S RUN. run_until_observed brackets the trace itself;
        // bracketing by hand is what inflates a witness.
        let w = m.run_until_observed(0, [ret], 300);
        let rom_fx = final_state(w);
        let rom_n = witness(w);

        if rom_n == 0 {
            // A call that did nothing is not a probe. Rewind, let the
            // ROM's own run stand, and look for the next one.
            m.restore(base);
            try { m.run_until(0, [ret], 300); } catch { }
            if m.pc(0) == r.at { m.step(); }
            silent += 1;
            continue;
        }

        // OUR RUN, FROM THE SAME BYTES. The arguments are rebuilt onto
        // the scratch stack rather than reused in place, so what our
        // routine reads is the ROM's own longs.
        m.restore(base);
        let bytes = [];
        for a in args { bytes += belong(a); }
        if bytes.len() > 0 { m.write_bytes(0, CALL_SP + 4, bytes); }
        let c = m.plant_call(#{
            "entry": port,
            "stack": CALL_SP,
            "sentinel": SENTINEL,
            "max_frames": 300,
        });
        let our_fx = final_state(c);

        probes += 1;
        let d = diff_state(rom_fx, our_fx);
        if d.len() != 0 {
            fails.push(r.name + " probe " + probes + " args " + args +
                       ", " + d.len() + " bytes differ\n      " + joined(d));
        } else {
            agreed += 1;
        }

        // PUT ATARI'S RESULT BACK so the timeline stays genuine: rewind
        // and let the ROM's own routine run, discarding the planted
        // call's state. A planted call's writes must not be what the
        // next probe reads.
        m.restore(base);
        try { m.run_until(0, [ret], 300); } catch { }
        if m.pc(0) == r.at { m.step(); }
    }

    summary.push(r.name + ": " + agreed + "/" + probes + " agreed" +
                 (if silent > 0 { ", " + silent + " calls wrote nothing" }
                  else { "" }));
    if probes == 0 {
        fails.push(r.name + ": no probe ran - the window at frame " +
                   r.from + " supplied no call that writes (" +
                   r.density + ")");
    }
}

for s in summary { print("  " + s); }
print("retired-row oracle: " + rows.len() + " routines, " +
      fails.len() + " findings");
for f in fails { print("  " + f); }
if fails.len() != 0 {
    throw "retired-row oracle: " + fails.len() + " findings";
}
