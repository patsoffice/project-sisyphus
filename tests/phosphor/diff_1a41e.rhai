// diff_1a41e.rhai - ROM-vs-C differential for the $1A41E
// fixed-table copy. Calls the entry, then asserts the
// $C0-word copy from $24514 through the $24694 pointer
// table and the $26B10 tail copy. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a41e.rhai \
//     --machine marblemadness <roms>
//
// No boot is needed or wanted: the case reads the live ROM
// block, the live pointer table, and the live tail source.
// $1A41E takes no arguments.
//
// OUR CHIPS AND NOT ATARI'S. This file used to take the
// machine `m` pre-bound by --machine, which is the genuine
// ROM with no entry patches, so the plant landed on Atari's
// own $1A41E and the file compared Atari with Atari. It read
// green for as long as the entry was unported.
//
// AND THE DESTINATIONS ARE STAGED, which they were not
// before. Reset leaves the palette zero and the fixed block
// holds zero words of its own, so a copy that never happened
// agreed with one that did wherever the source word was
// zero. Every destination is poked with a sentinel first, so
// each of the 192 comparisons can fail on its own.

import "mach" as h;

// Call the $1A41E entry.
fn call_1a41e(m) {
    h::plant(m, 0x401280, 0x1A41E, "1a41e", 300, []);
}

let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// M0: the fixed block copies through the table.
//
// THE SENTINEL IS ODD-VALUED so it cannot equal any source
// word that happens to be $5A5A: the loop below rejects a
// destination still holding it, and $5A5B appears nowhere in
// the block.
for k in 0..192 {
    h::poke16(m, h::rd32(m, 0x24694 + k * 4), 0x5A5B);
}
call_1a41e(m);
for k in 0..192 {
    let d = h::rd32(m, 0x24694 + k * 4);
    let got = h::rd16(m, d);
    if got == 0x5A5B {
        throw "m0: entry " + k + " at $" + d.to_hex() +
              " still holds the sentinel, so nothing was written";
    }
    if got != h::rd16(m, 0x24514 + k * 2) {
        throw "m0: entry " + k + " at $" + d.to_hex() +
              ": got $" + got.to_hex() + " want $" +
              h::rd16(m, 0x24514 + k * 2).to_hex();
    }
}
for k in 0..32 {
    if h::rd16(m, 0xB00000 + k * 2) != h::rd16(m, 0x1FBD0 + k * 2) {
        throw "m0: want tail word through";
    }
}
print("m0 ok");
