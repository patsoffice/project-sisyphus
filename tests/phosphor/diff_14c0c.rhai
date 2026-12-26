// diff_14c0c.rhai - ROM-vs-C differential for the $14C0C
// already-out check, ported as sis_actor_held. Stages the
// four actor records and a spawn entry, calls the entry,
// then asserts D0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14c0c.rhai \
//     --machine marblemadness <roms>
//
// The entry walks four stride-$60 records from $401302 and
// answers 1 at the first one that is both live at +0x18 and
// holding the spawn entry's long at +0x4E. The entry's long
// is read from its own +2, which is the path field of
// struct sis_actor_spawn.
//
// Both conditions have to hold on the same record, which is
// worth pinning separately: H3 splits them across two records
// and gets 0.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");

const BASE = 0x401302;
const STRIDE = 0x60;
const CALLER = 0x400900;
const WANT = 0x12345678;

// `live` and `held` are four-entry lists, one per record.
fn check(m, label, live, held, want) {
    check5(m, label, live, held, 0, 0, want);
}

// The same, plus a FIFTH record past the four, so that a walk
// running one record too far is visible. `fifth_live` and
// `fifth_held` stage $401302 + 4 * $60.
fn check5(m, label, live, held, fifth_live, fifth_held, want) {
    for i in 0..0x200 {
        h::poke8(m, 0x401302 + i, 0);
    }
    h::poke32(m, 0x400900 + 2, 0x12345678);
    for i in 0..4 {
        let s = 0x401302 + i * 0x60;
        h::poke8(m, s + 0x18, live[i]);
        h::poke32(m, s + 0x4E, held[i]);
    }
    h::poke8(m, 0x401302 + 4 * 0x60 + 0x18, fifth_live);
    h::poke32(m, 0x401302 + 4 * 0x60 + 0x4E, fifth_held);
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

// H5: A FIFTH RECORD PAST THE FOUR IS NEVER REACHED, and this
// case used to be `check(m, "14c0c-past", no, no, 0)`, which
// staged nothing in a fifth record and so could not fail for
// the reason it gave: it was H0 under another name. The fifth
// is now live AND holding, so a walk that ran one record too
// far would answer 1.
check5(m, "14c0c-past", no, no, 1, 0x12345678, 0);

// H6: AND A RECORD HALFWAY ALONG ITS PATH STILL MATCHES. The
// compare is against +0x4E, the path's base, not +0x4A, the
// cursor: an actor that has walked on would stop matching and
// its entry would come out a second time. Staged with the two
// fields disagreeing, which is what a walking actor looks
// like.
check5(m, "14c0c-cursor", [1, 0, 0, 0], [0x12345678, 0, 0, 0],
       0, 0, 1);
h::poke32(m, 0x401302 + 0x4A, 0x87654321);
if h::plant(m, 0x401280, 0x14C0C, "14c0c-cursor2", 60, [0x400900]) != 1 {
    throw "14c0c-cursor2: a moved cursor changed the answer";
}

print("14c0c ok: 12 vectors");
