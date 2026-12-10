// diff_28f28.rhai - ROM-vs-C differential for the $28F28
// space-scan terminator. Stages a scratch string in work
// RAM, lays a trap return plus the string pointer and the
// limit long, sets pc to the entry, runs until the trap,
// then asserts the termination. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28f28.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the whole string
// plus the sentinel it reads. The callers push the limit
// and the pointer as longs, so the fixture pokes both
// longs above the return cell. The scratch string sits at
// $400800; the stack sits at $401280; the trap cell holds
// $4AFC and run_until stops before executing it. $28F28
// takes the pointer and the limit. A fault mid-call
// throws out of run_until, and the exceptions assert
// below follows sight_1800f.rhai.

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Call the $28F28 entry with the pointer and limit longs.
fn call_28f28(m, str, n) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, str);
    poke32(m, 0x401288, n);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x28F28);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "28f28");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// S0: the space at 2 terminates with n=8.
m.write_bytes(0, 0x400800, [0x41, 0x42, 0x20, 0x43, 0x44, 0x45, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x5A]);
call_28f28(m, 0x400800, 8);
if m.read(0, 0x400802) != 0 {
    throw "s0: want space terminated";
}
if m.read(0, 0x400800) != 0x41 {
    throw "s0: want head kept";
}
if m.read(0, 0x400803) != 0x43 {
    throw "s0: want tail kept";
}
if m.read(0, 0x40080C) != 0x5A {
    throw "s0: want sentinel kept";
}
print("s0 ok");

// S1: no space in the window leaves the string alone.
m.write_bytes(0, 0x400800, [0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x4B, 0x4C, 0x5A]);
call_28f28(m, 0x400800, 8);
if m.read(0, 0x400800) != 0x41 {
    throw "s1: want head kept";
}
if m.read(0, 0x400807) != 0x48 {
    throw "s1: want window edge kept";
}
if m.read(0, 0x40080C) != 0x5A {
    throw "s1: want sentinel kept";
}
print("s1 ok");

// S2: n=0 keeps even a leading space.
m.write_bytes(0, 0x400800, [0x20, 0x42, 0x43, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x5A]);
call_28f28(m, 0x400800, 0);
if m.read(0, 0x400800) != 0x20 {
    throw "s2: want space kept";
}
if m.read(0, 0x400801) != 0x42 {
    throw "s2: want next kept";
}
if m.read(0, 0x40080C) != 0x5A {
    throw "s2: want sentinel kept";
}
print("s2 ok");

// S3: the space exactly at n stays.
m.write_bytes(0, 0x400800, [0x41, 0x42, 0x43, 0x20, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x41, 0x5A]);
call_28f28(m, 0x400800, 3);
if m.read(0, 0x400803) != 0x20 {
    throw "s3: want space kept";
}
if m.read(0, 0x400802) != 0x43 {
    throw "s3: want prev kept";
}
if m.read(0, 0x40080C) != 0x5A {
    throw "s3: want sentinel kept";
}
print("s3 ok");
