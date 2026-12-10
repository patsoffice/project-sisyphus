// diff_190ee.rhai - ROM-vs-C differential for the $190EE
// record clearer. Stages the nine stride-$28 records at
// $401890 and the queue at $4003BC, lays a trap return,
// sets pc to the entry, runs until the trap, then asserts
// the cleared statuses and the unqueued entry. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_190ee.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every record byte
// and queue byte the routine reads. The entry table stays
// live ROM: the hit case peeks the table head and stages
// record 0 to match it. $190EE takes no arguments. The
// stack sits at $401280; the trap cell holds $4AFC and
// run_until stops before executing it. A fault mid-call
// throws out of run_until, and the exceptions assert
// below follows sight_1800f.rhai.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Stage the nine records live, with record 0 taking the
// given bank and id.
fn stage_recs(m, b0, i0) {
    for k in 0..9 {
        let s = 0x401890 + k * 0x28;
        poke8(m, s + 0x18, 1);
        poke8(m, s + 0x19, 0x10 + k);
        poke8(m, s + 0x25, 0x20 + k);
    }
    poke8(m, 0x401890 + 0x19, i0);
    poke8(m, 0x401890 + 0x25, b0);
}

// Call the $190EE entry.
fn call_190ee(m) {
    poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x190EE);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "190ee");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// N1: the empty queue leaves the live entry alone.
let e0 = rd32(m, 0x1F0E2);
let eb = m.read(0, e0);
stage_recs(m, eb, m.read(0, e0 + 1));
m.write_bytes(0, 0x4003BC, [0xFF]);
call_190ee(m);
if m.read(0, e0) != eb {
    throw "n1: want entry kept";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "n1: want queue kept";
}
for k in 0..9 {
    if m.read(0, 0x401890 + k * 0x28 + 0x18) != 0 {
        throw "n1: want status cleared";
    }
}
print("n1 ok");

// N0: record 0 matches the live table head and unqueues.
stage_recs(m, eb, m.read(0, e0 + 1));
m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
call_190ee(m);
if m.read(0, e0) != 0 {
    throw "n0: want entry zeroed";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "n0: want queue shifted";
}
for k in 0..9 {
    if m.read(0, 0x401890 + k * 0x28 + 0x18) != 0 {
        throw "n0: want status cleared";
    }
}
print("n0 ok");
