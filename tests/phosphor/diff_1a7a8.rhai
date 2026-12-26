// diff_1a7a8.rhai - ROM-vs-C differential for the $1A7A8 sort
// pass, the one $26F3E runs three times over the display queue.
// Stages two records through the live $1F0E2 table and the queue
// at $4003BC, runs the entry, then asserts which way the queue
// bytes moved. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a7a8.rhai \
//     --machine marblemadness <roms>
//
// The pass walks p from the queue head and q from head + k,
// compares the two records through $1A80A, and swaps the queue
// bytes when that answers non-zero. $1A7E6 calls it, then tst.l
// D0 with beq skipping the swap at $1A7F2.
//
// The tst.l is a proper test of 0 or 1 even though $1A80A's
// false path clears only D0b at $1A8C2: $1A8C8 sign-extends byte
// to word to long right after, so the whole register is 0 or 1.
// S0 and S1 below pin that by asking $1A80A directly and then
// asking the sort what it did with the same records.
//
// Extents live at record + 2 as six shorts [x0, y0, z0, x1, y1,
// z1]. $1A80A answers 0 when a's max sum is at or below b's min
// sum, which is a strictly before b.
//
// The records come from wherever the live $1F0E2 table points,
// read at run time rather than assumed, so this pins the port
// against the same table the ROM walks.

import "mach" as h;

const QUEUE = 0x4003BC;
const QLEN = 32;
const TABLE = 0x1F0E2;

// Six zeroed extent shorts at record + 2, then the given sums.
fn put_ext(m, rec, lo, hi) {
    for i in 0..6 {
        h::poke16(m, rec + 2 + i * 2, 0);
    }
    h::poke16(m, rec + 2, lo);
    h::poke16(m, rec + 4, lo);
    h::poke16(m, rec + 6, lo);
    h::poke16(m, rec + 8, hi);
    h::poke16(m, rec + 10, hi);
    h::poke16(m, rec + 12, hi);
}

fn stage(m, r0, r1, lo0, hi0, lo1, hi1) {
    put_ext(m, r0, lo0, hi0);
    put_ext(m, r1, lo1, hi1);
    h::poke8(m, 0x4003BC, 0);
    h::poke8(m, 0x4003BC + 1, 1);
    for i in 2..32 {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
}

// Ask $1A80A about the pair, then ask the sort pass, and assert
// the sort swapped exactly when the compare was non-zero.
fn check(m, label, r0, r1, lo0, hi0, lo1, hi1, want_cmp, want_swap) {
    stage(m, r0, r1, lo0, hi0, lo1, hi1);
    let cmp = h::plant(m, 0x401280, 0x1A80A, label, 30, [r0, r1]);
    if cmp != want_cmp {
        throw label + ": 1a80a want " + want_cmp + " got " + cmp;
    }

    stage(m, r0, r1, lo0, hi0, lo1, hi1);
    h::plant(m, 0x401280, 0x1A7A8, label, 60, [1]);
    let q0 = m.read(0, 0x4003BC);
    let q1 = m.read(0, 0x4003BC + 1);
    if want_swap {
        if q0 != 1 || q1 != 0 {
            throw label + ": want the pair swapped, got q0=" + q0 +
                " q1=" + q1;
        }
    } else {
        if q0 != 0 || q1 != 1 {
            throw label + ": want the pair held, got q0=" + q0 +
                " q1=" + q1;
        }
    }
    if m.read(0, 0x4003BC + 2) != 0xFF {
        throw label + ": terminator disturbed";
    }
}

// STOCK SET ON PURPOSE (project-sisyphus-vg2n):
// S5 stages display-list byte 32, and the ROM's
// pointer table at $1F0E2 holds 31 entries, 0 to 30. Index 32 reads
// $1F162 and lands on a record at $22972; sis_mob_sortpass computes
// &sis_olist[32] = $40039C, which is zeros, and does not swap. Both
// were read off their own machines to settle it.
//
// This file is therefore NOT a check on the port, and the
// routine it names is substituted. tools/audit.py holds the
// marker to an issue so that stays visible.

h::arm_trap(m);

let r0 = h::rd32(m, 0x1F0E2);
let r1 = h::rd32(m, 0x1F0E2 + 4);
if r0 == r1 {
    throw "the table's first two entries point at one record";
}

// S0: record 0 strictly before record 1. amax is 3, bmin is 30,
// so $1A80A answers 0 and the pass holds the pair.
check(m, "1a7a8-ordered", r0, r1, 0, 1, 10, 20, 0, false);

// S1: the reverse. Record 1 is strictly before record 0, so
// $1A80A answers 1 and the pass swaps.
check(m, "1a7a8-reversed", r0, r1, 10, 20, 0, 1, 1, true);

// S2: the boundary. amax equals bmin, which $1A80A still treats
// as strictly before, so the pair holds.
check(m, "1a7a8-touching", r0, r1, 0, 10, 10, 20, 0, false);

// S3: overlapping boxes answer 1, so the pair swaps.
check(m, "1a7a8-overlap", r0, r1, 0, 20, 10, 30, 1, true);

// S4: the three-pass sequence $26F3E runs, at k of 1, 2 and 3,
// over a five-entry queue. Record i is staged strictly before
// record i + 1, so the passes have work to do.
//
// Three bubble passes at those strides are a partial sort
// network, not a full sort: this run leaves [0, 2, 1, 3, 4] and
// a second run finishes it. Pinning each step is what keeps a
// host test from asserting an invented invariant like
// idempotence, which the ROM does not have.
fn stage5(m, recs, order) {
    for i in 0..recs.len() {
        for k in 0..6 {
            h::poke16(m, recs[i] + 2 + k * 2, 0);
        }
        h::poke16(m, recs[i] + 2, i * 10);
        h::poke16(m, recs[i] + 4, i * 10);
        h::poke16(m, recs[i] + 6, i * 10);
        h::poke16(m, recs[i] + 8, i * 10 + 1);
        h::poke16(m, recs[i] + 10, i * 10 + 1);
        h::poke16(m, recs[i] + 12, i * 10 + 1);
    }
    for i in 0..order.len() {
        h::poke8(m, 0x4003BC + i, order[i]);
    }
    for i in order.len()..32 {
        h::poke8(m, 0x4003BC + i, 0xFF);
    }
}

fn queue5(m) {
    let out = [];
    for i in 0..5 {
        out.push(m.read(0, 0x4003BC + i));
    }
    out
}

fn want5(m, label, want) {
    let got = queue5(m);
    for i in 0..5 {
        if got[i] != want[i] {
            throw label + ": queue " + got + " want " + want;
        }
    }
}

let recs = [];
for i in 0..5 {
    recs.push(h::rd32(m, 0x1F0E2 + i * 4));
}

stage5(m, recs, [1, 2, 3, 0, 4]);
h::plant(m, 0x401280, 0x1A7A8, "pass1", 60, [1]);
want5(m, "1a7a8-pass1", [1, 2, 0, 3, 4]);
h::plant(m, 0x401280, 0x1A7A8, "pass2", 60, [2]);
want5(m, "1a7a8-pass2", [0, 2, 1, 3, 4]);
h::plant(m, 0x401280, 0x1A7A8, "pass3", 60, [3]);
want5(m, "1a7a8-pass3", [0, 2, 1, 3, 4]);

// A second sequence finishes the order, which is what says the
// three passes are a network and not a sort.
h::plant(m, 0x401280, 0x1A7A8, "pass1b", 60, [1]);
h::plant(m, 0x401280, 0x1A7A8, "pass2b", 60, [2]);
h::plant(m, 0x401280, 0x1A7A8, "pass3b", 60, [3]);
want5(m, "1a7a8-second", [0, 1, 2, 3, 4]);

// S5: an out-of-range byte does not end the pass. Record 0's
// maxes bottom out at -0x8000, so its max sum sits at or below
// every byte-32 record's min sum and the head holds whatever the
// table's tail holds; the tail pair then swaps, which is what
// pins that the pass kept comparing past the out-of-range byte.
// Measured on the board by hijacking the reset vector into a
// trampoline that plants this exact staging and calls $1A7A8:
// the old port bailed at the head instead, leaving [0, 32, 1].
h::poke8(m, QUEUE, 0);
h::poke8(m, QUEUE + 1, 32);
h::poke8(m, QUEUE + 2, 1);
h::poke8(m, QUEUE + 3, 0xFF);
for i in 4..32 {
    h::poke8(m, QUEUE + i, 0xFF);
}
h::poke16(m, r0 + 8, 0x8000);
h::poke16(m, r0 + 10, 0x8000);
h::poke16(m, r0 + 12, 0x8000);
h::poke16(m, r1 + 2, 10);
h::poke16(m, r1 + 4, 10);
h::poke16(m, r1 + 6, 10);
h::poke16(m, r1 + 8, 14);
h::poke16(m, r1 + 10, 14);
h::poke16(m, r1 + 12, 14);
h::plant(m, 0x401280, 0x1A7A8, "oob-head", 60, [1]);
if m.read(0, QUEUE) != 0 || m.read(0, QUEUE + 1) != 1 ||
   m.read(0, QUEUE + 2) != 32 || m.read(0, QUEUE + 3) != 0xFF {
    throw "1a7a8-oob-head: want [0, 1, 32, FF], got [" +
        m.read(0, QUEUE) + ", " + m.read(0, QUEUE + 1) + ", " +
        m.read(0, QUEUE + 2) + ", " + m.read(0, QUEUE + 3) + "]";
}
print("1a7a8 ok: both directions, the boundary, the three-pass network, and the out-of-range byte");
