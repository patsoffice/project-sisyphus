// diff_121a6.rhai - ROM-vs-C differential for the $121A6
// palette clearer. Stages sample garbage across palette
// RAM, calls the entry, then asserts all $200 longs read
// zero. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_121a6.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: the case re-pokes its fixture bytes.
// $121A6 takes no arguments. The post-state is
// deterministic (all zero), so a sparse garbage sample
// stages the proof and the full sweep asserts it.

import "mach" as h;

// Call the $121A6 entry.
fn call_121a6(m) {
    h::plant(m, 0x401280, 0x121A6, "121a6", 30, []);
}

h::arm_trap(m);

// P0: $200-long clear over $B00000 with sample garbage.
for i in 0..32 {
    h::poke32(m, 0xB00000 + i * 64, 0xA5A5A5A5);
}
call_121a6(m);
for i in 0..512 {
    if h::rd32(m, 0xB00000 + i * 4) != 0 {
        throw "p0: long " + i;
    }
}
print("p0 ok");
