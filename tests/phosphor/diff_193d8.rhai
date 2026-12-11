// diff_193d8.rhai - ROM-vs-C differential for the $193D8
// neighbor scan. Pokes the 9 live records plus a scratch
// caller record, lays a trap return, sets pc to the
// entry, runs until the trap, then asserts D0 holds the
// 1/0 hit result. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_193d8.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the status, mode,
// and point words of all 9 records at $401890, so every
// case is deterministic whatever the reset state holds.
// $193D8 takes the caller record address plus the x/y
// point as three stack longs (the point values live in
// the low words) and walks the hardcoded $401890 table.
// A fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai.

import "mach" as h;

// Poke all 9 records dead, then arm record k live with
// the given mode and point. Literals repeat the table
// base: fn bodies cannot see script-level consts.
fn stage(m, k, mode, px, py) {
    for i in 0..9 {
        let rec = 0x401890 + i * 0x28;
        if i == k {
            h::poke8(m, rec + 0x18, 1);
            h::poke8(m, rec + 0x1A, mode);
            h::poke16(m, rec + 0x0C, px);
            h::poke16(m, rec + 0x10, py);
        } else {
            h::poke8(m, rec + 0x18, 0);
        }
    }
}

// Call the $193D8 entry with the scratch caller record
// and the point, returning D0.
fn call_193d8(m, x, y) {
    h::plant(m, 0x401280, 0x193D8, "193d8", 60, [0x400500, x, y])
}

h::arm_trap(m);

// R0: live non-mode-2 record within 12 of the point.
stage(m, 2, 0, 0x105, 0x203);
if call_193d8(m, 0x100, 0x200) != 1 {
    throw "r0: want hit";
}
print("r0 ok");

// R1: no live record near the point.
stage(m, -1, 0, 0, 0);
if call_193d8(m, 0x100, 0x200) != 0 {
    throw "r1: want miss";
}
print("r1 ok");

// R2: matching point but mode 2 stays a miss.
stage(m, 5, 2, 0x105, 0x203);
if call_193d8(m, 0x100, 0x200) != 0 {
    throw "r2: want mode-2 miss";
}
print("r2 ok");
