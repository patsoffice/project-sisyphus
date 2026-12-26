// diff_14bce.rhai - ROM-vs-C differential for the $14BCE
// free actor record scan, ported as sis_actor_free. Pokes
// the +0x18 status bytes of the four actor records
// ADDRESSED THROUGH THE $1F006 POINTER TABLE, calls the
// entry, then asserts D0 holds the last clear record or
// -1. Throws on mismatch.
//
// GOING THROUGH THE TABLE IS THE POINT. The port walks
// sis_actorrec and never reads $1F006, so these vectors
// are what compares the two: a table naming anything but
// $401302 at stride $60, or a record base or stride that
// moved under the map, pokes one set of bytes and reads
// the other.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_14bce.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes all four status
// bytes, so every case is deterministic whatever the
// reset state holds. The stack sits at $401280: the entry
// saves D2 on it. $14BCE takes no arguments and returns
// the record address in D0, or -1 when none is clear. The
// -1 assert masks to the low long so it holds however the
// engine signs D0.

import "mach" as h;

// THE MODDED SET, so a substituted routine is compared
// against Atari's rather than against itself
// (project-sisyphus-8mvb).
let m = open_lenient("marblemadness", "build/romset-mod");

// Poke the +0x18 bytes of all four records, clearing only
// the keep-th.
fn stage(m, keep) {
    for k in 0..4 {
        let rec = h::rd32(m, 0x1F006 + k * 4);
        if k == keep {
            h::poke8(m, rec + 0x18, 0);
        } else {
            h::poke8(m, rec + 0x18, 1);
        }
    }
}

// Call the $14BCE entry, returning D0.
fn call_14bce(m) {
    h::plant(m, 0x401280, 0x14BCE, "14bce", 30, [])
}

h::arm_trap(m);

// J0: all clear, the later entry wins.
h::poke8(m, h::rd32(m, 0x1F006) + 0x18, 0);
h::poke8(m, h::rd32(m, 0x1F006 + 4) + 0x18, 0);
h::poke8(m, h::rd32(m, 0x1F006 + 8) + 0x18, 0);
h::poke8(m, h::rd32(m, 0x1F006 + 12) + 0x18, 0);
if call_14bce(m) != h::rd32(m, 0x1F006 + 12) {
    throw "j0: want entry 3";
}
print("j0 ok");

// J1: first clear only.
stage(m, 0);
if call_14bce(m) != h::rd32(m, 0x1F006) {
    throw "j1: want entry 0";
}
print("j1 ok");

// J2: none clear returns -1.
stage(m, -1);
if (call_14bce(m) & 0xFFFFFFFF) != 0xFFFFFFFF {
    throw "j2: want -1";
}
print("j2 ok");

// J3: scattered clears, the last one wins.
stage(m, 1);
h::poke8(m, h::rd32(m, 0x1F006 + 12) + 0x18, 0);
if call_14bce(m) != h::rd32(m, 0x1F006 + 12) {
    throw "j3: want entry 3";
}
print("j3 ok");

// J4: records 1 and 2 free, the later of the two wins. J0
// and J3 both end on record 3, which first-wins and
// last-wins disagree about only at the end of the walk;
// this one puts both candidates in the middle.
stage(m, 1);
h::poke8(m, h::rd32(m, 0x1F006 + 8) + 0x18, 0);
if call_14bce(m) != h::rd32(m, 0x1F006 + 8) {
    throw "j4: want entry 2";
}
print("j4 ok");

// J5: ANY NON-ZERO STATUS IS LIVE, not just the 1 every
// case above pokes. $14BE6 is a `tst.b`, so four records
// mid-removal at 2 leave nothing free. Measured: without
// this vector a port testing the status against 1 rather
// than against 0 passes the whole row, because 0 and 1 are
// the only values the other cases ever stage.
for k in 0..4 {
    h::poke8(m, h::rd32(m, 0x1F006 + k * 4) + 0x18, 2);
}
if (call_14bce(m) & 0xFFFFFFFF) != 0xFFFFFFFF {
    throw "j5: want -1 with four records at status 2";
}
print("j5 ok");

print("14bce ok: 6 vectors");
