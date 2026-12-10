// diff_1bb50.rhai - ROM-vs-C differential for the $1BB50
// publish split. Reads the shared point words $400690 and
// $400692, writes the tile words $40069E/$4006A0, the
// averaged words $400696/$400698, and the compare byte
// $4006A2. Takes no arguments. Stages the two input
// words, lays a trap return, sets pc to the entry, runs
// until the trap, then asserts the five outputs. Throws
// on mismatch.
//
// The full routine is 18 instructions with no other
// reads: the shift is arithmetic, matching the C port.
// The stack holds only the trap return at $401280; the
// trap cell holds $4AFC and run_until stops before
// executing it. A fault mid-call throws out of
// run_until, and the exceptions assert below follows
// sight_1800f.rhai.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1bb50.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes the two input
// words the routine reads.

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Call the $1BB50 entry. No arguments: the stack holds
// only the trap return.
fn call_1bb50(m) {
    poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1BB50);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "1bb50");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// P0: positive words take the low three bits, the
// averages shift down three, and the compare keeps 1.
poke16(m, 0x400690, 0x24);
poke16(m, 0x400692, 0x2C);
call_1bb50(m);
if rd16(m, 0x40069E) != 4 {
    throw "p0: want tile x";
}
if rd16(m, 0x4006A0) != 4 {
    throw "p0: want tile y";
}
if rd16(m, 0x400696) != 4 {
    throw "p0: want avg x";
}
if rd16(m, 0x400698) != 5 {
    throw "p0: want avg y";
}
if rd16(m, 0x4006A2) != 1 {
    throw "p0: want compare set";
}
print("p0 ok");

// P1: a negative word sign-extends through the shift
// and clears the compare when the tile pair inverts.
poke16(m, 0x400690, 0xFFF4);
poke16(m, 0x400692, 0x0002);
call_1bb50(m);
if rd16(m, 0x40069E) != 4 {
    throw "p1: want tile x";
}
if rd16(m, 0x4006A0) != 2 {
    throw "p1: want tile y";
}
if rd16(m, 0x400696) != 0xFFFE {
    throw "p1: want avg x";
}
if rd16(m, 0x400698) != 0 {
    throw "p1: want avg y";
}
if rd16(m, 0x4006A2) != 0 {
    throw "p1: want compare clear";
}
print("p1 ok");
