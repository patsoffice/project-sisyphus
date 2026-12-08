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
// NOTE (watchdog wall): the runner gives a hijacked call
// about eight frames before the watchdog fires, and this
// engine steps roughly a dozen instructions per frame, so
// only short calls fit. The flag -1 exit is covered here;
// the longer projection, kill, and grant-award paths stay
// host-tested against the Python cross-model until the
// runner grows a watchdog feed for long calls. A nested
// $15BD0 clear call also wanders off its return in this
// runner (balanced frames on both sides), so it stays out
// until the tool side is investigated.

const TRAP = 0x40160;
const STK = 0x40190;
const SLOT = 0x400800;
const RECL = 0x400900;

fn poke16(m, addr, v) {
    m.poke(0, addr, (v >> 8) & 0xFF);
    m.poke(0, addr + 1, v & 0xFF);
}

fn poke32(m, addr, v) {
    m.poke(0, addr, (v >> 24) & 0xFF);
    m.poke(0, addr + 1, (v >> 16) & 0xFF);
    m.poke(0, addr + 2, (v >> 8) & 0xFF);
    m.poke(0, addr + 3, v & 0xFF);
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

// Call the $1CD00 entry with (slot, reclist, flag).
// Literals repeat the top consts: fn bodies cannot see
// script-level consts.
fn call_cd00(m, slot, rec, flag) {
    poke32(m, 0x40190, 0x40160);
    poke32(m, 0x40190 + 4, slot);
    poke32(m, 0x40190 + 8, rec);
    m.poke(0, 0x40190 + 15, flag);
    m.set_reg(0, "a7", 0x40190);
    m.set_reg(0, "pc", 0x1CD00);
    m.run_until(0, 0x40160, 7);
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
