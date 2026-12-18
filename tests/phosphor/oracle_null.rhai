// oracle_null.rhai - does the snapshot oracle report a difference that
// is not there?
//
//   phosphor-script run tests/phosphor/oracle_null.rhai \
//     --machine marblemadness <roms>
//
// THE NULL TEST, and the first thing to run against snapshot/restore.
// It compares the ROM's routine against ITSELF: snapshot at a call
// site, run the genuine routine to its return, record what it did,
// restore, run the SAME routine again, record again. Both sides are
// the same code reached from the same state, so every byte, every
// register and every write must agree. A difference here is a fault in
// the harness - a bad restore, a wrong return address, an off-by-one
// window - and never in anything being ported.
//
// WHY THIS IS WORTH A FILE OF ITS OWN. ab_sub's whole failure mode was
// a comparison that manufactured differences: it ran two machines our
// cycle cost had put at different moments and reported the gap as a
// correctness fault. Before trusting the replacement to judge a port
// we need to know it reports nothing when there is nothing to report,
// which is what comparing the ROM to itself asks.
//
// IT COMPARES WRITES, NOT JUST BYTES, and that is not belt-and-braces.
// The first version of this file compared the effect region before
// against after and found that $160F6 changes NOTHING on 24 consecutive
// calls - while a write watch shows it writing on nearly all of them,
// 150 times per 300 frames at $163E8 (`clr.b $36(A2)`) and 300 at
// $163EC (`clr.l $8(A2)`). Those are IDEMPOTENT CLEARS: zero stored
// into cells already zero. A before-and-after comparison cannot see a
// write that stores the value already there, so "nothing changed" and
// "nothing happened" are different claims and only a watch can tell
// them apart. This is the sound latch's consecutive-identical-id
// problem generalised to every cell, and it is why the witnessing
// quota below counts writes.
//
// WHAT IT CANNOT PROVE. Both sides cost the same cycles here, so
// nothing in the cycle-derived category differs and the masks are
// never exercised. That wants the ROM against a DELIBERATELY SLOWER
// ROM - a shim that burns cycles and tail-jumps to the genuine entry,
// semantically identical and cycle-different by construction - which
// needs the planted call from stage 5. This file is the plumbing half.
//
// It also reaches memory through reads and watches rather than through
// the chunk diff, because rhai is given `snapshot` and `restore` and
// deliberately not given a way to take a snapshot apart. A whole-RAM
// null test belongs beside the chunk comparison in a Rust test until
// stage 4 binds it.

const SET = "build/romset-stock";

// $160F6, the routine that forced this design. The call site is
// unpatched in romset-stock - our code is in the sockets and
// unreachable - so this entry is the genuine one.
const AT = 0x160F6;
const WARMUP = 400;
const CALLS = 200;
// How many calls must have WRITTEN before the result means anything.
const WITNESS = 5;

// What the routine can change: the slot it is handed, and the display
// block it scans. The block is fixed at $40066A, named by $16106 and
// $1610C as A4 and A3 (its sub_x and sub_y at $40069E and $4006A0).
const SLOT_LEN = 0x40;
const DISP = 0x40066A;
const DISP_LEN = 0x3E;

fn rd(m, at, width) {
    let v = 0;
    let i = 0;
    while i < width { v = v * 256 + m.read(0, at + i); i += 1; }
    v
}

fn rdbytes(m, at, n) {
    let out = [];
    let i = 0;
    while i < n { out.push(m.read(0, at + i)); i += 1; }
    out
}

// Leave the entry instruction before running to the return address,
// exactly as ab_sub does: a breakpoint set AT the entry would stop
// again immediately otherwise.
fn step_off(m, pc) {
    let g = 0;
    while g < 600 {
        m.step();
        if m.regs(0)["PC"] != pc { return true; }
        g += 1;
    }
    false
}

// The registers the ROM's ABI makes comparable. D2-D7 and A2-A6 are
// saved by the routine's own `movem.l` and restored by `unlk`; D0 is
// the return value; D1, A0 and A1 are caller-saved scratch the
// convention permits to differ. In a null test all sixteen must agree
// anyway, this being the same code twice, so a difference in the
// scratch three is as much a harness fault as any other.
fn regsnap(m) {
    let r = m.regs(0);
    let out = [];
    for k in ["D0", "D1", "D2", "D3", "D4", "D5", "D6", "D7",
              "A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7"] {
        out.push(r[k]);
    }
    out
}

fn effects(m, slot) {
    let out = rdbytes(m, slot, global::SLOT_LEN);
    for b in rdbytes(m, global::DISP, global::DISP_LEN) { out.push(b); }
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

fn changed(before, after) {
    let n = 0;
    let i = 0;
    while i < before.len() {
        if before[i] != after[i] { n += 1; }
        i += 1;
    }
    n
}

// The write sequence, as address-and-writer pairs in the order they
// happened. Two runs of the same code from the same state must
// produce the identical sequence, which is a strictly stronger claim
// than the bytes agreeing at the end.
fn writeseq(m) {
    let out = [];
    for e in m.hits() { out.push(e.addr.to_hex() + "@" + e.pc.to_hex()); }
    out
}

// Run the genuine routine from the entry to its return. Returns the
// effect region after it, the registers it left, how many bytes it
// actually changed, and the sequence of writes it made.
fn run_rom(m, at, ret, slot, before) {
    if !step_off(m, at) { throw "could not step off the entry at $" + at.to_hex(); }
    m.run_until(0, [ret], 60);
    if m.regs(0)["PC"] != ret {
        throw "the routine did not return to $" + ret.to_hex();
    }
    let after = effects(m, slot);
    [after, regsnap(m), changed(before, after), writeseq(m)]
}

let m = open("marblemadness", SET);
print("null test: $" + AT.to_hex() + " against itself, up to " + CALLS +
      " calls from frame " + WARMUP);
m.run_frames(WARMUP);

// Arm the watches on the first call's slot, the routine's effect
// region being at an address it is handed rather than a fixed one.
m.run_until(0, [AT], 60);
if m.regs(0)["PC"] != AT {
    throw "the routine was never reached - is " + SET + " built, and is " +
          WARMUP + " early enough?";
}
let slot0 = rd(m, m.regs(0)["A7"] + 4, 4);
print("  watching the slot at $" + slot0.to_hex() + " and the block at $" +
      DISP.to_hex());
let w = 0;
while w < SLOT_LEN { m.watch(slot0 + w, "write"); w += 1; }
w = 0;
while w < DISP_LEN { m.watch(DISP + w, "write"); w += 1; }

let bad = 0;
let witnessed = 0;
let mute = 0;
let idempotent = 0;
let checked = 0;
let skipped = 0;
let i = 0;
while i < CALLS && witnessed < WITNESS {
    if i > 0 {
        let ok = true;
        try { m.run_until(0, [AT], 60); } catch { ok = false; }
        if !ok || m.regs(0)["PC"] != AT { break; }
    }

    let sp = m.regs(0)["A7"];
    let ret = rd(m, sp, 4);
    let slot = rd(m, sp + 4, 4);
    // The watches are armed on one slot; a call handed a different one
    // would compare its bytes but see none of its writes, which would
    // read as a mute call rather than as a gap.
    if slot != slot0 {
        skipped += 1;
        if !step_off(m, AT) { break; }
        m.run_until(0, [ret], 60);
        i += 1;
        continue;
    }
    let before = effects(m, slot);
    let frame_at_call = m.frame_count();
    writeseq(m);   // drain anything from getting here

    // The snapshot is taken with the PC at the entry, so a restore
    // must put all of that back: the position on the timeline, the
    // program counter, the stack pointer and the region itself.
    let snap = m.snapshot();

    let first = run_rom(m, AT, ret, slot, before);

    m.restore(snap);
    if m.frame_count() != frame_at_call {
        throw "restore left the session at frame " + m.frame_count() +
              ", not " + frame_at_call +
              " - the harness frame count is not part of the snapshot";
    }
    if m.regs(0)["PC"] != AT {
        throw "restore left the PC at $" + m.regs(0)["PC"].to_hex() +
              ", not the entry $" + AT.to_hex();
    }
    if m.regs(0)["A7"] != sp {
        throw "restore left A7 at $" + m.regs(0)["A7"].to_hex() +
              ", not $" + sp.to_hex();
    }
    if !same(effects(m, slot), before) {
        throw "restore did not put the routine's own region back at call " + i;
    }
    writeseq(m);   // the restore itself is not a write to compare

    let second = run_rom(m, AT, ret, slot, before);

    checked += 1;
    if first[3].len() == 0 {
        mute += 1;
    } else {
        witnessed += 1;
        if first[2] == 0 { idempotent += 1; }
    }
    if !same(first[0], second[0]) || !same(first[1], second[1]) ||
       !same(first[3], second[3]) {
        bad += 1;
        print("$" + AT.to_hex() + " call " + i + " DIFFERS AGAINST ITSELF");
        print("   first  regs=" + first[1] + " changed=" + first[2] +
              "B writes=" + first[3].len());
        print("   second regs=" + second[1] + " changed=" + second[2] +
              "B writes=" + second[3].len());
        if !same(first[3], second[3]) {
            print("   write sequences differ:");
            print("     first  " + first[3]);
            print("     second " + second[3]);
        }
    }

    // Leave the machine on the second run's result and carry on. Both
    // runs are the genuine routine, so either is the real timeline,
    // which is the one thing a null test gets for free and a planted
    // call does not.
    i += 1;
}

if checked == 0 {
    throw "no call was comparable: " + skipped +
          " were handed a slot other than $" + slot0.to_hex();
}
if bad != 0 {
    throw "$" + AT.to_hex() + ": " + bad + " of " + checked +
          " calls differ from THEMSELVES - the harness is at fault, not a port";
}
if witnessed < WITNESS {
    throw "only " + witnessed + " of " + checked +
          " calls wrote anything, short of the " + WITNESS +
          " this file requires: the rest prove only that restore works";
}

print("null test ok: " + checked + " calls, each run twice from one " +
      "snapshot, agreeing on " + (SLOT_LEN + DISP_LEN) +
      " bytes, 16 registers and the write sequence");
print("  " + witnessed + " witnessing, " + mute + " writing nothing" +
      (if skipped != 0 { ", " + skipped + " skipped on a different slot" }
       else { "" }));
if idempotent != 0 {
    print("note: " + idempotent + " of the " + witnessed + " witnessing calls " +
          "wrote WITHOUT changing a byte - idempotent clears a " +
          "before-and-after comparison cannot see at all");
}
