// diff_bab2.rhai - ROM-vs-C differential for the $1BAB2
// position sync plus height walker. Pokes a scratch slot,
// the quantize cells, and a work-RAM walk table, lays a
// trap return plus the slot argument, sets pc to the
// entry, and asserts the publish words, the quantize
// outputs, and the $401C28 cache. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_bab2.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The
// stack sits at $401280, below $40200 where CPU pushes
// round-trip and clear of the live slots: the nested
// $1CABA register save reaches about $80 below the call
// SP, and the default $400190 would land that frame
// inside the live player slot and clobber the record
// class mid-walk (see diff_17934.rhai). The trap cell
// holds $4AFC with run_until stopping before executing
// it. $1BAB2 takes the slot long at (SP+4): it publishes
// slot +$0C/+$10/+$14 to $400690/$400692/$400694, runs
// $1BB50, and rebuilds through $1CABA only when the tile
// indices $400696/$400698 moved. A fault mid-call throws
// out of run_until, and the exceptions assert below
// follows sight_1800f.rhai. The walk reads the fixed ROM
// tables and the live level binding, so the script
// redirects the binding at $400474 to a scratch table
// and points that table at a scratch bit record plus a
// scratch T65A cell: every case re-pokes each byte the
// routine reads.
//
// Regime: the fresh machine leaves the level binding at
// 0, so the script points it at the scratch table; the
// const path (w=$F123) lands four $E3 words in the head
// block with the later blocks zero-filled, and the mid
// path (w=$1000) lands $C0 then three $BF words, both
// mirroring the C P1 vectors over the same tables.
// Expected plants come from the /tmp fresh-machine
// harness running the C port over the staged ROM bytes,
// which the live ROM run here confirms. The host suite
// pins the same decisions on synthetic fixtures.

const TRAP = 0x400160;
const STK = 0x401280;
const SLOT = 0x400800;
const PI = 0x400C00;
const TSCR = 0x400B00;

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

// Call the $1BAB2 entry with the slot long.
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_bab2(m, slot) {
    poke32(m, 0x401280, 0x400160);
    poke32(m, 0x401280 + 4, slot);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x1BAB2);
    m.run_until(0, 0x400160, 50);
    check_clean(m, "bab2");
}

// Scratch walk frame: extent bound, pi binding with the
// given smax, T65A pointer with the given w cell, and a
// fixed video chain word. Mirrors the diff_caba setup:
// G696=0 plus G698=$14 give s=0, so the head block takes
// the w path and the later blocks zero-fill.
fn poke_walk(m, smax, w0) {
    poke16(m, 0x400478, 0x100);
    poke32(m, 0x400474, 0x400C00);
    poke32(m, 0x400C00, 0x400D00);
    poke16(m, 0x400C00 + 0x18, smax);
    poke32(m, 0x40065A, 0x400B00);
    poke32(m, 0xA00066, 0x12345678);
    poke16(m, 0x400B00 + 0x2CE, w0);
}

fn zero_cache(m) {
    m.write_bytes(0, 0x401C28, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
    m.write_bytes(0, 0x401C28 + 32, [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]);
}

fn poke_slot(m, x, y, z) {
    poke16(m, 0x400800 + 0x0C, x);
    poke16(m, 0x400800 + 0x10, y);
    poke16(m, 0x400800 + 0x14, z);
}

fn poke_indices(m, tx, ty) {
    poke16(m, 0x400696, tx);
    poke16(m, 0x400698, ty);
}

fn check_out(m, base, w0, w1, w2, w3, label) {
    let want = [w0, w1, w2, w3];
    for i in 0..4 {
        let got = rd16(m, base + i * 2);
        if got != want[i] {
            throw label + " word " + i + ": want " + want[i] +
                " got " + got;
        }
    }
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// No-motion plant: slot $80/$80 quantizes to tx=16 and
// ty=16, which matches the seeded indices, so the call
// publishes plus quantizes and leaves the cache alone.
poke_walk(m, 1, 0xF123);
zero_cache(m);
poke_slot(m, 0x0080, 0x0080, 0x0040);
poke_indices(m, 16, 16);
call_bab2(m, SLOT);
if rd16(m, 0x400690) != 0x80 {
    throw "N: want G690 80";
}
if rd16(m, 0x400692) != 0x80 {
    throw "N: want G692 80";
}
if rd16(m, 0x400694) != 0x40 {
    throw "N: want G694 40";
}
if rd16(m, 0x40069E) != 0 {
    throw "N: want fx 0";
}
if rd16(m, 0x4006A0) != 0 {
    throw "N: want fy 0";
}
if rd16(m, 0x400696) != 16 {
    throw "N: want tx 16";
}
if rd16(m, 0x400698) != 16 {
    throw "N: want ty 16";
}
if rd16(m, 0x4006A2) != 1 {
    throw "N: want slope 1";
}
check_out(m, 0x401C28, 0, 0, 0, 0, "N o0");
check_out(m, 0x401C38, 0, 0, 0, 0, "N o1");
check_out(m, 0x401C30, 0, 0, 0, 0, "N o2");
check_out(m, 0x401C40, 0, 0, 0, 0, "N o3");
print("publish ok");

// Motion plant: slot 4/$A4 quantizes to tx=0 and
// ty=$14, which differs from the seeded 16/16, so the
// call rebuilds and the head block takes the const fill.
poke_walk(m, 1, 0xF123);
zero_cache(m);
poke_slot(m, 0x0004, 0x00A4, 0x0030);
poke_indices(m, 16, 16);
call_bab2(m, SLOT);
if rd16(m, 0x400690) != 4 {
    throw "M1: want G690 4";
}
if rd16(m, 0x400692) != 0xA4 {
    throw "M1: want G692 A4";
}
if rd16(m, 0x400694) != 0x30 {
    throw "M1: want G694 30";
}
if rd16(m, 0x40069E) != 4 {
    throw "M1: want fx 4";
}
if rd16(m, 0x4006A0) != 4 {
    throw "M1: want fy 4";
}
if rd16(m, 0x400696) != 0 {
    throw "M1: want tx 0";
}
if rd16(m, 0x400698) != 0x14 {
    throw "M1: want ty 14";
}
if rd16(m, 0x4006A2) != 1 {
    throw "M1: want slope 1";
}
check_out(m, 0x401C28, 0xE3, 0xE3, 0xE3, 0xE3, "M1 o0");
check_out(m, 0x401C38, 0, 0, 0, 0, "M1 o1");
check_out(m, 0x401C30, 0, 0, 0, 0, "M1 o2");
check_out(m, 0x401C40, 0, 0, 0, 0, "M1 o3");
print("const ok");

// Second motion plant: the same slot values quantize to
// 0/$14 again, while the indices are re-seeded to 16/16
// so they differ and the call rebuilds down the mid path.
poke_walk(m, 1, 0x1000);
zero_cache(m);
poke_slot(m, 0x0004, 0x00A4, 0x0030);
poke_indices(m, 16, 16);
call_bab2(m, SLOT);
if rd16(m, 0x400690) != 4 {
    throw "M2: want G690 4";
}
if rd16(m, 0x400692) != 0xA4 {
    throw "M2: want G692 A4";
}
if rd16(m, 0x400694) != 0x30 {
    throw "M2: want G694 30";
}
if rd16(m, 0x400696) != 0 {
    throw "M2: want tx 0";
}
if rd16(m, 0x400698) != 0x14 {
    throw "M2: want ty 14";
}
check_out(m, 0x401C28, 0xC0, 0xBF, 0xBF, 0xBF, "M2 o0");
check_out(m, 0x401C38, 0, 0, 0, 0, "M2 o1");
check_out(m, 0x401C30, 0, 0, 0, 0, "M2 o2");
check_out(m, 0x401C40, 0, 0, 0, 0, "M2 o3");
print("mid ok");

print("bab2 ok: publish, const, mid");
