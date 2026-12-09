// diff_cd00.rhai - ROM-vs-C differential for the $1CD00
// plane projection entry. Pokes a fixture into work RAM,
// lays a link frame with a trap return, sets pc to the
// entry, runs until the trap, then asserts registers and
// memory. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_cd00.rhai \
//     --machine marblemadness <roms>
//
// The machine `m` is pre-bound by --machine. No boot is
// needed or wanted: reset RAM is the clean slate and each
// routine touches only its fixture, the stack, and live
// globals. The stack sits below $40200 where CPU pushes
// round-trip; the trap cell holds $4AFC and run_until
// stops before executing it. $1CD00 takes the slot long
// at (A6+8), the record-list long at (A6+12), and the
// flag byte at (A6+19). A fault mid-call throws out of
// run_until, and the exceptions assert below follows
// sight_1800f.rhai. Sound delivery through the low-RAM
// $23C handler is out of scope here: these scripts assert
// registers and RAM only, and the C sound latch stays
// host-tested.
//
// NOTE (coverage): the flag -1 exit, bounds miss,
// negate, project, gate-negate, kill clear, empty
// queue, queue splice (f5b), and grant award (f5c)
// cases are covered here. The splice goes through the
// $18F46 scan against the $1F0E2 ROM table ($400222
// for queue byte 5, read live); the award runs the
// $15BD0 grant loop over the live $400018 record with
// the t2/t3 ROM tables read live at $23CD4/$23CF6.
// Sound latch effects stay host-tested.

const TRAP = 0x400160;
const STK = 0x400190;
const SLOT = 0x400800;
const RECL = 0x400900;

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

fn rd16(m, addr) {
    (m.read(0, addr) << 8) | m.read(0, addr + 1)
}

fn check_clean(m, label) {
    if m.exceptions(-1, false, 32).len() != 0 {
        throw label + ": exceptions taken during call";
    }
}

// Call the $1CD00 entry with (slot, reclist, flag).
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_cd00(m, slot, rec, flag) {
    poke32(m, 0x400190, 0x400160);
    poke32(m, 0x400190 + 4, slot);
    poke32(m, 0x400190 + 8, rec);
    m.poke(0, 0x400190 + 15, flag);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x400190);
    m.set_reg(0, "pc", 0x1CD00);
    m.run_until(0, 0x400160, 7);
    check_clean(m, "cd00");
    m.regs(0)["D0"]
}

// Trap cell: illegal, never executed.
m.poke(0, TRAP, 0x4A);
m.poke(0, TRAP + 1, 0xFC);

// F0: flag -1 exits at once with D0 0 and no writes.
poke32(m, SLOT, 0x12345678);
if call_cd00(m, SLOT, RECL, 0xFF) != 0 {
    throw "f0: want D0 0";
}
if rd32(m, SLOT) != 0x12345678 {
    throw "f0: slot touched";
}
print("flag -1 ok");

// F1: bounds miss on both checks, returns 0 with no
// writes. Flag 0 indexes one $24C5E box (s9 in -8..8,
// s10 in -4..36, s21 in -16..32); the sVars sit at
// 208/200, above every bound. G68x are word reads, so
// the long pokes carry the -200 in the high word.
poke32(m, SLOT, 0);
poke32(m, SLOT + 4, 0);
poke32(m, SLOT + 8, 0);
poke32(m, RECL + 0x0C, 0);
poke32(m, RECL + 0x10, 0);
poke32(m, RECL + 0x14, 0);
poke16(m, 0x400690, 0xFF38);
poke16(m, 0x400692, 0xFF38);
poke16(m, 0x400694, 0xFF38);
poke32(m, 0x400684, 0xFF380000);
poke32(m, 0x400688, 0xFF380000);
poke32(m, 0x40068C, 0xFF380000);
if call_cd00(m, SLOT, RECL, 0) != 0 {
    throw "f1: want D0 0";
}
if rd32(m, SLOT) != 0 || rd32(m, SLOT + 4) != 0 || rd32(m, SLOT + 8) != 0 {
    throw "f1: slot written on miss";
}
print("bounds miss ok");

// F2: match, negate and publish, returns 0. The sVars
// hit the flag-0 box with s11 = 3, so the dots are 0
// and 768, both under the 0x400 fold. G68x are word
// reads, so the longs carry the words in the high half
// and the publish reads back whole.
poke32(m, SLOT, 5);
poke32(m, SLOT + 4, 6);
poke32(m, SLOT + 8, 7);
poke16(m, 0x400690, 8);
poke16(m, 0x400692, 8);
poke16(m, 0x400694, 0);
poke32(m, 0x400684, 0x00050000);
poke32(m, 0x400688, 0x00080000);
poke32(m, 0x40068C, 0x00000000);
if call_cd00(m, SLOT, RECL, 0) != 0 {
    throw "f2: want D0 0";
}
if rd32(m, SLOT) != 0xFFFFFFFB || rd32(m, SLOT + 4) != 0xFFFFFFFA ||
   rd32(m, SLOT + 8) != 0xFFFFFFF9 {
    throw "f2: slot not negated";
}
if rd32(m, SLOT + 0x0C) != 0x00050000 || rd32(m, SLOT + 0x10) != 0x00080000 ||
   rd32(m, SLOT + 0x14) != 0x00000000 {
    throw "f2: publish wrong";
}
print("negate ok");

// F3: match, project, loop ends on the single entry. The
// sVars hit the flag-0 box (local_6 256 after the
// terminator adjust, other words zero) with s11 = s12 =
// 4, so the dots are 0 and exactly 1024: the fold is
// strict, taking the project arm with factor 32.
poke32(m, SLOT, 0x1000);
poke32(m, SLOT + 4, 0x2000);
poke32(m, SLOT + 8, 0x3000);
poke16(m, 0x400690, 8);
poke16(m, 0x400692, 8);
poke16(m, 0x400694, 0);
poke32(m, 0x400684, 0x00040000);
poke32(m, 0x400688, 0x00040000);
poke32(m, 0x40068C, 0x00000000);
if call_cd00(m, SLOT, RECL, 0) != 0 {
    throw "f3: want D0 0";
}
if rd32(m, SLOT + 0x0C) != 0x00040000 || rd32(m, SLOT + 0x10) != 0x00040000 ||
   rd32(m, SLOT + 0x14) != 0x00000000 {
    throw "f3: publish wrong";
}
if rd32(m, SLOT) != 0xFFFFF000 || rd32(m, SLOT + 4) != 0x00002000 ||
   rd32(m, SLOT + 8) != 0x00003000 {
    throw "f3: project wrong";
}
print("project ok");

// F4: match, small delta folds to negate. Same match as
// f2 with the slot +0x36 class set, so the kill gate
// takes its first arm (+0x36 == 2) without reading the
// delta. Negates and publishes, returns 0.
poke32(m, SLOT, 5);
poke32(m, SLOT + 4, 6);
poke32(m, SLOT + 8, 7);
poke16(m, 0x400690, 0);
poke16(m, 0x400692, 0);
poke16(m, 0x400694, 0);
poke32(m, 0x400684, 0x00080000);
poke32(m, 0x400688, 0x00080000);
poke32(m, 0x40068C, 0x00000000);
poke32(m, SLOT + 0x14, 0x100);
poke32(m, SLOT + 0x2A, 0x100);
m.poke(0, SLOT + 0x36, 2);
if call_cd00(m, SLOT, RECL, 0) != 0 {
    throw "f4: want D0 0";
}
if rd32(m, SLOT) != 0xFFFFFFFB {
    throw "f4: slot not negated";
}
if rd32(m, SLOT + 0x0C) != 0x00080000 {
    throw "f4: publish wrong";
}
print("gate-negate ok");

// F4b: kill gate takes the clear arm. The single box
// matches with s11 = 0, so both dots are 0 and the gate
// skips the negate: the death sound plays, the nested
// $15BD0 clear runs with the queue pre-marked empty and
// the record loop bound at zero. Latch effects stay
// host-tested.
poke32(m, SLOT, 5);
poke32(m, SLOT + 4, 6);
poke32(m, SLOT + 8, 7);
poke32(m, SLOT + 0x14, 0x00300000);
poke32(m, SLOT + 0x2A, 0);
m.poke(0, SLOT + 0x36, 2);
m.poke(0, SLOT + 0x19, 0);
poke16(m, 0x400690, 8);
poke16(m, 0x400692, 8);
poke16(m, 0x400694, 0);
poke32(m, 0x400684, 0x00080000);
poke32(m, 0x400688, 0x00080000);
poke32(m, 0x40068C, 0x00000000);
poke16(m, 0x400394, 5);
poke16(m, 0x400396, 0);
m.poke(0, 0x4003BC, 0xFF);
if call_cd00(m, SLOT, RECL, 0) != 1 {
    throw "f4b: want D0 1";
}
if m.read(0, SLOT + 0x18) != 0 {
    throw "f4b: slot mode not cleared";
}
print("kill clear ok");

// F5: same kill with the queue pre-marked empty. The
// $18F46 scan exits on the marker without splicing,
// so the queue byte survives the call.
poke32(m, SLOT, 5);
poke32(m, SLOT + 4, 6);
poke32(m, SLOT + 8, 7);
poke32(m, SLOT + 0x14, 0x00300000);
poke32(m, SLOT + 0x2A, 0);
m.poke(0, SLOT + 0x36, 2);
m.poke(0, SLOT + 0x19, 0);
poke16(m, 0x400690, 8);
poke16(m, 0x400692, 8);
poke16(m, 0x400694, 0);
poke32(m, 0x400684, 0x00080000);
poke32(m, 0x400688, 0x00080000);
poke32(m, 0x40068C, 0x00000000);
poke16(m, 0x400394, 5);
poke16(m, 0x400396, 0);
m.poke(0, 0x4003BC, 0xFF);
if call_cd00(m, SLOT, RECL, 0) != 1 {
    throw "f5: want D0 1";
}
if m.read(0, SLOT + 0x18) != 0 {
    throw "f5: slot mode not cleared";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "f5: queue spliced on empty mark";
}
print("kill empty-queue ok");

// F5b: kill with a live queue entry. The $18F46 scan
// indexes the $1F0E2 ROM table with the queue byte:
// entry 5 is the RAM record at $400222 (read live), so
// poking its head to (2, 20) with slot id 20 splices
// it out and zeroes the head. CNT396 stays 0, so no
// grant awards fire.
poke32(m, SLOT, 5);
poke32(m, SLOT + 4, 6);
poke32(m, SLOT + 8, 7);
poke32(m, SLOT + 0x14, 0x00300000);
poke32(m, SLOT + 0x2A, 0);
m.poke(0, SLOT + 0x36, 2);
m.poke(0, SLOT + 0x19, 20);
poke32(m, RECL + 0x0C, 0);
poke32(m, RECL + 0x10, 0);
poke32(m, RECL + 0x14, 0);
poke16(m, 0x400690, 8);
poke16(m, 0x400692, 8);
poke16(m, 0x400694, 0);
poke32(m, 0x400684, 0x00080000);
poke32(m, 0x400688, 0x00080000);
poke32(m, 0x40068C, 0x00000000);
poke16(m, 0x400394, 5);
poke16(m, 0x400396, 0);
m.poke(0, 0x4003BC, 5);
m.poke(0, 0x4003BC + 1, 0xFF);
m.poke(0, 0x400222, 2);
m.poke(0, 0x400222 + 1, 20);
if call_cd00(m, SLOT, RECL, 0) != 1 {
    throw "f5b: want D0 1";
}
if m.read(0, SLOT + 0x18) != 0 {
    throw "f5b: slot mode not cleared";
}
if m.read(0, 0x4003BC) != 0xFF {
    throw "f5b: queue not spliced";
}
if m.read(0, 0x400222) != 0 {
    throw "f5b: entry head not zeroed";
}
print("kill splice ok");

// F5c: kill with one grant award. CNT396 at $400396 is
// 1, so the $15BD0 grant loop visits the live base
// record at $400018: mode 1 is live (not 0 or 2), so
// index 3 is awarded. The t2/t3 tables are ROM: their
// idx-3 entries are read live, as in bc88 b4. The
// queue stays empty, so no splice fires.
poke32(m, SLOT, 5);
poke32(m, SLOT + 4, 6);
poke32(m, SLOT + 8, 7);
poke32(m, SLOT + 0x14, 0x00300000);
poke32(m, SLOT + 0x2A, 0);
m.poke(0, SLOT + 0x36, 2);
m.poke(0, SLOT + 0x19, 0);
poke32(m, RECL + 0x0C, 0);
poke32(m, RECL + 0x10, 0);
poke32(m, RECL + 0x14, 0);
poke16(m, 0x400690, 8);
poke16(m, 0x400692, 8);
poke16(m, 0x400694, 0);
poke32(m, 0x400684, 0x00080000);
poke32(m, 0x400688, 0x00080000);
poke32(m, 0x40068C, 0x00000000);
poke16(m, 0x400394, 5);
poke16(m, 0x400396, 1);
poke32(m, 0x40039C, 0);
m.poke(0, 0x4003BC, 0xFF);
m.poke(0, 0x400018 + 0x18, 1);
m.poke(0, 0x400018 + 0x19, 5);
poke32(m, 0x400018 + 0xBC, 0);
if call_cd00(m, SLOT, RECL, 0) != 1 {
    throw "f5c: want D0 1";
}
if m.read(0, SLOT + 0x18) != 0 {
    throw "f5c: slot mode not cleared";
}
if rd32(m, 0x400018 + 0xBC) != rd16(m, 0x23CD4 + 6) {
    throw "f5c: grant score wrong";
}
if m.read(0, 0x40039C) != 0x20 {
    throw "f5c: grant flag wrong";
}
if rd32(m, 0x400018 + 0xD4) != rd32(m, 0x23CF6 + 12) {
    throw "f5c: grant addr wrong";
}
if m.read(0, 0x400018 + 0x70) != 0 || m.read(0, 0x400018 + 0x68) != 0 ||
   m.read(0, 0x400018 + 0x69) != 0xFF || m.read(0, 0x400018 + 0xD8) != 1 {
    throw "f5c: grant status wrong";
}
print("kill award ok");

// F6: kill gate takes the player spawn-4 plant. Same
// fixture as f4b on the live player-0 record at
// $400018: the dots are 0, the delta clears the
// $100000 bar, and the player slot plants $64 plus the
// sub-4 setup instead of the killslot clear. Only the
// dispatch is asserted: the setup internals stay
// host-tested in the C suite.
poke32(m, 0x400018, 5);
poke32(m, 0x400018 + 4, 6);
poke32(m, 0x400018 + 8, 7);
poke32(m, 0x400018 + 0x14, 0x00300000);
poke32(m, 0x400018 + 0x2A, 0);
m.poke(0, 0x400018 + 0x36, 2);
m.poke(0, 0x400018 + 0x19, 0);
m.poke(0, 0x400018 + 0x18, 1);
m.poke(0, 0x400018 + 0x1A, 0);
m.poke(0, 0x400018 + 0x57, 0);
m.poke(0, 0x400018 + 0x1D, 0);
poke32(m, RECL + 0x0C, 0);
poke32(m, RECL + 0x10, 0);
poke32(m, RECL + 0x14, 0);
poke16(m, 0x400690, 8);
poke16(m, 0x400692, 8);
poke16(m, 0x400694, 0);
poke32(m, 0x400684, 0x00080000);
poke32(m, 0x400688, 0x00080000);
poke32(m, 0x40068C, 0x00000000);
poke16(m, 0x400394, 5);
m.poke(0, 0x4003B8, 0);
m.poke(0, 0x4003BA, 0);
if call_cd00(m, 0x400018, RECL, 0) != 1 {
    throw "f6: want D0 1";
}
if m.read(0, 0x400018 + 0x57) != 0x64 {
    throw "f6: want +0x57 64";
}
if m.read(0, 0x400018 + 0x1A) != 4 {
    throw "f6: want +0x1A 4";
}
print("player spawn ok");
