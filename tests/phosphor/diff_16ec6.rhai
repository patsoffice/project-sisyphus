// diff_16ec6.rhai - ROM-vs-C differential for $16EC6, the level
// setup that starts the terrain chain.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_16ec6.rhai \
//     --machine marblemadness <roms>
//
// Short and almost entirely about sequence. From the level word at
// $400394 it picks a record out of a table, publishes three RAM
// cells, arms the bank window twice, expands the per-row reference
// words through $18FD0, and hands off to $1A444.
//
// THE ORDER IS THE INTERESTING PART, because two of the cells are
// read on the way past before they are rewritten:
//
//   $400474  = the long at $2BE00 + level * 4   (the record)
//   $400662  = the word at $239A0 + level * 2
//   arm the window with the NEW $400662
//   switch    with the OLD $400664 - its PREVIOUS value, which
//             this call has not touched yet
//   $400664  = the word at $239AC + level * 2
//   $18FD0    expands the reference words
//   $40065A  = the long at record + $26
//   $1A444    builds the terrain
//   $40097C  = the word at record + $10, sign-extended
//             plus record + $12 when the level is 4
//
// So the fixed switch runs one level BEHIND. That is a vector
// below, not an accident of the fixture.
//
// WHY THE TABLES ARE POKED. The record this routine selects lives
// at an $08xxxx address on a real board - the bank window - and so
// do the fields it reads out of it. Pointing the table entries at
// records staged in work RAM keeps the whole differential off the
// window while still exercising the routine's own arithmetic; the
// addresses are parameters in the port for the same reason.
//
// $18FD0 and $1A444 are stubbed to an rts. Both are ported and
// carry their own differentials - diff_1a444.rhai runs 30 vectors
// over the second one - and letting $1A444 run here would clear
// the cell block out from under the staging, since the block
// covers $400A9C through $401C47.

import "mach" as h;

const SP = 0x401F80;
const REC = 0x401C80;
const RECTAB = 0x2BE00;
const T662 = 0x239A0;
const T664 = 0x239AC;

let vectors = 0;

// The table slots live in ROM, and write_bytes refuses that;
// m.poke writes a byte at a time and goes through.
fn rpoke16(m, addr, v) {
    m.poke(0, addr, (v >> 8) & 0xFF);
    m.poke(0, addr + 1, v & 0xFF);
}

fn rpoke32(m, addr, v) {
    m.poke(0, addr, (v >> 24) & 0xFF);
    m.poke(0, addr + 1, (v >> 16) & 0xFF);
    m.poke(0, addr + 2, (v >> 8) & 0xFF);
    m.poke(0, addr + 3, v & 0xFF);
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Point the level's three table slots at values of our own, stage
// a record in work RAM, and enter. `prev664` is what $400664 holds
// going in, which is what the fixed switch should be handed.
fn stage(m, level, w662, w664, prev664, f10, f12, f26) {
    h::budget(m, 1);
    h::arm_trap(m);

    // $18FD0 and $1A444 both stand in for themselves here.
    m.poke(0, 0x18FD0, 0x4E);
    m.poke(0, 0x18FD0 + 1, 0x75);
    m.poke(0, 0x1A444, 0x4E);
    m.poke(0, 0x1A444 + 1, 0x75);

    // the record pointer table, and the two word tables
    rpoke32(m, 0x2BE00 + level * 4, 0x401C80);
    rpoke16(m, 0x239A0 + level * 2, w662);
    rpoke16(m, 0x239AC + level * 2, w664);

    for j in 0..0x30 {
        h::poke16(m, 0x401C80 + j * 2, 0);
    }
    h::poke16(m, 0x401C80 + 0x10, f10);
    h::poke16(m, 0x401C80 + 0x12, f12);
    h::poke32(m, 0x401C80 + 0x26, f26);

    h::poke16(m, 0x400394, level);
    h::poke32(m, 0x400474, 0);
    h::poke16(m, 0x400662, 0);
    h::poke16(m, 0x400664, prev664);
    h::poke32(m, 0x40065A, 0);
    h::poke32(m, 0x40097C, 0);

    h::poke32(m, 0x401F80, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401F80);
    m.set_reg(0, "pc", 0x16EC6);
}

// ---------------- the three published cells ----------------

stage(m, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0x00123456);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x400474), 0x401C80, "16ec6 publishes the record pointer");
want(h::rd16(m, 0x400662), 0x0011, "16ec6 publishes 400662 from its table");
want(h::rd16(m, 0x400664), 0x0022, "16ec6 publishes 400664 from its table");
want(h::rd32(m, 0x40065A), 0x00123456, "16ec6 sets the search base from +26");
vectors += 4;

// The level word indexes all three tables, so a different level
// takes a different slot.
stage(m, 3, 0x0033, 0x0044, 0x00FF, 7, 0, 0x00654321);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x400474), 0x401C80, "16ec6 the level indexes the record table");
want(h::rd16(m, 0x400662), 0x0033, "16ec6 and the 662 table");
want(h::rd16(m, 0x400664), 0x0044, "16ec6 and the 664 table");
want(h::rd32(m, 0x40065A), 0x00654321, "16ec6 and the record it reaches");
vectors += 4;

// ---------------- the two window requests ----------------

// The arm is handed the NEW $400662, sign-extended.
stage(m, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0);
m.run_until(0, 0x2FFB8, 60);
let sp = m.regs(0)["A7"];
want(h::rd32(m, sp + 4), 0x0011, "16ec6 arms with the new 400662");
vectors += 1;

stage(m, 0, 0xFFF0, 0x0022, 0x00FF, 7, 0, 0);
m.run_until(0, 0x2FFB8, 60);
let sp1 = m.regs(0)["A7"];
want(h::rd32(m, sp1 + 4), 0xFFFFFFF0, "16ec6 and sign-extends it");
vectors += 1;

// The fixed switch is handed the OLD $400664 - the value from
// before this call, not the one it is about to write.
stage(m, 0, 0x0011, 0x0022, 0x0099, 7, 0, 0);
m.run_until(0, 0x2FF28, 60);
let sp2 = m.regs(0)["A7"];
want(h::rd32(m, sp2 + 4), 0x0099, "16ec6 switches with the OLD 400664");
want(h::rd16(m, 0x400664), 0x0099,
     "16ec6 and has not rewritten it by then");
vectors += 2;

// ---------------- the sequence ----------------

// $18FD0 runs BEFORE the search base is published.
stage(m, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0x00ABCDEF);
m.run_until(0, 0x18FD0, 60);
want(h::rd32(m, 0x40065A), 0, "16ec6 18FD0 runs before the search base");
want(h::rd16(m, 0x400664), 0x0022, "16ec6 but after 400664 is rewritten");
vectors += 2;

// $1A444 runs AFTER it, and after both window requests.
stage(m, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0x00ABCDEF);
m.run_until(0, 0x1A444, 60);
want(h::rd32(m, 0x40065A), 0x00ABCDEF,
     "16ec6 the search base is set before 1A444");
want(h::rd32(m, 0x400474), 0x401C80, "16ec6 and so is the record pointer");
vectors += 2;

// $40097C is published AFTER $1A444, not before.
stage(m, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0);
m.run_until(0, 0x1A444, 60);
want(h::rd32(m, 0x40097C), 0, "16ec6 40097C is not set before 1A444");
vectors += 1;

// ---------------- the +$10 and +$12 fields ----------------

stage(m, 0, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 100, "16ec6 40097C takes the word at +10");
vectors += 1;

// A long, from a SIGN-EXTENDED word.
stage(m, 0, 0x0011, 0x0022, 0x00FF, 0xFFFB, 0, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 0xFFFFFFFB, "16ec6 and sign-extends it");
vectors += 1;

// Level 4 adds the word at +$12 on top; no other level does.
stage(m, 4, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 107, "16ec6 level 4 adds the word at +12");
vectors += 1;

stage(m, 3, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 100, "16ec6 level 3 does not");
vectors += 1;

stage(m, 5, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 100, "16ec6 nor level 5");
vectors += 1;

// The +$12 add is signed too.
stage(m, 4, 0x0011, 0x0022, 0x00FF, 100, 0xFFF9, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 93, "16ec6 and the +12 add is signed");
vectors += 1;

print("diff_16ec6 ok: " + vectors + " vectors");
