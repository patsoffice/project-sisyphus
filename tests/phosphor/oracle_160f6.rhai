// oracle_160f6.rhai - the snapshot-call oracle on a RETIRED routine.
//
//   phosphor-script run tests/phosphor/oracle_160f6.rhai \
//     --machine marblemadness <roms>
//
// $160F6 is one of the six rows ab_sub retired under drift. It still
// has a host differential, but it has had NO board-level correctness
// oracle since: ab_sub pairs two machines by call index, our cycles put
// their timelines apart, and the entry state a physics routine is
// handed is itself a moving quantity. This asks the question retirement
// gave up on, by REMOVING the drift instead of tolerating it.
//
// BOTH ROUTINES LIVE IN ONE MACHINE, which is what makes that possible.
// build/romset-stock carries the ROM3 chips in the empty sockets with
// NO call site patched, so Atari's $160F6 and our sis_support are both
// addressable and neither has displaced the other. Each probe snapshots
// at the ROM's own call, runs Atari's routine, rewinds to that same
// snapshot, plants a call to ours, and compares. The two runs see
// byte-identical input state BY CONSTRUCTION rather than by happening
// to be at the same frame, so there is no drift left to retire for.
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
// the call and 422 after the routine, measured. Two runs at different
// cycle offsets can therefore never satisfy it, and capture_audio()
// does not drain it. Filed for the phosphor side; the trace needs none
// of that.
//
// WHAT THIS COVERS, SAID PLAINLY, because "12 agreed" invites a wrong
// reading. In attract $160F6 only ever takes its UNSUPPORTED path: the
// support MASK at +$37 is written in NONE of the 316 calls between
// frames 690 and 1450, and the `state = 2` arm behind the $60000 ground
// test never fires either. So each probe compares three writes - the
// settle state at +$36 and the two halves of the long at +$08 - and
// nothing else. The mask arithmetic, the eight direction bits and the
// anchor stamp are dark here and are covered by diff_160f6's staged
// vectors instead. This oracle is the BOARD half, not a replacement.
//
// IT HAS TEETH, VERIFIED RATHER THAN ASSUMED: with `support_state = 0`
// changed to 3 the run reports 12 of 12 probes disagreeing and prints
// `rom: $40004e/1=0` against `our: $40004e/1=3`. Three earlier breaks
// came back GREEN and each was a lesson worth keeping - two sat on arms
// attract never takes, and the third looked green only because
// `make build/rom3.elf` had rebuilt the ELF while the machine still ran
// the OLD chips. THE ROM SET IS WHAT EXECUTES: rebuild
// build/romset-stock/marble.zip, not just the ELF, or a teeth test
// proves nothing.

const SET = "build/romset-stock";
const ELF = "build/rom3.elf";
const ROM_ENTRY = 0x160F6;
const PORT = "sis_support";
// NOT THE ROW'S 555, AND THAT IS THE POINT. $160F6 is reached from
// frame 556 and the ab_sub row warms to 555 because reaching it was all
// that row needed. MEASURED HERE: every call from 556 to about 698 is
// handed ground $0 and writes nothing but its own 20 stack bytes - the
// routine fires constantly and does nothing, which is exactly the
// vacuous window a comparison cannot tell from agreement. From frame
// 700 it is handed $3FE80000 and writes three cells, and 316 of the
// next 318 calls write. So the oracle warms to where the marble is
// actually resting on something.
const WARMUP = 690;
const PROBES = 12;

// A scratch stack for the planted call. The sentinel is a ROM address
// the routine cannot reach by itself, which is what makes "stopped at
// the sentinel" mean "returned".
const CALL_SP = 0x401C00;
const SENTINEL = 0x3FFFFE;

// WRITES AT OR ABOVE THIS ARE EACH RUN'S OWN STACK FRAME and are not
// comparable: Atari's call sits near $401BD0 and the planted one at
// $401C00 by construction, so the frames cannot coincide and their
// spills are not an effect of the routine. Everything the routine is
// FOR - the slot records from $400018 and the display block - is below.
const STACK_FLOOR = 0x401B00;

// Byte-assembled, the way ab_sub.rhai does it: read() takes no width.
fn rd(m, at, width) {
    let v = 0;
    let i = 0;
    while i < width { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

fn belong(v) {
    [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]
}

// One comparable write as a string, so two runs' effects can be matched
// without caring what order they happened in. The PC is deliberately
// NOT part of it: the two routines are different code at different
// addresses and are expected to differ there.
fn effects(outcome) {
    let out = [];
    for w in outcome.writes() {
        if w.addr < global::STACK_FLOOR {
            out.push("$" + w.addr.to_hex() + "/" + w.width + "=" + w.value);
        }
    }
    out.sort();
    out
}

fn joined(xs) {
    let s = "";
    for x in xs { s += x + " "; }
    s
}

let m = open_lenient("marblemadness", SET);
m.load_elf(ELF);
// THE WITNESS IS BUILT ON THE TRACE, so this is not optional: without
// it both outcomes report write_count 0 and every probe looks agreed
// while establishing nothing.
m.trace(true);
m.detect_hangs();

let port = m.address(0, PORT);
print("rom $" + ROM_ENTRY.to_hex() + "  port " + PORT + " $" + port.to_hex());

m.run_frames(WARMUP);

let probes = 0;
let agreed = 0;
let silent = 0;
let fails = [];

while probes < PROBES {
    let ok = true;
    try { m.run_until(0, [ROM_ENTRY], 60); } catch { ok = false; }
    if !ok || m.pc(0) != ROM_ENTRY { break; }

    // The frame the ROM's own call sites use: the return address at
    // (SP) and two long arguments above it.
    let sp = m.regs(0)["A7"];
    let ret = rd(m, sp, 4);
    let arg0 = rd(m, sp + 4, 4);
    let arg1 = rd(m, sp + 8, 4);

    let base = m.snapshot();

    // ATARI'S RUN. run_until_observed brackets the trace itself;
    // bracketing by hand is what inflates a witness.
    let w = m.run_until_observed(0, [ret], 60);
    let rom_fx = effects(w);

    // OUR RUN, FROM THE SAME BYTES. The arguments are rebuilt onto the
    // scratch stack rather than reused in place, so what our routine
    // reads is the ROM's own two longs.
    m.restore(base);
    m.write_bytes(0, CALL_SP + 4, belong(arg0) + belong(arg1));
    let c = m.plant_call(#{
        "entry": port,
        "stack": CALL_SP,
        "sentinel": SENTINEL,
        "max_frames": 60,
    });
    let our_fx = effects(c);

    probes += 1;
    if joined(rom_fx) != joined(our_fx) {
        fails.push("probe " + probes + " slot $" + arg0.to_hex() +
                   " ground $" + arg1.to_hex() +
                   "\n      rom: " + joined(rom_fx) +
                   "\n      our: " + joined(our_fx));
    } else if rom_fx.len() == 0 {
        // AGREED ON NOTHING IS NOT AGREEMENT. Counted apart so a run
        // that silently stopped exercising the routine cannot pass as
        // twelve clean probes.
        silent += 1;
    } else {
        agreed += 1;
    }

    // PUT ATARI'S RESULT BACK so the timeline stays genuine: rewind and
    // let the ROM's own routine run, discarding the planted call's
    // state. A planted call's writes must not be what the next probe
    // reads.
    m.restore(base);
    try { m.run_until(0, [ret], 60); } catch { }
    if m.pc(0) == ROM_ENTRY { m.step(); }
}

print("160f6 oracle: " + probes + " probes, " + agreed + " agreed, " +
      silent + " wrote nothing, " + fails.len() + " disagreed");
for f in fails { print("  " + f); }
if probes == 0 { throw "no probe ran - did the warmup reach $160F6?"; }
if fails.len() != 0 {
    throw "160f6: " + fails.len() + " of " + probes + " probes disagree";
}
if agreed == 0 { throw "160f6: no probe witnessed a write - vacuous"; }
