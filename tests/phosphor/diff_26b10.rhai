// diff_26b10.rhai - ROM-vs-C differential for the $26B10
// table tail. Lays a trap return, sets pc to the entry,
// runs until the trap, then asserts the 32-word copy from
// $1FBD0 to $B00000. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26b10.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: T0 reads the live ROM table with no
// staging, and T1 re-pokes every source word it reads
// (plain poke patches ROM silently, per the README; T0
// runs first so it still sees live bytes). The routine
// touches no work RAM besides the stack and trap cells,
// which sit at $401280/$400160. $26B10 takes no
// arguments. A fault mid-call throws out of run_until,
// and the exceptions assert below follows sight_1800f.rhai.

import "mach" as h;

fn ppoke16(m, addr, v) {
    m.poke(0, addr, (v >> 8) & 0xFF);
    m.poke(0, addr + 1, v & 0xFF);
}

// Call the $26B10 entry.
fn call_26b10(m) {
    h::plant(m, 0x401280, 0x26B10, "26b10", 300, []);
}

h::arm_trap(m);

// T0: the live ROM table copies through untouched.
call_26b10(m);
for k in 0..32 {
    if h::rd16(m, 0xB00000 + k * 2) != h::rd16(m, 0x1FBD0 + k * 2) {
        throw "t0: want live word through";
    }
}
print("t0 ok");

// T1: a poked source pattern copies through.
for k in 0..32 {
    ppoke16(m, 0x1FBD0 + k * 2, 0x4000 + k);
}
call_26b10(m);
for k in 0..32 {
    if h::rd16(m, 0xB00000 + k * 2) != 0x4000 + k {
        throw "t1: want pattern word through";
    }
}
print("t1 ok");
