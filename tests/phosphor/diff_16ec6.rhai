// diff_16ec6.rhai - ROM-vs-C differential for $16EC6, the level
// setup that starts the terrain chain.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_16ec6.rhai \
//     --machine marblemadness <roms>
//
// IT OPENS build/romset-mod ITSELF rather than taking the machine
// --machine binds, which is the stock set: $16EC6 is substituted, so
// the image under test has to be the patched one or the whole script
// compares Atari's code with itself.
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
// THE TERRAIN BUILD IS STUBBED TO AN RTS, and $18FD0 CANNOT BE.
// Letting the build run would clear the cell block out from under
// the staging, the block covering $400A9C through $401C47.
//
// IT IS A PORT NOW AND NOT A REVERSE ENTRY. This used to write an
// rts over $1A444 in the ROM, because our $16EC6 reached the build
// through a jsr there. sis_level_enter calls sis_terrain_build
// directly, so the rts goes over the PORT's first word instead and
// the stop below is on its symbol; the ROM entry is never reached,
// which is what the trap caught when the build was substituted.
//
// $18FD0 is a PORT, and sis_level_enter calls sis_refs_expand
// directly: patching the ROM at $18FD0 would change an entry
// nothing executes. It is tamed from the fixture instead, by
// pointing the header's +$0C stream at a zeroed word, which is the
// expansion's own stop condition. Breaking at it means breaking on
// the ELF symbol, which is what SYM_REFS below is for.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// $18FD0's port, which our C calls directly.
let SYM_REFS = m.address(0, "sis_refs_expand");
let SYM_BUILD = m.address(0, "sis_terrain_build");
// THE DIRECTORY THIS LEG READS IS OURS, NOT $2BE00. Since the terrain
// was carried, sis_level_enter reads sis_level_data in ROM3, so poking
// Atari's six slots stages a table nothing here looks at and every
// vector below reads the real level 1 header instead of the record
// staged for it. Resolved from the ELF because the address moves with
// every build.
let SYM_DIR = m.address(0, "sis_level_data");
// AND SO ARE THE TWO WORD TABLES, for the same reason and since the
// same commit: sis_level_enter reads sis_accesstab_idx and
// sis_accesstab_fixed out of ROM3, so poking $239A0 stages six words
// nothing here reads and every vector would see the real entries.
let SYM_T662 = m.address(0, "sis_accesstab_idx");
let SYM_T664 = m.address(0, "sis_accesstab_fixed");
if SYM_T662 == () || SYM_T664 == () {
    throw "16ec6: the two access tables did not resolve, so the " +
        "published words could not be staged";
}
if SYM_BUILD == () {
    throw "16ec6: sis_terrain_build did not resolve, so the three " +
        "vectors that order the build would watch nothing";
}

// $2FFB8 AND $2FF28 ARE OURS NOW, so the ROM addresses below became
// unreachable: our C calls sis_bank_read and sis_bank_write directly
// and the patched entries are never executed. A stop left at $2FFB8
// would simply never fire and run_until would throw on the miss.
//
// THE ARGUMENT IS STILL AT sp+4. Both take one long and the m68k ABI
// pushes it, so breaking on the port's entry reads the same stack slot
// the ROM entry did, which is what these four vectors want.
let SYM_BANKR = m.address(0, "sis_bank_read");
let SYM_BANKW = m.address(0, "sis_bank_write");
if SYM_BANKR == () || SYM_BANKW == () {
    throw "16ec6: the bank calls did not resolve, so the four window " +
        "vectors would watch nothing";
}

const SP = 0x401F80;
const REC = 0x401C80;
// A SECOND RECORD FOR THE FIVE LEVELS THIS CALL IS NOT, staged with
// values none of the vectors expect. Without it the directory keeps
// whatever an earlier stage() poked into its other slots, and after
// the first call that is REC itself in slot 0: reading entry 0 for
// every level then passes every vector here, which is what the teeth
// test caught. Both records are inside sis_work_free.
const DECOY = 0x401D80;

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
// `build` is sis_terrain_build's address: a Rhai function does not see
// the outer script's variables, so the symbol comes in as a parameter.
fn stage(m, build, dir, t662, t664, level, w662, w664,
         prev664, f10, f12, f26) {
    // A function does not see the file's consts in Rhai, so the two
    // record addresses are spelled again here and the pairs must agree.
    let rec = 0x401C80;
    let decoy = 0x401D80;

    h::budget(m, 1);
    h::arm_trap(m);

    // The build stands in for itself; see the note at the top for why
    // $18FD0 cannot and does not need to.
    m.poke(0, build, 0x4E);
    m.poke(0, build + 1, 0x75);

    // ALL SIX SLOTS OF THE RECORD TABLE, so that reading the wrong
    // one is visible, and both word tables at this level's slot. `dir`,
    // `t662` and `t664` all come in resolved: every one of the three is
    // in ROM3 now, and poking Atari's address would leave this leg
    // reading its own real data.
    for k in 0..6 {
        rpoke32(m, dir + k * 4, if k == level { rec } else { decoy });
    }
    rpoke16(m, t662 + level * 2, w662);
    rpoke16(m, t664 + level * 2, w664);

    for j in 0..0x30 {
        h::poke16(m, decoy + j * 2, 0x5A5A);
    }
    h::poke32(m, decoy + 0x0C, 0x401CD0);
    h::poke32(m, decoy + 0x26, 0x5A5A5A5A);

    for j in 0..0x30 {
        h::poke16(m, rec + j * 2, 0);
    }
    // +$0C, the reference stream, at a zeroed word: one read and
    // the expansion stops, whichever image is running it.
    h::poke32(m, rec + 0x0C, 0x401CD0);
    h::poke16(m, rec + 0x10, f10);
    h::poke16(m, rec + 0x12, f12);
    h::poke32(m, rec + 0x26, f26);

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

stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0x00123456);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x400474), REC, "16ec6 publishes the record pointer");
want(h::rd16(m, 0x400662), 0x0011, "16ec6 publishes 400662 from its table");
want(h::rd16(m, 0x400664), 0x0022, "16ec6 publishes 400664 from its table");
want(h::rd32(m, 0x40065A), 0x00123456, "16ec6 sets the search base from +26");
vectors += 4;

// The level word indexes all three tables, so a different level
// takes a different slot.
stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 3, 0x0033, 0x0044, 0x00FF, 7, 0, 0x00654321);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x400474), REC, "16ec6 the level indexes the record table");
want(h::rd16(m, 0x400662), 0x0033, "16ec6 and the 662 table");
want(h::rd16(m, 0x400664), 0x0044, "16ec6 and the 664 table");
want(h::rd32(m, 0x40065A), 0x00654321, "16ec6 and the record it reaches");
vectors += 4;

// ---------------- the two window requests ----------------

// The arm is handed the NEW $400662, sign-extended.
stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0);
m.run_until(0, SYM_BANKR, 60);
let sp = m.regs(0)["A7"];
want(h::rd32(m, sp + 4), 0x0011, "16ec6 arms with the new 400662");
vectors += 1;

stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 0, 0xFFF0, 0x0022, 0x00FF, 7, 0, 0);
m.run_until(0, SYM_BANKR, 60);
let sp1 = m.regs(0)["A7"];
want(h::rd32(m, sp1 + 4), 0xFFFFFFF0, "16ec6 and sign-extends it");
vectors += 1;

// The fixed switch is handed the OLD $400664 - the value from
// before this call, not the one it is about to write.
stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 0, 0x0011, 0x0022, 0x0099, 7, 0, 0);
m.run_until(0, SYM_BANKW, 60);
let sp2 = m.regs(0)["A7"];
want(h::rd32(m, sp2 + 4), 0x0099, "16ec6 switches with the OLD 400664");
want(h::rd16(m, 0x400664), 0x0099,
     "16ec6 and has not rewritten it by then");
vectors += 2;

// ---------------- the sequence ----------------

// $18FD0 runs BEFORE the search base is published.
stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0x00ABCDEF);
m.run_until(0, SYM_REFS, 60);
want(h::rd32(m, 0x40065A), 0, "16ec6 18FD0 runs before the search base");
want(h::rd16(m, 0x400664), 0x0022, "16ec6 but after 400664 is rewritten");
vectors += 2;

// The build runs AFTER it, and after both window requests.
stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0x00ABCDEF);
m.run_until(0, SYM_BUILD, 60);
want(h::rd32(m, 0x40065A), 0x00ABCDEF,
     "16ec6 the search base is set before the build");
want(h::rd32(m, 0x400474), REC, "16ec6 and so is the record pointer");
vectors += 2;

// $40097C is published AFTER the build, not before.
stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 0, 0x0011, 0x0022, 0x00FF, 7, 0, 0);
m.run_until(0, SYM_BUILD, 60);
want(h::rd32(m, 0x40097C), 0, "16ec6 40097C is not set before the build");
vectors += 1;

// ---------------- the +$10 and +$12 fields ----------------

stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 0, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 100, "16ec6 40097C takes the word at +10");
vectors += 1;

// A long, from a SIGN-EXTENDED word.
stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 0, 0x0011, 0x0022, 0x00FF, 0xFFFB, 0, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 0xFFFFFFFB, "16ec6 and sign-extends it");
vectors += 1;

// Level 4 adds the word at +$12 on top; no other level does.
stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 4, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 107, "16ec6 level 4 adds the word at +12");
vectors += 1;

stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 3, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 100, "16ec6 level 3 does not");
vectors += 1;

stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 5, 0x0011, 0x0022, 0x00FF, 100, 7, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 100, "16ec6 nor level 5");
vectors += 1;

// The +$12 add is signed too.
stage(m, SYM_BUILD, SYM_DIR, SYM_T662, SYM_T664, 4, 0x0011, 0x0022, 0x00FF, 100, 0xFFF9, 0);
m.run_until(0, 0x400160, 60);
want(h::rd32(m, 0x40097C), 93, "16ec6 and the +12 add is signed");
vectors += 1;

// The symbol resolved, which is what makes the sequence vector
// above a check rather than a breakpoint nothing ever reaches.
if SYM_REFS == () || SYM_REFS == 0 {
    throw "16ec6: sis_refs_expand did not resolve, so the breakpoint " +
        "on it proved nothing";
}
vectors += 1;

print("diff_16ec6 ok: " + vectors + " vectors");
