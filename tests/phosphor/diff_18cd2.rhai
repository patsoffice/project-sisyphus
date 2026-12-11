// diff_18cd2.rhai - ROM-vs-C differential for the $18CD2
// PRNG scatter and the $26CFA palette rebuild. $18CD2 takes
// two stack longs: the prologue pushes five registers
// (d2-d4/a2-a3), and it reads the count at sp+27 and the
// flavor at sp+31, so with a7 set straight at the frame the
// count long sits at stack+4 and the flavor long at
// stack+8. Only the low byte of each is read. Each case
// lays the trap, sets sr, a7, and pc, runs until the trap,
// then asserts. Throws on mismatch. A fault mid-call throws
// out of run_until, and the exceptions assert below follows
// sight_1800f.rhai.
//
// Arms: P0 scatters two records on an explicit flavor; P1
// runs flavor -1, which rebuilds the palette first and then
// rolls a rand(8) direction; P2 runs flavor -2, which rolls
// a rand(2) direction and leaves the palette alone; P3
// scatters nothing on a zero count.
//
// Every address comes out of the disassembly, not the host
// test's synthetic scratch: the rand state is the word at
// $4003A6 ($13AA2 inside the $13A98 generator), the scatter
// records start at $400A9C ($18CF0) at stride 10 ($18DB0),
// the count byte is $4003E2 ($18DBE), and the insert at
// $18E6C takes the queue at $4003BC and the spawn records
// at $4001DC ($18E7C, $18E82).
//
// The strided table read, which is what this differential
// exists to settle: $26CFA writes eight 32-byte palette
// records from $B00202 ($26CFE, five words then 22 at
// $26D3C), and for record i it reads three words at
// $20BB4 + i * 12. The stride is explicit at $26D0C:
// `mulsw #6,%d0` then `addw %d0,%d0` is i * 12, added to
// the hardcoded $20BB4 at $26D12. The fresh rand(2) bit per
// record picks between that group and the same group plus 6
// ($26D2C `addql #6,%a3`), so the odd table is not a
// separate table but the same group offset by one word
// triple. The C port's src = tab + i * 12 with
// ptab1 = ptab0 + 6 reproduces this exactly, and the live
// values below confirm it: the eight records read eight
// different groups, so a port that rebuilt every record
// from group 0 would fail P1 from pal1 on.
//
// Model divergence, investigated and left to the ROM: the
// palfire in tests/models/atl_model.py reads tab, tab+2 and
// tab+4 on every iteration, so it rebuilds all eight
// records from group 0 and never applies the stride. The
// disassembly decides, the C port already follows the ROM,
// and the model is the side that is simplified. The host
// test in tests/test_respawn.c does not catch it because
// its S1 vector asserts only the 0xAFFF/0xCFC0 head and
// stages ptab1 at ptab0 + 0x60 rather than the ROM's + 6.
//
// Not asserted here, deliberately: the $18E6C queue at
// $4003BC and the spawn records at $4001DC. For an unknown
// type byte such as the 0x2C this path plants, $1B12A
// leaves stack garbage in the six box words, which the port
// documents and zeroes instead (see sis_hitbox in
// src/slots.h), so the overlap test that chooses the insert
// slot runs on bytes the port does not reproduce by design.
// The insert consumes no rand and writes neither the
// records nor the palette nor the count, so every cell
// below is independent of it; pinning the insert belongs to
// a differential for $18E6C.
//
// Host vectors: tests/models/atl_model.py (P0/P1/P2/P3) and
// tests/test_respawn.c (S0/S1/S2/S3). The /tmp C probe runs
// the C port over these exact ROM-absolute bytes and prints
// host-identical values for every asserted cell.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_18cd2.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: each case re-pokes every fixture byte
// the routine reads. The stack sits at $401280; the trap
// cell holds $4AFC and run_until stops before executing it.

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

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Fill a span with one byte. The queue wants $FF and the
// record and palette blocks want zero, and the fixture has
// to re-lay all three per arm: the live arms share one
// machine's RAM while the C probe memsets between arms, so
// an arm that left the block before it in place would stop
// being comparable.
fn fill(m, addr, len, v) {
    let b = [];
    for i in 0..len {
        b.push(v & 0xFF);
    }
    m.write_bytes(0, addr, b);
}

// Shared fixture: the rand seed the host vectors use, a
// clear scatter block and palette block, an empty insert
// queue, cleared spawn records, and a cleared count byte.
fn stage_globals(m) {
    poke16(m, 0x4003A6, 0x1234);
    fill(m, 0x400A9C, 0x40, 0);
    fill(m, 0xB00202, 0x100, 0);
    fill(m, 0x4003BC, 31, 0xFF);
    fill(m, 0x4001DC, 434, 0);
    poke8(m, 0x4003E2, 0);
}

// Call $18CD2 with the count and flavor longs. The prologue
// pushes five registers and reads the low byte of each
// long, so they sit at stack+4 and stack+8.
fn call_18cd2(m, count, flavor) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401284, count);
    poke32(m, 0x401288, flavor);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x18CD2);
    m.run_until(0, 0x400160, 4000);
    check_clean(m, "18cd2");
}

// One scatter record: x, y, the two signed deltas, and the
// direction word.
fn want_rec(m, label, i, x, y, dx, dy, dir) {
    let r = 0x400A9C + i * 10;
    if rd16(m, r) != x {
        throw label + ": rec" + i + " want x " + x + " got " + rd16(m, r);
    }
    if rd16(m, r + 2) != y {
        throw label + ": rec" + i + " want y " + y + " got " + rd16(m, r + 2);
    }
    if rd16(m, r + 4) != dx {
        throw label + ": rec" + i + " want dx " + dx + " got " + rd16(m, r + 4);
    }
    if rd16(m, r + 6) != dy {
        throw label + ": rec" + i + " want dy " + dy + " got " + rd16(m, r + 6);
    }
    if rd16(m, r + 8) != dir {
        throw label + ": rec" + i + " want dir " + dir + " got " + rd16(m, r + 8);
    }
}

// One palette record: the fixed head pair plus the three
// words the strided table read supplies.
fn want_pal(m, label, i, w0, w1, w2) {
    let p = 0xB00202 + i * 0x20;
    if rd16(m, p) != 0xAFFF {
        throw label + ": pal" + i + " want head AFFF got " + rd16(m, p);
    }
    if rd16(m, p + 2) != 0xCFC0 {
        throw label + ": pal" + i + " want head CFC0 got " + rd16(m, p + 2);
    }
    if rd16(m, p + 4) != w0 {
        throw label + ": pal" + i + " want w0 " + w0 + " got " + rd16(m, p + 4);
    }
    if rd16(m, p + 6) != w1 {
        throw label + ": pal" + i + " want w1 " + w1 + " got " + rd16(m, p + 6);
    }
    if rd16(m, p + 8) != w2 {
        throw label + ": pal" + i + " want w2 " + w2 + " got " + rd16(m, p + 8);
    }
}

// Trap cell: illegal, never executed.
m.poke(0, 0x400160, 0x4A);
m.poke(0, 0x400161, 0xFC);

// P0: two records on explicit flavor 5. The direction word
// is the flavor shifted up 11, the same for both records,
// and the palette stays clear because the rebuild only runs
// on flavor -1.
stage_globals(m);
call_18cd2(m, 2, 5);
if m.read(0, 0x4003E2) != 2 {
    throw "p0: want count 2";
}
want_rec(m, "p0", 0, 0x0BD0, 0x0920, 0xFFDB, 0xFFCA, 0x2800);
want_rec(m, "p0", 1, 0x1030, 0x0460, 0x0029, 0xFFC2, 0x2800);
if rd16(m, 0x4003A6) != 0xA482 {
    throw "p0: want randst A482 got " + rd16(m, 0x4003A6);
}
if rd16(m, 0xB00202) != 0 {
    throw "p0: want palette untouched";
}
print("p0 ok");

// P1: flavor -1 rebuilds the palette first, so the eight
// records come off eight different table groups, and only
// then does the single scatter record roll its rand(8)
// direction. Every group below differs from group 0, which
// is what pins the 12-byte stride.
stage_globals(m);
call_18cd2(m, 1, 0xFFFFFFFF);
if m.read(0, 0x4003E2) != 1 {
    throw "p1: want count 1";
}
want_rec(m, "p1", 0, 0x11A0, 0x0590, 0x003F, 0x002B, 0x2000);
want_pal(m, "p1", 0, 0x400F, 0xF00F, 0xF55F);
want_pal(m, "p1", 1, 0x5F00, 0xAF00, 0xAF85);
want_pal(m, "p1", 2, 0x5F0F, 0xAF0F, 0xAF5F);
want_pal(m, "p1", 3, 0x5FFF, 0xAFFF, 0xCFFF);
want_pal(m, "p1", 4, 0x5FF8, 0xAFF8, 0xAFFB);
want_pal(m, "p1", 5, 0x580F, 0xF80F, 0xFB5F);
want_pal(m, "p1", 6, 0x50F0, 0xF0F0, 0xF5F5);
want_pal(m, "p1", 7, 0x50F8, 0xF0F8, 0xF5FB);
if rd16(m, 0x4003A6) != 0xFCB4 {
    throw "p1: want randst FCB4 got " + rd16(m, 0x4003A6);
}
print("p1 ok");

// P2: a negative flavor other than -1 rolls the direction
// out of rand(2) instead of rand(8) and skips the palette,
// so the record positions match P0's first record exactly
// (same seed, same four rolls) and only the direction word
// differs.
stage_globals(m);
call_18cd2(m, 1, 0xFFFFFFFE);
if m.read(0, 0x4003E2) != 1 {
    throw "p2: want count 1";
}
want_rec(m, "p2", 0, 0x0BD0, 0x0920, 0xFFDB, 0xFFCA, 0x0800);
if rd16(m, 0x4003A6) != 0xF629 {
    throw "p2: want randst F629 got " + rd16(m, 0x4003A6);
}
if rd16(m, 0xB00202) != 0 {
    throw "p2: want palette untouched";
}
print("p2 ok");

// P3: a zero count plants nothing, leaves the seed alone,
// and still writes the count byte.
stage_globals(m);
call_18cd2(m, 0, 5);
if m.read(0, 0x4003E2) != 0 {
    throw "p3: want count 0";
}
if rd16(m, 0x400A9C) != 0 {
    throw "p3: want records untouched";
}
if rd16(m, 0x4003A6) != 0x1234 {
    throw "p3: want seed kept got " + rd16(m, 0x4003A6);
}
print("p3 ok");
