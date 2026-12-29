// diff_28972.rhai - ROM-vs-C differential for $28972, the
// service-switch and start-request handler under $28788.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28972.rhai \
//     --machine marblemadness <roms>
//
// From MAME's port map, every bit of $F60001 is ACTIVE LOW:
// bit 0 is START1, bit 1 is START2, bit 6 is SERVICE. So a SET bit
// in the debounced state at $4003AA means that button is RELEASED,
// and the edges at $4003AC are presses.
//
// $28972 debounces first, then:
//
//   a start edge, with the state word at $400390 equal to 1,
//   clears that edge bit and asks BIOS $1CC. A non-zero answer
//   sets the player count and moves the state word to 5.
//
//   then, only when SERVICE is held: with both start buttons
//   released it reaches $28A88, which masks interrupts and spins
//   WITHOUT petting the watchdog, so the board resets into self
//   test. With a start button held it freezes instead, petting the
//   watchdog at $28A24 until service releases, and afterwards
//   compensates each active player's clock.
//
// THE DEBOUNCE RUNS FIRST AND REWRITES $4003AC, so the staging
// below has to survive it. $2893C only ORs into the edge byte, and
// leaves the debounced state alone when the previous sample and
// the live input agree - so staging both to the live value lets a
// planted edge through untouched. The live value is measured the
// way diff_288f8.rhai measures it, by collapsing the folds, rather
// than assumed.

import "mach" as h;

// IT OPENS romset-mod EXPLICITLY. Without this the machine --machine
// builds is Atari's own chips, and every vector below compares Atari
// with Atari: measured, all 25 passed that way with sis_service_poll
// never once entered.
let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");
let POLL_SYM = m.address(0, "sis_service_poll");
if POLL_SYM == () || POLL_SYM == 0 {
    throw "28972: sis_service_poll is not in the image";
}

const PREV = 0x4003A8;
const STATE = 0x4003AA;
const EDGES = 0x4003AC;
const STATEW = 0x400390;
const NPLAY = 0x400396;
const CTL = 0x401FFC;
const DESC = 0x401E00;
const CRED = 0x401FF7;
const SPARE = 0x401FF5;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Measure the live input, as diff_288f8.rhai does: prev 0 with a
// state of $FF collapses both folds onto the port value.
h::budget(m, 1);
h::arm_trap(m);
h::poke8(m, 0x4003A8, 0x00);
h::poke8(m, 0x4003AA, 0xFF);
h::poke8(m, 0x4003AC, 0x00);
h::plant(m, 0x401280, 0x2893C, "measure", 30, []);
let live = m.read(0, 0x4003AA);
print("live input $" + live.to_hex());

// Stage credits so BIOS $1CC can answer yes, plus the debounce
// cells set to the live value so no new edge appears.
fn stage(m, edges, statew, cred, live) {
    h::budget(m, 1);
    for j in 0..0x20 {
        h::poke8(m, 0x401E00 + j, 0);
    }
    h::poke32(m, 0x401FFC, 0x401E00);
    h::poke8(m, 0x401E00 + 0x0A, 0);      // cost 1
    h::poke8(m, 0x401E00 + 0x0B, 0xFF);
    h::poke8(m, 0x401FF7, cred);
    h::poke8(m, 0x401FF5, 0);
    h::poke8(m, 0x4003A8, live);
    h::poke8(m, 0x4003AA, live);
    h::poke8(m, 0x4003AC, edges);
    h::poke16(m, 0x400390, statew);
    h::poke16(m, 0x400396, 0);
    h::arm_trap(m);
}

// ---------------- start requests ----------------

// A one-player press in state 1 with a credit: the edge clears,
// the count becomes 1 and the state word moves to 5.
stage(m, 0x01, 1, 4, live);
h::plant(m, 0x401280, 0x28972, "28972 start1", 60, []);
want(m.read(0, 0x4003AC) & 1, 0, "28972 start1 clears its edge bit");
want(h::rd16(m, 0x400396), 1, "28972 start1 sets the count to 1");
want(h::rd16(m, 0x400390), 5, "28972 start1 moves the state word to 5");
vectors += 3;

// The two-player edge does the same with a count of 2.
stage(m, 0x02, 1, 4, live);
h::plant(m, 0x401280, 0x28972, "28972 start2", 60, []);
want(m.read(0, 0x4003AC) & 2, 0, "28972 start2 clears its edge bit");
want(h::rd16(m, 0x400396), 2, "28972 start2 sets the count to 2");
want(h::rd16(m, 0x400390), 5, "28972 start2 moves the state word to 5");
vectors += 3;

// Outside state 1 the request is ignored ENTIRELY - the edge bit
// is not even cleared, because $2899A sits after the state test.
stage(m, 0x01, 2, 4, live);
h::plant(m, 0x401280, 0x28972, "28972 wrong state", 60, []);
want(m.read(0, 0x4003AC) & 1, 1, "28972 a wrong state keeps the edge bit");
want(h::rd16(m, 0x400396), 0, "28972 and starts nothing");
want(h::rd16(m, 0x400390), 2, "28972 and leaves the state word");
vectors += 3;

// With no credit the BIOS refuses: the edge IS cleared, because
// $2899A runs before the call, but nothing starts.
stage(m, 0x01, 1, 0, live);
h::plant(m, 0x401280, 0x28972, "28972 broke", 60, []);
want(m.read(0, 0x4003AC) & 1, 0, "28972 a refusal still clears the edge");
want(h::rd16(m, 0x400396), 0, "28972 a refusal starts nothing");
want(h::rd16(m, 0x400390), 1, "28972 a refusal leaves the state word");
vectors += 3;

// No edge at all: nothing happens.
stage(m, 0x00, 1, 4, live);
h::plant(m, 0x401280, 0x28972, "28972 idle", 60, []);
want(h::rd16(m, 0x400396), 0, "28972 no edge starts nothing");
want(h::rd16(m, 0x400390), 1, "28972 no edge leaves the state word");
vectors += 2;

// ---------------- the service switch ----------------

// Held with both starts released, control reaches $28A88 - the
// spin that does NOT pet the watchdog. Asserted by reachability:
// a plant would never return from it.
//
// $289F2 reads the DEBOUNCED state at $4003AA, not the live port,
// and $2893C only moves a bit when two consecutive samples agree.
// A plant gives one pass, so the previous sample has to be staged
// to what the port will read with the switches held - otherwise
// the start bit stays set and control takes the halt branch no
// matter which buttons are down.
//
// THE TWO SERVICE ANSWERS ARE TOLD APART BY THE WATCHDOG, not by an
// address. They used to stop at $28A88 and $28A1A, which worked
// while $28972 was Atari's and cannot work now: sis_service_poll
// calls sis_halt and sis_watchdog_pet as plain C, so neither
// address is ever executed and every such stop reports false.
//
// What separates them is the one write. Held with both starts
// released the routine reaches sis_halt, which masks and spins
// WITHOUT petting, so the window sees ZERO writes to $880000. Held
// with a start down it freezes and pets every pass, so the window
// sees many. Neither returns while service is held, which is why
// the count and not the return is the evidence.
fn service_path(m, hold_start, live, sym) {
    h::budget(m, 1);
    h::arm_trap(m);
    let held = live - 0x40;
    if hold_start {
        held = held - 0x01;
    }
    h::poke8(m, 0x4003A8, held);
    h::poke8(m, 0x4003AA, held);
    h::poke8(m, 0x4003AC, 0);
    h::poke16(m, 0x400390, 9);
    m.input("service", true);
    if hold_start {
        m.input("p1_start", true);
    }
    h::poke32(m, 0x401280, 0x400160);
    m.clear_watchpoints();
    m.watch(0x880000, "write");
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", sym);
    let returned = true;
    try {
        m.run_until(0, 0x400160, 3);
    } catch (e) {
        returned = false;
    }
    let pets = m.hits().len();
    m.input("service", false);
    if hold_start {
        m.input("p1_start", false);
    }
    m.clear_watchpoints();
    #{ "returned": returned, "pets": pets }
}

let alone = service_path(m, false, live, POLL_SYM);
want(alone.returned, false, "28972 service alone does not return");
want(alone.pets, 0, "28972 service alone never pets the watchdog");
vectors += 2;

let frozen = service_path(m, true, live, POLL_SYM);
want(frozen.returned, false, "28972 a start held does not return either");
if frozen.pets < 2 {
    throw "28972 the freeze loop pets the watchdog: got " + frozen.pets
          + " writes, want 2 or more";
}
vectors += 2;

// AND SERVICE RELEASED DOES NEITHER. Without this the two above
// would pass on a routine that ignored the service switch entirely
// and simply never returned.
h::budget(m, 1);
h::arm_trap(m);
h::poke8(m, 0x4003A8, live);
h::poke8(m, 0x4003AA, live);
h::poke8(m, 0x4003AC, 0);
h::poke16(m, 0x400390, 9);
h::poke32(m, 0x401280, 0x400160);
m.clear_watchpoints();
m.watch(0x880000, "write");
m.set_reg(0, "sr", 0x2700);
m.set_reg(0, "a7", 0x401280);
m.set_reg(0, "pc", POLL_SYM);
m.run_until(0, 0x400160, 3);
want(m.hits().len(), 0, "28972 service released pets nothing");
m.clear_watchpoints();
h::check_clean(m, "28972 service released");
vectors += 1;

// ---------------- the tail ----------------
//
// THE CLOCK COMPENSATION IS NOT CHECKED HERE, and the reason is
// worth writing down rather than leaving as an absence.
//
// It used to be, by planting $28A32 - one instruction past the
// unmask, so the VBLANK handler stayed out. That plant cannot
// survive the port. substitute.py writes six bytes at $28972 and
// nothing else, so $28A32 still holds ATARI'S instructions: after
// the port, planting there runs Atari's tail and passes whatever
// sis_service_poll does. Measured, with every tail assertion still
// in place and the C deliberately broken, all eight stayed green.
// Keeping them would have been eight checks that cannot fail.
//
// Reaching our own tail needs the freeze path to be entered and
// then left, which takes an input change mid-call and an unmask
// that lets the handler in, and the handler writes the very cells
// the tail writes.
//
// So it moved to the host suite, where sis_watchdog_hook releases
// service from inside the loop and no interrupt exists to muddy the
// cells: tests/test_input.c covers the 60-second credit, the 360
// cap, the states that are skipped, and the pet count.

print("diff_28972 ok: " + vectors + " vectors");
