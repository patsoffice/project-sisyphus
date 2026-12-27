// diff_12d6e.rhai - ROM-vs-C differential for the $12D6E
// first-free record scan. Pokes the +0x18 status bytes of
// the 25 live records, calls the entry, then asserts D0
// holds the first clear record or -1. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12d6e.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes all 25 status
// bytes, so every case is deterministic whatever the
// reset state holds. The stack sits at $401280: the entry
// saves D2 on it. $12D6E takes no arguments and returns
// the record address in D0, or -1 when none is clear. The
// -1 assert masks to the low long so it holds however the
// engine signs D0.

// IT OPENS build/romset-mod. While this row was dormant it ran on the
// stock machine --machine binds, so all three cases below compared
// Atari's $12D6E with itself and would have passed whatever a port did.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// Poke the +0x18 bytes of all 25 records, clearing only
// the keep-th.
fn stage(m, keep) {
    for k in 0..25 {
        let rec = h::rd32(m, 0x1F016 + k * 4);
        if k == keep {
            h::poke8(m, rec + 0x18, 0);
        } else {
            h::poke8(m, rec + 0x18, 1);
        }
    }
}

// Call the $12D6E entry, returning D0.
fn call_12d6e(m) {
    h::plant(m, 0x401280, 0x12D6E, "12d6e", 30, [])
}

h::arm_trap(m);

// F0: first record clear wins.
stage(m, 0);
if call_12d6e(m) != h::rd32(m, 0x1F016) {
    throw "f0: want entry 0";
}
print("f0 ok");

// F1: no clear record returns -1.
stage(m, -1);
if (call_12d6e(m) & 0xFFFFFFFF) != 0xFFFFFFFF {
    throw "f1: want -1";
}
print("f1 ok");

// F2: a later clear record wins by position.
stage(m, 2);
if call_12d6e(m) != h::rd32(m, 0x1F016 + 2 * 4) {
    throw "f2: want entry 2";
}
print("f2 ok");

// F3: THE LAST RECORD, which is the one case that separates a bound of
// 25 from a bound of 24. The three cases above free entry 0, entry 2 or
// nothing, and a scan that stopped one short would answer all three
// exactly as the ROM does: entry 0 and entry 2 are still found, and a
// missed entry 24 still reports the sentinel the F1 case wants. $12DA2
// compares the counter AFTER the increment, so the ROM reaches it.
stage(m, 24);
if call_12d6e(m) != h::rd32(m, 0x1F016 + 24 * 4) {
    throw "f3: want entry 24";
}
print("f3 ok");

print("12d6e ok: 4 vectors");
