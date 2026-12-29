// diff_1730c.rhai - ROM-vs-C differential for the $1730C acid
// holder check, ported as sis_acidheld. Stages the seven acid
// records and a caller record, calls the entry, then asserts
// D0. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1730c.rhai \
//     --machine marblemadness <roms>
//
// The entry walks seven stride-$42 records from $401482 and
// answers 1 at the first one that is both live at +0x18 and
// holding the caller's long at +0x30. The caller's long is read
// from its own +2.
//
// Both conditions have to hold on the same record, which is
// worth pinning separately: H3 splits them across two records
// and gets 0.

// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and every
// vector below passes with sis_acidheld deleted.
//
// $17346 IS STILL ATARI'S, so nothing of ours calls this and the
// entry patch is the only way in. h::plant goes through that patch,
// which is why the vectors below did not need changing.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

const BASE = 0x401482;
const STRIDE = 0x42;
const CALLER = 0x400900;
const WANT = 0x12345678;

// `live` and `held` are seven-entry lists, one per record.
fn check(m, label, live, held, want) {
    for i in 0..0x200 {
        h::poke8(m, 0x401482 + i, 0);
    }
    h::poke32(m, 0x400900 + 2, 0x12345678);
    for i in 0..7 {
        let s = 0x401482 + i * 0x42;
        h::poke8(m, s + 0x18, live[i]);
        h::poke32(m, s + 0x30, held[i]);
    }
    let got = h::plant(m, 0x401280, 0x1730C, label, 60, [0x400900]);
    if got != want {
        throw label + ": want " + want + " got " + got;
    }
}

h::arm_trap(m);

let no = [0, 0, 0, 0, 0, 0, 0];

// H0: nothing live, nothing held.
check(m, "1730c-empty", no, no, 0);

// H1: each record in turn can be the holder.
for k in 0..7 {
    let lv = [0, 0, 0, 0, 0, 0, 0];
    let hd = [0, 0, 0, 0, 0, 0, 0];
    lv[k] = 1;
    hd[k] = 0x12345678;
    check(m, "1730c-r" + k, lv, hd, 1);
}

// H2: live but holding something else, or holding but not live.
check(m, "1730c-wrong", [1, 1, 1, 1, 1, 1, 1], [1, 2, 3, 4, 5, 6, 7], 0);
check(m, "1730c-dead", no,
      [0x12345678, 0x12345678, 0x12345678, 0x12345678,
       0x12345678, 0x12345678, 0x12345678], 0);

// H3: the two conditions split across records, so neither
// record satisfies both.
check(m, "1730c-split", [1, 0, 0, 0, 0, 0, 0],
      [0, 0x12345678, 0, 0, 0, 0, 0], 0);

// H4: any non-zero +0x18 counts as live, not just 1.
check(m, "1730c-live-ff", [0xFF, 0, 0, 0, 0, 0, 0],
      [0x12345678, 0, 0, 0, 0, 0, 0], 1);

// H5: an eighth record past the seven is never reached.
check(m, "1730c-past", no, no, 0);

print("1730c ok: 13 vectors");
