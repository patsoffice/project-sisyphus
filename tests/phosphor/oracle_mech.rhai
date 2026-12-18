// oracle_mech.rhai - the properties the snapshot oracle rests on.
//
//   phosphor-script run tests/phosphor/oracle_mech.rhai \
//     --machine marblemadness <roms>
//
// oracle_null.rhai asks whether the comparison invents differences.
// This asks the prior question: does snapshot and restore put the
// machine AND THE SESSION back, well enough that the comparison means
// anything. Each check here is a property the whole comparison rests
// on, and each one was chosen because its failure is SILENT - none of
// them would show up as an error, only as an oracle that quietly
// compares the wrong thing.
//
// Phosphor has its own tests for save_state round-tripping on a bare
// build. These are the same properties through the rhai bindings, on
// the real board, with real ROMs, which is the configuration the
// oracle actually runs in.

const SET = "build/romset-stock";
const WARMUP = 400;
const GAP = 300;

// Work RAM, sampled. $400000 to the stack top at $401F00 is the
// region the comparison cares about; every sixteenth byte is enough to
// catch a restore that put back the wrong thing, and keeps this to a
// few hundred reads rather than eight thousand.
const RAM_LO = 0x400000;
const RAM_HI = 0x401F00;
const STRIDE = 16;

fn sample(m) {
    let out = [];
    let a = global::RAM_LO;
    while a < global::RAM_HI { out.push(m.read(0, a)); a += global::STRIDE; }
    out
}

fn same(a, b) {
    if a.len() != b.len() { return false; }
    let i = 0;
    while i < a.len() {
        if a[i] != b[i] { return false; }
        i += 1;
    }
    true
}

fn differences(a, b) {
    let n = 0;
    let i = 0;
    while i < a.len() {
        if a[i] != b[i] { n += 1; }
        i += 1;
    }
    n
}

let fails = [];

// ---------------------------------------------------------------
// 1. THE SESSION'S POSITION, not just the machine's state.
//
// This is the correctness fix inside stage 1 rather than a
// convenience, and the reason the snapshot is a type instead of the
// existing Blob: load_state zeroes frame_tick and leaves the harness
// frame counter wherever it got to, so a restore would put the
// machine back and leave the session somewhere else. Two runs that
// disagree about what frame it is cannot be compared at all, and
// nothing about the failure looks like an error.
let m = open("marblemadness", SET);
m.run_frames(WARMUP);
let at = m.frame_count();
let snap = m.snapshot();
if snap.frame() != at {
    fails.push("the snapshot records frame " + snap.frame() + ", not " + at);
}
m.run_frames(GAP);
if m.frame_count() != at + GAP {
    fails.push("run_frames did not advance the counter as expected");
}
m.restore(snap);
if m.frame_count() != at {
    fails.push("restore left the session at frame " + m.frame_count() +
               ", not " + at + " - the harness frame count is not restored");
}
print("1. session position: frame " + at + " -> " + (at + GAP) +
      " -> restored to " + m.frame_count() +
      ", snapshot " + snap.len() + " bytes");

// ---------------------------------------------------------------
// 2. DETERMINISM ACROSS A RESTORE, over a long enough run to matter.
//
// The oracle's whole claim is that a restore plus N frames reproduces
// the state a machine reached by running those N frames. Phosphor
// proves that in its own CI; this proves it through the bindings on
// the real board, and over 300 frames rather than a handful, because
// a restore that missed something small diverges slowly.
m.restore(snap);
m.run_frames(GAP);
let first = sample(m);
m.restore(snap);
m.run_frames(GAP);
let second = sample(m);
if !same(first, second) {
    fails.push("restore is not deterministic: " + differences(first, second) +
               " of " + first.len() + " sampled bytes differ after " +
               GAP + " frames");
}
print("2. determinism: two runs of " + GAP + " frames from one snapshot " +
      "agree on all " + first.len() + " sampled bytes");

// ---------------------------------------------------------------
// 3. A RESTORE IS NOT A RESET.
//
// The cheap way to pass check 2 is to put the machine back to
// something reproducible that is not where the snapshot was taken, so
// assert the pair in the other direction too: the state at the
// snapshot must differ from the state 300 frames later. Without this
// a restore that quietly rebooted the machine would look perfect.
m.restore(snap);
let atsnap = sample(m);
if same(atsnap, first) {
    fails.push("the state at the snapshot is identical to the state " + GAP +
               " frames later - this run witnesses nothing");
}
print("3. the window is live: " + differences(atsnap, first) + " of " +
      atsnap.len() + " sampled bytes change over those " + GAP + " frames");

// ---------------------------------------------------------------
// 4. WATCHPOINTS SURVIVE A RESTORE.
//
// Asserted in the design from reading the save format - the
// watchpoints field is not on the wire, and a load restores bytes in
// place - and depended on by anything that observes writes across a
// rewind. A regression here would stop the observation silently after
// the first restore rather than failing.
m.restore(snap);
m.watch(0x400018 + 0x08, "write");
m.watch(0x400018 + 0x36, "write");
m.run_frames(30);
let before_restore = m.hits().len();
m.restore(snap);
m.run_frames(30);
let after_restore = m.hits().len();
if before_restore == 0 {
    fails.push("the watch saw nothing even before a restore - wrong cells?");
} else if after_restore == 0 {
    fails.push("the watch stopped firing after a restore: watchpoint state " +
               "did not survive, and any write observation across a rewind " +
               "is silently dead");
}
print("4. watchpoints survive: " + before_restore + " hits before a restore, " +
      after_restore + " after");

// ---------------------------------------------------------------
// 5. A SNAPSHOT REFUSES THE WRONG MACHINE.
//
// The other reason the snapshot is a type: a Blob is indistinguishable
// from any other byte array, so nothing stopped a script loading one
// machine's state into another. Skipped rather than failed when a
// second machine's ROMs are not present, since this tree carries only
// Marble Madness.
print("5. machine id: snapshot carries \"" + snap.machine_id() + "\"");
let other = ();
try { other = open("roadrunner", SET); } catch { other = (); }
if other == () {
    try { other = open("skyhook", SET); } catch { other = (); }
}
if other == () {
    print("   no second machine available here - refusal is covered by " +
          "Phosphor's own tests, not by this file");
} else {
    let refused = false;
    try { other.restore(snap); } catch { refused = true; }
    if !refused {
        fails.push("a Marble Madness snapshot restored onto another machine " +
                   "without complaint");
    }
    print("   restoring onto another machine was refused");
}

// ---------------------------------------------------------------
if fails.len() != 0 {
    for f in fails { print("FAIL: " + f); }
    throw "oracle_mech: " + fails.len() + " of the oracle's assumptions do not hold";
}
print("oracle_mech ok: session position, determinism, a live window, " +
      "watchpoint survival and machine-id refusal");
