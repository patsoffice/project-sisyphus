// diff_12d46.rhai - ROM-vs-C differential for the $12D46
// record planter. Pokes the +0x18 status bytes of the 25
// live records, lays a trap return plus the pointer
// argument, sets pc to the entry, runs until the trap,
// then asserts the planted record fields, or their
// silence when the table is full. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12d46.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes all 25 status
// bytes, so every case is deterministic whatever the
// reset state holds. The stack sits at $401280 (the entry
// saves D2 and stages the recctl call on it); the trap
// cell holds $4AFC and run_until stops before executing
// it. $12D46 takes one long argument at 4(SP): the pointer
// the sub-0 plant stores. D0 is not asserted: the entry
// returns the recctl residue on the hit path and -1 on a
// miss, both dead at the only caller $12FD0, so the C port
// is void like sis_recctl and the script pins memory
// only. A fault mid-call throws out of run_until, and the
// exceptions assert below follows sight_1800f.rhai.

fn poke8(m, addr, v) {
    m.write_bytes(0, addr, [v & 0xFF]);
}

fn poke32(m, addr, v) {
    m.write_bytes(0, addr, [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF]);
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

// Poke the +0x18 bytes of all 25 records, clearing only
// the keep-th. Literals repeat the top consts: fn bodies
// cannot see script-level consts.
fn stage(m, keep) {
    for k in 0..25 {
        let rec = rd32(m, 0x1F016 + k * 4);
        if k == keep {
            poke8(m, rec + 0x18, 0);
        } else {
            poke8(m, rec + 0x18, 1);
        }
    }
}

// Call the $12D46 entry with the pointer argument.
fn call_12d46(m, ptr) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401280 + 4, ptr);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x12D46);
    m.run_until(0, 0x400160, 60);
    check_clean(m, "12d46");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// G0: a clear record plants through sub 0.
stage(m, 2);
call_12d46(m, 0x1D854);
let g0 = rd32(m, 0x1F016 + 2 * 4);
if rd32(m, g0 + 0x3A) != 0x1D854 {
    throw "g0: want ptr 1D854";
}
if m.read(0, g0 + 0x1A) != 3 {
    throw "g0: want mode 3";
}
if m.read(0, g0 + 0x18) != 1 {
    throw "g0: want status 1";
}
print("g0 ok");

// G1: a full table leaves the records alone.
for k in 0..25 {
    let rec = rd32(m, 0x1F016 + k * 4);
    poke8(m, rec + 0x18, 2);
}
poke32(m, rd32(m, 0x1F016) + 0x3A, 0x12345678);
call_12d46(m, 0x1D854);
if rd32(m, rd32(m, 0x1F016) + 0x3A) != 0x12345678 {
    throw "g1: want ptr kept";
}
if m.read(0, rd32(m, 0x1F016) + 0x18) != 2 {
    throw "g1: want status kept";
}
print("g1 ok");
