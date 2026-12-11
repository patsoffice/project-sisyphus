// diff_26b2a.rhai - ROM-vs-C differential for the $26B2A
// level-table copy. Lays a trap return plus the level
// long, sets pc to the entry, runs until the trap, then
// asserts the $C3-word copy from the level slice through
// the $20534 pointer table and the $26B10 tail copy.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26b2a.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: both cases read the live ROM slice
// and the live pointer table with no staging. The caller
// pushes the level as a long and the callee reads its
// low word at entry-SP + 6, so the fixture pokes the
// whole long at the stack top + 4. The stack sits at
// $401280; the trap cell holds $4AFC and run_until stops
// before executing it. $26B2A takes the level word only.
// A fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai.

import "mach" as h;

// Call the $26B2A entry with the level long on the stack.
fn call_26b2a(m, level) {
    h::plant(m, 0x401280, 0x26B2A, "26b2a", 300, [level]);
}

h::arm_trap(m);

// L0: the level 0 slice copies through the table.
call_26b2a(m, 0);
for k in 0..195 {
    let d = h::rd32(m, 0x20534 + k * 4);
    if h::rd16(m, d) != h::rd16(m, 0x1FC10 + k * 2) {
        throw "l0: want slice word through";
    }
}
for k in 0..32 {
    if h::rd16(m, 0xB00000 + k * 2) != h::rd16(m, 0x1FBD0 + k * 2) {
        throw "l0: want tail word through";
    }
}
print("l0 ok");

// L1: the level 1 slice copies through the table.
call_26b2a(m, 1);
for k in 0..195 {
    let d = h::rd32(m, 0x20534 + k * 4);
    if h::rd16(m, d) != h::rd16(m, 0x1FC10 + 0x186 + k * 2) {
        throw "l1: want slice word through";
    }
}
for k in 0..32 {
    if h::rd16(m, 0xB00000 + k * 2) != h::rd16(m, 0x1FBD0 + k * 2) {
        throw "l1: want tail word through";
    }
}
print("l1 ok");
