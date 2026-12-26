// diff_190ee.rhai - ROM-vs-C differential for the $190EE
// mini teardown, ported as sis_mini_clear. Stages the nine
// stride-$28 records at
// $401890 and the queue at $4003BC, calls the entry, then
// asserts the cleared statuses and the unqueued entry.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_190ee.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every record byte
// and queue byte the routine reads. The entry table stays
// live ROM: the hit case peeks the table head and stages
// record 0 to match it. $190EE takes no arguments.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");

// Stage the nine records live, with record 0 taking the
// given bank and id.
fn stage_recs(m, b0, i0) {
    for k in 0..9 {
        let s = 0x401890 + k * 0x28;
        h::poke8(m, s + 0x18, 1);
        h::poke8(m, s + 0x19, 0x10 + k);
        h::poke8(m, s + 0x25, 0x20 + k);
    }
    h::poke8(m, 0x401890 + 0x19, i0);
    h::poke8(m, 0x401890 + 0x25, b0);
}

// Call the $190EE entry.
fn call_190ee(m) {
    h::plant(m, 0x401280, 0x190EE, "190ee", 300, []);
}

h::arm_trap(m);

// N1: the empty queue leaves the live entry alone.
let e0 = h::rd32(m, 0x1F0E2);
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

// N2: AND RECORD 8 UNQUEUES TOO, WITH A PAIR THAT IS NOT
// SYMMETRIC. Two things get read here that N0 and N1 cannot.
//
// FIRST, THE WALK COVERS ALL NINE. N0 and N1 both put the
// matching pair in record 0, so a port that cleared nine
// statuses and removed ONE motion object passes both:
// measured, by removing only record 0 and watching the row
// stay green.
//
// SECOND, THE PAIR IS (KIND, INDEX) AND NOT (INDEX, KIND).
// $18F46 matches on both bytes, so a swapped pair only shows
// when the two DIFFER, and peeking the live object's bytes
// gives whatever the machine happened to hold - which in this
// window is the same value twice. Measured the same way: with
// the port's two arguments exchanged, N0 and N1 both passed.
// The object is staged outright here rather than peeked, kind
// 7 against index 3, which only matches one way round.
//
// $4001DC is sis_olist and $4003BC the display list that
// indexes it; object 0 is the one this case uses.
stage_recs(m, 0x7F, 0x7E);
h::poke8(m, 0x4001DC, 7);
h::poke8(m, 0x4001DC + 1, 3);
h::poke8(m, 0x401890 + 8 * 0x28 + 0x25, 7);
h::poke8(m, 0x401890 + 8 * 0x28 + 0x19, 3);
m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
call_190ee(m);
if m.read(0, 0x4001DC) != 0 {
    throw "n2: want object 0 freed from record 8, got kind "
        + m.read(0, 0x4001DC);
}
for k in 0..9 {
    if m.read(0, 0x401890 + k * 0x28 + 0x18) != 0 {
        throw "n2: want status cleared";
    }
}
print("n2 ok");

// N3: AND A DEAD RECORD IS CLEARED TOO, so this is a teardown
// and not a sweep. Record 8 starts dead and still has its
// motion object taken off the list.
stage_recs(m, 0x7F, 0x7E);
h::poke8(m, 0x4001DC, 7);
h::poke8(m, 0x4001DC + 1, 3);
h::poke8(m, 0x401890 + 8 * 0x28 + 0x25, 7);
h::poke8(m, 0x401890 + 8 * 0x28 + 0x19, 3);
h::poke8(m, 0x401890 + 8 * 0x28 + 0x18, 0);
m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
call_190ee(m);
if m.read(0, 0x4001DC) != 0 {
    throw "n3: a dead record kept its motion object";
}
print("n3 ok");

print("190ee ok: 4 vectors");
