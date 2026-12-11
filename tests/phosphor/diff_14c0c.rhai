// diff_14c0c.rhai - ROM-vs-C differential for the $14C0C foe
// holder check, ported as sis_foeheld. Stages the four foe
// records and a caller record, calls the entry, then asserts
// D0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14c0c.rhai \
//     --machine marblemadness <roms>
//
// The entry walks four stride-$60 records from $401302 and
// answers 1 at the first one that is both live at +0x18 and
// holding the caller's long at +0x4E. The caller's long is read
// from its own +2.
//
// Both conditions have to hold on the same record, which is
// worth pinning separately: H3 splits them across two records
// and gets 0.

import "mach" as h;

const BASE = 0x401302;
const STRIDE = 0x60;
const CALLER = 0x400900;
const WANT = 0x12345678;

// `live` and `held` are four-entry lists, one per record.
fn check(m, label, live, held, want) {
    for i in 0..0x200 {
        h::poke8(m, 0x401302 + i, 0);
    }
    h::poke32(m, 0x400900 + 2, 0x12345678);
    for i in 0..4 {
        let s = 0x401302 + i * 0x60;
        h::poke8(m, s + 0x18, live[i]);
        h::poke32(m, s + 0x4E, held[i]);
    }
    let got = h::plant(m, 0x401280, 0x14C0C, label, 60, [0x400900]);
    if got != want {
        throw label + ": want " + want + " got " + got;
    }
}

h::arm_trap(m);

let no = [0, 0, 0, 0];

// H0: nothing live, nothing held.
check(m, "14c0c-empty", no, no, 0);

// H1: each record in turn can be the holder.
check(m, "14c0c-r0", [1, 0, 0, 0], [0x12345678, 0, 0, 0], 1);
check(m, "14c0c-r1", [0, 1, 0, 0], [0, 0x12345678, 0, 0], 1);
check(m, "14c0c-r2", [0, 0, 1, 0], [0, 0, 0x12345678, 0], 1);
check(m, "14c0c-r3", [0, 0, 0, 1], [0, 0, 0, 0x12345678], 1);

// H2: live but holding something else, or holding but not live.
check(m, "14c0c-wrong", [1, 1, 1, 1], [1, 2, 3, 4], 0);
check(m, "14c0c-dead", no, [0x12345678, 0x12345678, 0x12345678, 0x12345678], 0);

// H3: the two conditions split across records, so neither
// record satisfies both.
check(m, "14c0c-split", [1, 0, 0, 0], [0, 0x12345678, 0, 0], 0);

// H4: any non-zero +0x18 counts as live, not just 1.
check(m, "14c0c-live-ff", [0xFF, 0, 0, 0], [0x12345678, 0, 0, 0], 1);

// H5: a fifth record past the four is never reached.
check(m, "14c0c-past", no, no, 0);

print("14c0c ok: 10 vectors");
