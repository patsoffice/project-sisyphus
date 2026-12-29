// diff_172c2.rhai - ROM-vs-C differential for the $172C2
// acid free-slot scan. Pokes the +0x18 status bytes of
// the seven acid slots at $401482, calls the entry, then
// asserts D0 holds the last clear slot or -1. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_172c2.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes all seven status
// bytes, so every case is deterministic whatever the
// reset state holds. $172C2 takes no arguments and walks
// the records directly (stride $42, no pointer table).
// The stack sits at $401280: the entry saves D2/D3 on it.
// The -1 assert masks to the low long so it holds however
// the engine signs D0.

// IT OPENS romset-mod EXPLICITLY, because the machine --machine
// builds is Atari's own chips. NAME THE EDIT: drop the open and every
// case below passes with sis_acidfree deleted.
//
// $17346 IS STILL ATARI'S, so nothing of ours calls this and the
// entry patch is the only way in. h::plant goes through that patch.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");

// Poke the +0x18 bytes of all seven slots, clearing only
// the keep-th.
fn stage(m, keep) {
    for k in 0..7 {
        let rec = 0x401482 + k * 0x42;
        if k == keep {
            h::poke8(m, rec + 0x18, 0);
        } else {
            h::poke8(m, rec + 0x18, 1);
        }
    }
}

// Call the $172C2 entry, returning D0.
fn call_172c2(m) {
    h::plant(m, 0x401280, 0x172C2, "172c2", 30, [])
}

h::arm_trap(m);

// X0: all clear, the later entry wins.
for k in 0..7 {
    h::poke8(m, 0x401482 + k * 0x42 + 0x18, 0);
}
if call_172c2(m) != 0x401482 + 6 * 0x42 {
    throw "x0: want slot 6";
}
print("x0 ok");

// X1: first clear only.
stage(m, 0);
if call_172c2(m) != 0x401482 {
    throw "x1: want slot 0";
}
print("x1 ok");

// X2: none clear returns -1.
stage(m, -1);
if (call_172c2(m) & 0xFFFFFFFF) != 0xFFFFFFFF {
    throw "x2: want -1";
}
print("x2 ok");

// X3: scattered clears, the last one wins.
stage(m, 1);
h::poke8(m, 0x401482 + 3 * 0x42 + 0x18, 0);
h::poke8(m, 0x401482 + 5 * 0x42 + 0x18, 0);
if call_172c2(m) != 0x401482 + 5 * 0x42 {
    throw "x3: want slot 5";
}
print("x3 ok");
