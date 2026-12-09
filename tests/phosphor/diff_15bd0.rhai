// diff_15bd0.rhai - ROM-vs-C differential for the $15BD0
// slot kill (clear-only, grant-only, both). Pokes fixtures into
// work RAM, points the call at a link frame with a trap return,
// sets pc to the entry, runs until the trap, then asserts the
// mode clear, the queue splice, the award plants, and the flag
// bit. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_15bd0.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate. The stack
// and trap sit in work RAM at $4001xx where CPU pushes
// round-trip; the trap cell holds $4AFC and run_until stops
// before executing it. $15BD0 takes (slot long, grant byte,
// clear byte) on a moveml-only frame, so with a7 at the entry
// SP the slot long lives at +4, the grant byte at +11, and
// the clear byte at +15. A fault mid-call throws out of
// run_until. Sound delivery stays host-tested: the clear
// path ($18F46) and the grant path ($285B0 via $28608) make
// no sound calls, verified against the disassembly, so these
// scripts assert registers and RAM only. The queue table at
// $1F0E2 is ROM: entries 0-30 point at zeroed work-RAM
// records, so the clear fixture pokes a (bank 2, id) record
// in place. The t2/t3 award tables are ROM: their idx-3
// entries are read live.

const TRAP = 0x400160;
const STK = 0x400190;
const BASE0 = 0x400018;
const COUNT = 0x400396;
const FLAG = 0x40039C;
const QUEUE = 0x4003BC;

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

// Call the $15BD0 entry with (slot, grant, clear).
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_15bd0(m, slot, grant, clear) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    m.poke(0, 0x400190 + 11, grant);
    m.poke(0, 0x400190 + 15, clear);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x15BD0);
    m.run_until(0, 0x400160, 8);
    check_clean(m, "15bd0");
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// Live award words: t2 idx 3 is 1000, t3 idx 3 is 140202.
// The queue index table is ROM with work-RAM records: entry 5
// points into the $4001DC record block, read live.
let t2v = rd16(m, 0x23CD4 + 6);
let t3v = rd32(m, 0x23CF6 + 12);
let rec5 = rd32(m, 0x1F0E2 + 20);
print("t2v=" + t2v + " t3v=" + t3v + " rec5=" + rec5);

// Shared slot setup: three zeroed slots, then the per-case
// mode and id bytes. The count word and the flag byte are
// re-poked per case.
fn slot_setup(m) {
    poke32(m, 0x400018, 0);
    poke32(m, 0x400018 + 4, 0);
    poke32(m, 0x400018 + 0xBC, 0);
    poke32(m, 0x400018 + 0xD4, 0);
    m.poke(0, 0x400018 + 0x18, 0);
    m.poke(0, 0x400018 + 0x19, 0);
    poke32(m, 0x400018 + 0xE2, 0);
    poke32(m, 0x400018 + 0xE2 + 4, 0);
    poke32(m, 0x400018 + 0xE2 + 0xBC, 0);
    poke32(m, 0x400018 + 0xE2 + 0xD4, 0);
    m.poke(0, 0x400018 + 0xE2 + 0x18, 0);
    m.poke(0, 0x400018 + 0xE2 + 0x19, 0);
    poke32(m, 0x400018 + 0xE2 * 2, 0);
    poke32(m, 0x400018 + 0xE2 * 2 + 4, 0);
    poke32(m, 0x400018 + 0xE2 * 2 + 0xBC, 0);
    poke32(m, 0x400018 + 0xE2 * 2 + 0xD4, 0);
    m.poke(0, 0x400018 + 0xE2 * 2 + 0x18, 0);
    m.poke(0, 0x400018 + 0xE2 * 2 + 0x19, 0);
    m.poke(0, 0x40039C, 0);
}

// Clear-only: the subject mode zeroes and the (2, id)
// queue entry splices out; no award runs and the flag
// stays clean.
slot_setup(m);
poke16(m, COUNT, 0);
m.poke(0, BASE0 + 0x18, 1);
m.poke(0, BASE0 + 0x19, 7);
m.poke(0, QUEUE, 5);
m.poke(0, QUEUE + 1, 0xFF);
m.poke(0, rec5, 2);
m.poke(0, rec5 + 1, 7);
call_15bd0(m, BASE0, 0, 1);
if m.read(0, BASE0 + 0x18) != 0 {
    throw "clear: subject mode not cleared";
}
if m.read(0, rec5) != 0 {
    throw "clear: record head not zeroed";
}
if m.read(0, QUEUE) != 0xFF {
    throw "clear: queue not spliced";
}
if m.read(0, FLAG) != 0 {
    throw "clear: flag touched with no grant";
}
if rd32(m, BASE0 + 0xBC) != 0 {
    throw "clear: score written with no grant";
}
print("clear-only ok");

// Grant-only: the three-slot loop awards index 3 to the
// live non-mode-2 slot only, planting the score, the t3
// long, the status bytes, and the id flag bit.
slot_setup(m);
poke16(m, COUNT, 3);
m.poke(0, BASE0 + 0x18, 1);
m.poke(0, BASE0 + 0x19, 5);
m.poke(0, BASE0 + 0xE2 + 0x18, 2);
m.poke(0, BASE0 + 0xE2 + 0x19, 2);
m.poke(0, BASE0 + 0xE2 * 2 + 0x18, 0);
call_15bd0(m, BASE0, 1, 0);
if m.read(0, BASE0 + 0x18) != 1 {
    throw "grant: subject mode touched with no clear";
}
if rd32(m, BASE0 + 0xBC) != t2v {
    throw "grant: score wrong";
}
if rd32(m, BASE0 + 0xD4) != t3v {
    throw "grant: addr wrong";
}
if m.read(0, BASE0 + 0x68) != 0 || m.read(0, BASE0 + 0x69) != 0xFF ||
   m.read(0, BASE0 + 0x70) != 0 || m.read(0, BASE0 + 0xD8) != 1 {
    throw "grant: status bytes wrong";
}
if m.read(0, FLAG) != 0x20 {
    throw "grant: flag wrong";
}
if rd32(m, BASE0 + 0xE2 + 0xBC) != 0 || rd32(m, BASE0 + 0xE2 * 2 + 0xBC) != 0 {
    throw "grant: skipped slots written";
}
print("grant-only ok");

// Both: the subject clears and unqueues while the second
// live slot takes the award; the cleared subject sits the
// grant loop out.
slot_setup(m);
poke16(m, COUNT, 3);
m.poke(0, BASE0 + 0x18, 1);
m.poke(0, BASE0 + 0x19, 7);
m.poke(0, QUEUE, 5);
m.poke(0, QUEUE + 1, 0xFF);
m.poke(0, rec5, 2);
m.poke(0, rec5 + 1, 7);
m.poke(0, BASE0 + 0xE2 + 0x18, 1);
m.poke(0, BASE0 + 0xE2 + 0x19, 3);
m.poke(0, BASE0 + 0xE2 * 2 + 0x18, 2);
call_15bd0(m, BASE0, 1, 1);
if m.read(0, BASE0 + 0x18) != 0 {
    throw "both: subject mode not cleared";
}
if m.read(0, rec5) != 0 || m.read(0, QUEUE) != 0xFF {
    throw "both: queue not spliced";
}
if rd32(m, BASE0 + 0xBC) != 0 {
    throw "both: cleared subject awarded";
}
if rd32(m, BASE0 + 0xE2 + 0xBC) != t2v {
    throw "both: second slot score wrong";
}
if rd32(m, BASE0 + 0xE2 + 0xD4) != t3v {
    throw "both: second slot addr wrong";
}
if m.read(0, FLAG) != 0x08 {
    throw "both: flag wrong";
}
if rd32(m, BASE0 + 0xE2 * 2 + 0xBC) != 0 {
    throw "both: mode-2 slot written";
}
print("both ok");
