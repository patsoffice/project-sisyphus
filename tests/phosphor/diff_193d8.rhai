// diff_193d8.rhai - ROM-vs-C differential for the $193D8
// neighbor scan. Pokes the 9 live records plus a scratch
// caller record, calls the entry, then asserts D0 holds
// the 1/0 hit result. Throws on mismatch.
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

import "mach" as h;

// Poke all 9 records dead, then arm record k live with
// the given mode and point.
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

// The same, naming which record counts as the caller, for
// the self-skip below. $193F0 compares by ADDRESS, so this
// has to be a real entry in the array and not a copy.
fn call_as(m, k, x, y) {
    h::plant(m, 0x401280, 0x193D8, "193d8",
             60, [0x401890 + k * 0x28, x, y])
}

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. See the note in
// diff_19460.rhai: the set --machine loads is Atari's, so this
// script was checking the ROM against itself. It passed with the
// nine-record walk cut to eight, which is exactly what R5 below
// exists to catch.
let m = open_lenient("marblemadness", "build/romset-mod");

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

// R3: A RECORD DOES NOT BLOCK ITSELF, and the skip is by
// address rather than by position. Record 2 is live and
// sitting exactly on the point, and naming it the caller
// turns the hit of R0 into a miss. Nothing else changes
// between the two.
stage(m, 2, 0, 0x100, 0x200);
if call_as(m, 2, 0x100, 0x200) != 0 {
    throw "r3: want self-skip";
}
if call_as(m, 3, 0x100, 0x200) != 1 {
    throw "r3: another caller should still see it";
}
print("r3 ok");

// R4: THE BOX IS TWELVE, EXCLUSIVE, on both axes and both
// signs. `bls` against 12 at $19440 and $19446 is one
// character from `blt` and only the exact edge sees it.
for row in [[11, 0, 1], [12, 0, 0], [-11, 0, 1], [-12, 0, 0],
            [0, 11, 1], [0, 12, 0], [0, -11, 1], [0, -12, 0]] {
    stage(m, 4, 0, 0x100 + row[0], 0x200 + row[1]);
    let got = call_193d8(m, 0x100, 0x200);
    if got != row[2] {
        throw "r4: (" + row[0] + "," + row[1] + ") want " +
            row[2] + " got " + got;
    }
}
print("r4 ok, 8 edge vectors");

// R5: THE WALK REACHES ALL NINE. The only live record is the
// LAST, so a loop one short answers miss. $19452 compares the
// counter against 9.
stage(m, 8, 0, 0x100, 0x200);
if call_193d8(m, 0x100, 0x200) != 1 {
    throw "r5: want the ninth record seen";
}
print("r5 ok");
