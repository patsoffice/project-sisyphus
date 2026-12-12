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
fn reaches(m, pc, hold_start, live) {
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
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x28972);
    let hit = true;
    try {
        m.run_until(0, pc, 20);
    } catch (e) {
        hit = false;
    }
    m.input("service", false);
    if hold_start {
        m.input("p1_start", false);
    }
    hit
}

want(reaches(m, 0x28A88, false, live), true,
     "28972 service alone reaches the watchdog-reset spin");
vectors += 1;

want(reaches(m, 0x28A1A, true, live), true,
     "28972 service with a start held reaches the freeze loop");
vectors += 1;

// The freeze loop really does pet the watchdog, where $28A88 does
// not: stopping inside it and stepping on must reach the write.
want(reaches(m, 0x28A24, true, live), true,
     "28972 the freeze loop reaches the watchdog write");
vectors += 1;

// ---------------- the tail, planted directly ----------------

// The freeze loop exits at $28A2C, but its very first instruction
// is "jsr $1010A" - the unmask. On a machine that was never booted
// that lets the VBLANK handler in and it faults at once, which is
// the limitation on project-sisyphus-fjs6. Planting $28A32, one
// instruction further on, covers the whole tail without it: the
// clock compensation, the seam restore and the $4003B2 write.
//
// a2 is the debounced-state pointer the tail reads at $28A6E, and
// plant sets only sr, a7 and pc, so it is staged by hand.
//
// The stack needs room too. $28972 opens with
// "movem.l d2/a2-a4,-(sp)" and $28A90 closes with the matching
// "movem.l (sp)+", so entering past the prologue leaves four longs
// to come off before the rts. a7 therefore starts sixteen bytes
// BELOW the cell holding the trap address, not at it.
fn tail(m, state0, clk0, state1, clk1, dstate) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..(226 * 2) {
        h::poke8(m, 0x400018 + j, 0);
    }
    h::poke8(m, 0x400018 + 24, state0);
    h::poke16(m, 0x400018 + 106, clk0);
    h::poke8(m, 0x400018 + 226 + 24, state1);
    h::poke16(m, 0x400018 + 226 + 106, clk1);
    h::poke8(m, 0x4003AA, dstate);
    h::poke8(m, 0x4003B2, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a2", 0x4003AA);
    m.set_reg(0, "a7", 0x401270);
    m.set_reg(0, "pc", 0x28A32);
    m.run_until(0, 0x400160, 30);
    h::check_clean(m, "28972 tail");
}

// Both players active: each clock gains 60.
tail(m, 1, 100, 1, 200, live);
want(h::rd16(m, 0x400018 + 106), 160, "28972 tail adds 60 to player 0");
want(h::rd16(m, 0x400018 + 226 + 106), 260, "28972 tail adds 60 to player 1");
want(m.read(0, 0x4003B2), 64, "28972 tail sets 4003B2 to 64");
vectors += 3;

// A state byte of 0 or 2 is skipped.
tail(m, 0, 100, 2, 200, live);
want(h::rd16(m, 0x400018 + 106), 100, "28972 tail skips a state of 0");
want(h::rd16(m, 0x400018 + 226 + 106), 200, "28972 tail skips a state of 2");
vectors += 2;

// The clamp is at 360, and a clock already past it is pulled back.
tail(m, 1, 330, 1, 400, live);
want(h::rd16(m, 0x400018 + 106), 360, "28972 tail clamps at 360");
want(h::rd16(m, 0x400018 + 226 + 106), 360, "28972 tail pulls 400 back to 360");
vectors += 2;

// Exactly 300 reaches 360 and is not clamped away.
tail(m, 1, 300, 0, 0, live);
want(h::rd16(m, 0x400018 + 106), 360, "28972 tail 300 plus 60 is 360");
vectors += 1;

print("diff_28972 ok: " + vectors + " vectors");
