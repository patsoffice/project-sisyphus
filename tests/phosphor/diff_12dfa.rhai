// diff_12dfa.rhai - ROM-vs-C differential for the $12DFA
// transition planter. Stages the level cell, the drive
// slots, and the request cells, lays a trap return, sets
// pc to the entry, runs until the trap, then asserts the
// planted records and the swept drive slots. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12dfa.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every work-RAM
// byte and long the routine reads. The level and entry
// tables stay live ROM: level 0 opens with nine (0, 0x0D)
// entries and level 1 with a single (0x0D, 0x28) entry,
// so the R0 and R1 cases plant through them while R2 and
// R3 use non-straddling classes that plant nothing. No
// level 0-1 entry carries a null pointer, so the rand
// sub-table path stays out; the model and host tests pin
// it. The stack sits at $401280; the trap cell holds
// $4AFC and run_until stops before executing it. $12DFA
// takes no arguments. A fault mid-call throws out of
// run_until, and the exceptions assert below follows
// sight_1800f.rhai.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

fn poke16(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 8) & 0xFF, v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
}

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Clear the 25 drive slots and the 25 table records.
fn clear_tables(m) {
    for k in 0..25 {
        let s = 0x400A9C + k * 0x56;
        poke8(m, s + 0x18, 0);
        poke32(m, s + 0x3A, 0);
        let r = rd32(m, 0x1F016 + k * 4);
        poke8(m, r + 0x18, 0);
    }
}

// Call the $12DFA entry with the class pair.
fn call_12dfa(m, c1, c2) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, c1);
    poke32(m, 0x401288, c2);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x12DFA);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "12dfa");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// R0: level 0 plants the nine straddling entries.
// Entry bytes are (0, 0x0D), so c2 must equal 0x0D.
clear_tables(m);
poke16(m, 0x400394, 0);
m.write_bytes(0, 0x4003BC, [0xFF]);
poke32(m, 0x400974, 0x999);
poke8(m, 0x40075C, 5);
call_12dfa(m, 0x16, 0x0D);
let tab0 = rd32(m, 0x1DEC0);
for k in 0..9 {
    let r = rd32(m, 0x1F016 + k * 4);
    if rd32(m, r + 0x3A) != rd32(m, tab0 + k * 6 + 2) {
        throw "r0: want entry pointer planted";
    }
    if m.read(0, r + 0x18) != 1 {
        throw "r0: want record live";
    }
    if m.read(0, r + 0x1A) != 3 {
        throw "r0: want record woken";
    }
}
if rd32(m, 0x400974) != 0x999 {
    throw "r0: want request kept";
}
if m.read(0, 0x40075C) != 5 {
    throw "r0: want count kept";
}
print("r0 ok");

// R1: level 1 plants its single straddling entry.
clear_tables(m);
poke16(m, 0x400394, 1);
m.write_bytes(0, 0x4003BC, [0xFF]);
poke32(m, 0x400974, 0x999);
poke8(m, 0x40075C, 5);
call_12dfa(m, 0x29, 0x0D);
let tab1 = rd32(m, 0x1DEC0 + 4);
let r1 = rd32(m, 0x1F016);
if rd32(m, r1 + 0x3A) != rd32(m, tab1 + 2) {
    throw "r1: want entry pointer planted";
}
if m.read(0, r1 + 0x18) != 1 {
    throw "r1: want record live";
}
if m.read(0, r1 + 0x1A) != 3 {
    throw "r1: want record woken";
}
print("r1 ok");

// R2: a stale drive slot unplants through the sweep.
clear_tables(m);
poke16(m, 0x400394, 0);
poke32(m, 0x400974, 0x999);
poke8(m, 0x40075C, 5);
let stale = 0x400A9C + 7 * 0x56;
poke8(m, stale + 0x18, 1);
poke8(m, stale + 0x1E, 0);
let e2 = rd32(m, 0x1F0E2 + 1 * 4);
let e2b = m.read(0, e2);
poke8(m, stale + 0x1F, e2b);
poke8(m, stale + 0x19, m.read(0, e2 + 1));
poke16(m, stale + 0x52, 0x7F);
m.write_bytes(0, 0x4003BC, [0x01, 0xFF]);
poke32(m, 0x400974, stale);
poke32(m, 0x400978, 0x12345678);
call_12dfa(m, 0x7F, 0x7E);
if m.read(0, stale + 0x18) != 0 {
    throw "r2: want slot cleared";
}
if rd32(m, 0x400974) != 0 {
    throw "r2: want request cleared";
}
let want2 = 5;
if e2b == 6 {
    want2 = 4;
}
if m.read(0, 0x40075C) != want2 {
    throw "r2: want count ticked";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "r2: want queue shifted";
}
if m.read(0, e2) != 0 {
    throw "r2: want entry zeroed";
}
print("r2 ok");

// R3: a non-straddling class plants nothing.
clear_tables(m);
poke16(m, 0x400394, 1);
poke8(m, 0x40075C, 5);
let keep = 0x400A9C + 7 * 0x56;
poke8(m, keep + 0x18, 1);
poke16(m, keep + 0x52, 0x30);
poke16(m, keep + 0x54, 0x40);
call_12dfa(m, 0x7F, 0x7E);
if m.read(0, keep + 0x18) != 1 {
    throw "r3: want slot kept";
}
print("r3 ok");
