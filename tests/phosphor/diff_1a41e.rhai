// diff_1a41e.rhai - ROM-vs-C differential for the $1A41E
// fixed-table copy. Lays a trap return, sets pc to the
// entry, runs until the trap, then asserts the $C0-word
// copy from $24514 through the $24694 pointer table and
// the $26B10 tail copy. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a41e.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: the case reads the live ROM block,
// the live pointer table, and the live tail source with
// no staging. $1A41E takes no arguments. The stack sits
// at $401280; the trap cell holds $4AFC and run_until
// stops before executing it. A fault mid-call throws out
// of run_until, and the exceptions assert below follows
// sight_1800f.rhai.

import "mach" as h;

// Call the $1A41E entry.
fn call_1a41e(m) {
    h::plant(m, 0x401280, 0x1A41E, "1a41e", 300, []);
}

h::arm_trap(m);

// M0: the fixed block copies through the table.
call_1a41e(m);
for k in 0..192 {
    let d = h::rd32(m, 0x24694 + k * 4);
    if h::rd16(m, d) != h::rd16(m, 0x24514 + k * 2) {
        throw "m0: want block word through";
    }
}
for k in 0..32 {
    if h::rd16(m, 0xB00000 + k * 2) != h::rd16(m, 0x1FBD0 + k * 2) {
        throw "m0: want tail word through";
    }
}
print("m0 ok");
