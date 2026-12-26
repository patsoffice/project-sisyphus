// diff_159d8.rhai - ROM-vs-C differential for the $159D8
// marble holder check. Pokes the 2 live marble records
// plus a scratch caller record, calls the entry, then
// asserts D0 holds the 1/0 hit result. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_159d8.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the status and
// holder longs of both records at $4009A4 plus the
// caller long, so every case is deterministic whatever
// the reset state holds. $159D8 takes the caller record
// address as one stack long and walks the hardcoded
// $4009A4 pair.

import "mach" as h;

// Poke both records dead, then arm record k live with
// the given holder long.
fn stage(m, k, held) {
    for i in 0..2 {
        let rec = 0x4009A4 + i * 0x7C;
        if i == k {
            h::poke8(m, rec + 0x18, 1);
            h::poke32(m, rec + 0x72, held);
        } else {
            h::poke8(m, rec + 0x18, 0);
        }
    }
}

// Call the $159D8 entry with the scratch caller record,
// returning D0.
fn call_159d8(m, want) {
    h::poke32(m, 0x400500 + 2, want);
    h::plant(m, 0x401280, 0x159D8, "159d8", 60, [0x400500])
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $159D8 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// R0: live record holds the caller long.
stage(m, 0, 0x12345678);
if call_159d8(m, 0x12345678) != 1 {
    throw "r0: want hit";
}
print("r0 ok");

// R1: both records dead.
stage(m, -1, 0);
if call_159d8(m, 0x12345678) != 0 {
    throw "r1: want miss";
}
print("r1 ok");

// R2: live record holds a different long.
stage(m, 1, 0xDEADBEEF);
if call_159d8(m, 0x12345678) != 0 {
    throw "r2: want stale miss";
}
print("r2 ok");
