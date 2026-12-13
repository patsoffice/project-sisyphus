// harvest.rhai - collect the address set a ROM routine really
// touches, by planting a call and stepping the board through it.
//
// Usage:
//   phosphor-script run tests/phosphor/harvest.rhai \
//     --machine marblemadness <roms>
//
// Not a check and not in PHOSPHOR_CHECKS. This is the Track A
// wiring tool: it answers "which addresses does this routine
// name" from what the routine DOES, so a context is built from
// a measurement instead of from a hand transcription that
// nothing verifies.
//
// PLANT A CALL, DO NOT WAIT FOR ONE. Waiting for the board to
// reach the routine in its own flow is the obvious approach and
// it is nearly useless: in attract most records are status 0,
// the routine returns early, and the harvest comes back with
// two or three addresses. $158CC that way is 389 steps and one
// real address. Planted with ONE live record it is 25335 steps,
// 141 addresses and no exceptions. The fixture does not have to
// be realistic, only non-degenerate: whatever makes the routine
// stop returning early is enough, because the address paths it
// then walks are the same ones.
//
// READ THE STEP COUNT FIRST. It says whether the harvest is
// thin because the routine is small or because it bailed.
//
// The extractor takes any `$` followed by eight hex digits, so
// its output carries some noise where an operand merely looks
// like one. Treat the RAM and ROM lists as candidates to check,
// not as a finished context.

import "mach" as h;

const ENTRY = 0x158CC;
const BUDGET = 300000;
const TRAP = 0x400160;
const STK = 0x401280;

h::arm_trap(m);
h::budget(m, 0);

// The fixture. One live marble record is all $158CC's
// dispatcher needs; another routine wants whatever its own
// early return tests.
h::poke8(m, 0x4009A4 + 0x18, 1);
h::poke8(m, 0x4009A4 + 0x1A, 0);
h::poke8(m, 0x4009A4 + 0x1B, 7);

h::poke32(m, STK, TRAP);
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", STK);
m.set_reg(0, "pc", ENTRY);

let addrs = #{};
let steps = 0;
while steps < BUDGET {
    let d = m.disasm(0, m.regs(0)["PC"]);
    let at = d.index_of("$00");

    while at >= 0 {
        addrs[d.sub_string(at + 1, 8)] = true;
        at = d.index_of("$00", at + 1);
    }
    m.step();
    steps += 1;
    if m.regs(0)["PC"] == TRAP {
        break;
    }
}

let ram = [];
let rom = [];
for k in addrs.keys() {
    if k.starts_with("0040") || k.starts_with("0041") {
        ram.push(k);
    } else if k.starts_with("0001") || k.starts_with("0002") {
        rom.push(k);
    }
}
ram.sort();
rom.sort();

print("$" + ENTRY.to_hex() + ": " + steps + " steps, " +
      m.exceptions(-1, false, 8).len() + " exceptions");
print("work RAM (" + ram.len() + "):");
print("  " + ram);
print("ROM tables and callees (" + rom.len() + "):");
print("  " + rom);
