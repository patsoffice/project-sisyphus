// diff_12f44.rhai - ROM-vs-C differential for the $12F44
// record control. Stages a scratch record plus the
// request and counter cells, lays a trap return with the
// record, sub-op, and pointer longs, sets pc to the
// entry, runs until the trap, then asserts the plant or
// the unplant. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12f44.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every byte and
// long the routine reads. The sub-1 unqueue leg runs
// through the hardcoded $4003BC queue and the live
// $1F0E2 entry table, so the hit case peeks the table
// head and stages the record to match it, while the
// miss and exempt cases consult table entry 1 with a
// guaranteed-mismatching id. $12F44 takes the record,
// the sub-op, and the pointer. The stack sits at
// $401280; the trap cell holds $4AFC and run_until stops
// before executing it. A fault mid-call throws out of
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

fn rd32(m, addr) {
    (m.read(0, addr) << 24) | (m.read(0, addr + 1) << 16) |
    (m.read(0, addr + 2) << 8) | m.read(0, addr + 3)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Call the $12F44 entry with record, sub-op, and pointer.
fn call_12f44(m, rec, sub, ptr) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, rec);
    poke32(m, 0x401288, sub);
    poke32(m, 0x40128C, ptr);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x12F44);
    m.run_until(0, 0x400160, 300);
    check_clean(m, "12f44");
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// R0: sub 0 plants the pointer and wakes the record.
poke32(m, 0x400800 + 0x3A, 0);
poke8(m, 0x400800 + 0x1A, 0);
poke8(m, 0x400800 + 0x18, 0);
call_12f44(m, 0x400800, 0, 0x1D854);
if rd32(m, 0x400800 + 0x3A) != 0x1D854 {
    throw "r0: want pointer planted";
}
if m.read(0, 0x400800 + 0x1A) != 3 {
    throw "r0: want mode set";
}
if m.read(0, 0x400800 + 0x18) != 1 {
    throw "r0: want status set";
}
print("r0 ok");

// R2: sub 1 with a queue miss ticks the count.
let e1 = rd32(m, 0x1F0E2 + 4);
let e1v = rd32(m, e1);
poke8(m, 0x400800 + 0x18, 1);
poke8(m, 0x400800 + 0x1A, 1);
poke8(m, 0x400800 + 0x1E, 0);
poke8(m, 0x400800 + 0x1F, 6);
poke8(m, 0x400800 + 0x19, (m.read(0, e1 + 1) + 1) & 0xFF);
poke32(m, 0x400974, 0x999);
poke8(m, 0x40075C, 5);
m.write_bytes(0, 0x4003BC, [0x01, 0xFF]);
call_12f44(m, 0x400800, 1, 0);
if rd32(m, 0x400974) != 0x999 {
    throw "r2: want request kept";
}
if m.read(0, 0x40075C) != 4 {
    throw "r2: want count ticked";
}
if m.read(0, 0x400800 + 0x18) != 0 {
    throw "r2: want status cleared";
}
if m.read(0, 0x4003BC) != 0x01 {
    throw "r2: want queue kept";
}
if rd32(m, e1) != e1v {
    throw "r2: want entry kept";
}
print("r2 ok");

// R3: the exempt record skips a hittable queue.
poke8(m, 0x400800 + 0x18, 1);
poke8(m, 0x400800 + 0x1A, 1);
poke8(m, 0x400800 + 0x1E, 1);
poke8(m, 0x400800 + 0x1F, m.read(0, e1));
poke8(m, 0x400800 + 0x19, m.read(0, e1 + 1));
poke32(m, 0x400974, 0x999);
poke8(m, 0x40075C, 5);
m.write_bytes(0, 0x4003BC, [0x01, 0xFF]);
call_12f44(m, 0x400800, 1, 0);
if m.read(0, 0x400800 + 0x18) != 0 {
    throw "r3: want status cleared";
}
if m.read(0, 0x4003BC) != 0x01 {
    throw "r3: want queue kept";
}
if rd32(m, e1) != e1v {
    throw "r3: want entry kept";
}
print("r3 ok");

// R1: sub 1 clears the named request and unqueues.
let e0 = rd32(m, 0x1F0E2);
let e0b = m.read(0, e0);
let want1 = 5;
if e0b == 6 {
    want1 = 4;
}
poke8(m, 0x400800 + 0x18, 1);
poke8(m, 0x400800 + 0x1A, 1);
poke8(m, 0x400800 + 0x1E, 0);
poke8(m, 0x400800 + 0x1F, e0b);
poke8(m, 0x400800 + 0x19, m.read(0, e0 + 1));
poke32(m, 0x400974, 0x400800);
poke32(m, 0x400978, 0x12345678);
poke8(m, 0x40075C, 5);
m.write_bytes(0, 0x4003BC, [0x00, 0xFF]);
call_12f44(m, 0x400800, 1, 0);
if rd32(m, 0x400974) != 0 {
    throw "r1: want request cleared";
}
if rd32(m, 0x400978) != 0 {
    throw "r1: want request tail cleared";
}
if m.read(0, 0x40075C) != want1 {
    throw "r1: want count ticked";
}
if m.read(0, 0x400800 + 0x18) != 0 {
    throw "r1: want status cleared";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "r1: want queue shifted";
}
if m.read(0, e0) != 0 {
    throw "r1: want entry zeroed";
}
print("r1 ok");

// R4: sub 5 leaves the record alone.
poke8(m, 0x400800 + 0x18, 1);
poke8(m, 0x400800 + 0x1A, 1);
call_12f44(m, 0x400800, 5, 0);
if m.read(0, 0x400800 + 0x18) != 1 {
    throw "r4: want status kept";
}
print("r4 ok");

// R5: negative sub leaves the record alone.
poke8(m, 0x400800 + 0x18, 1);
call_12f44(m, 0x400800, 0xFFFFFFFF, 0);
if m.read(0, 0x400800 + 0x18) != 1 {
    throw "r5: want status kept";
}
print("r5 ok");
