// diff_26e14.rhai - ROM-vs-C differential for the $26E14
// display cursor seeder. Stages the $4003AE page bit, the
// read page streams, and garbage over the write page,
// lays a trap return plus the long argument, sets pc to
// the entry, runs until the trap, then asserts the page
// register, the advanced cursors, and the replayed words.
// Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26e14.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every cell the
// leaf reads (the $4003AE word and the read page) plus
// garbage over every cell it writes (the $4003B0 word,
// the four cursors, and the write page). The stack sits
// at $401280 where CPU pushes round-trip; the trap cell
// holds $4AFC and run_until stops before executing it.
// $26E14 takes one long argument at 4(SP): the caller
// pushes the full $400000 word, and only the low 16 bits
// survive the shift. A fault mid-call throws out of
// run_until, and the exceptions assert below follows
// sight_1800f.rhai.
//
// NOTE (coverage): E0 reads low and writes high with an
// identity pack, stopping at the k=3 match; E1 reads high
// and writes low with a +$40 pack across the full 60,
// including one $C000-pen word; E2 pins the negative
// shift wrapping through the word. The C suite pins the
// same vectors in host tests; this script pins them
// against the ROM.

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

// Stage garbage in the $4003B0 word and the four cursors.
// Literals repeat the top consts: fn bodies cannot see them.
fn dirty(m) {
    poke16(m, 0x4003B0, 0x5A5A);
    poke32(m, 0x400402, 0xA5A5A5A5);
    poke32(m, 0x4003F6, 0xA5A5A5A5);
    poke32(m, 0x4003FE, 0xA5A5A5A5);
    poke32(m, 0x4003FA, 0xA5A5A5A5);
}

// Call the $26E14 entry with the long argument.
fn call_26e14(m, param) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401280 + 4, param);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x26E14);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "26e14");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// E0: ae 0 reads low, writes high, param 0, match at k=3.
dirty(m);
poke16(m, 0x4003AE, 0);
for k in 0..60 {
    poke16(m, 0xA02000 + k * 2, 0x2000 + k);
    poke16(m, 0xA02000 + 0x180 + k * 2, 3);
    poke16(m, 0xA02200 + k * 2, 0xAAAA);
    poke16(m, 0xA02200 + 0x180 + k * 2, 0xAAAA);
}
call_26e14(m, 0);
if rd16(m, 0x4003B0) != 8 {
    throw "e0: b0";
}
if rd32(m, 0x400402) != 0xA02388 {
    throw "e0: c402";
}
if rd32(m, 0x4003F6) != 0xA02208 {
    throw "e0: cf6";
}
if rd16(m, 0xA02200) != 0x2000 {
    throw "e0: first";
}
if rd16(m, 0xA02206) != 0x2003 {
    throw "e0: third";
}
if rd16(m, 0xA02386) != 3 {
    throw "e0: s3";
}
print("e0 ok");

// E1: ae 8 reads high, writes low, param 2, full 60.
dirty(m);
poke16(m, 0x4003AE, 8);
for k in 0..60 {
    poke16(m, 0xA02000 + k * 2, 0xAAAA);
    poke16(m, 0xA02000 + 0x180 + k * 2, 0xAAAA);
    if k == 5 {
        poke16(m, 0xA02200 + k * 2, 0xC123);
    } else {
        poke16(m, 0xA02200 + k * 2, 0x1000 + k);
    }
    poke16(m, 0xA02200 + 0x180 + k * 2, 0x7FFF);
}
call_26e14(m, 2);
if rd16(m, 0x4003B0) != 0 {
    throw "e1: b0";
}
if rd32(m, 0x4003F6) != 0xA02078 {
    throw "e1: cf6";
}
for k in 0..60 {
    let w = rd16(m, 0xA02200 + k * 2);
    let want = ((w + 64) & 0x3FFF) | (w & 0xC000);
    if rd16(m, 0xA02000 + k * 2) != want {
        throw "e1: word " + k;
    }
}
print("e1 ok");

// E2: ae 8, param -4 wraps through the word, match at k=0.
dirty(m);
poke16(m, 0x4003AE, 8);
for k in 0..60 {
    poke16(m, 0xA02200 + k * 2, 0x1000);
    poke16(m, 0xA02200 + 0x180 + k * 2, 0);
}
call_26e14(m, 0xFFFFFFFC);
if rd16(m, 0xA02000) != 0x0F80 {
    throw "e2: first";
}
if rd32(m, 0x4003F6) != 0xA02002 {
    throw "e2: cf6";
}
print("e2 ok");
