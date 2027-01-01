// diff_118d2.rhai - ROM-vs-C differential for $118D2, the final
// score display, ported as sis_118d2. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_118d2.rhai \
//     --machine marblemadness <roms>
//
// It paints the color RAM one way, walks the player slots
// formatting each finished player's score, waits, rings a sound
// picked by level, optionally rebuilds the terrain, walks the
// slots AGAIN to bank the scores, and repaints the color RAM a
// different way.
//
// THE COLOR WRITES ARE NOT A PROGRESSION and the two passes are
// not inverses: the first clears $B00000, $B00008, $B0003A,
// $B00010 and $B00018 and sets four others, the second sets all
// five of those and clears the two the first set. $B00016 and
// $B0001E belong to the first pass only and $B00006 and $B0000E
// to the second. J0 and J5 read every one of the fourteen.
//
// ONLY +0x18 OF 3 COUNTS. A slot in any other state is skipped
// whole, in both walks. J1 leaves player 1 at 2 and watches it
// stay untouched.
//
// THE SCORE IS CLAMPED AT $63 AND THEN MULTIPLIED BY $64, so the
// most that can ever be formatted is 9900 and a slot's own +0x6A
// of $64 formats as 9900 rather than 10000. J2 sits on the
// clamp.
//
// THE PER-PLAYER CONSTANTS DIFFER: player 0 blits sis_bonuspanel[0]
// with attribute $2000, player 1 blits [2] with $2400, and the
// column comes from the byte table at $1D36E. J3 reads both.
//
// THE SCORE IS CARRIED BETWEEN THE TWO WALKS in a stack local,
// not re-read: the second walk hands $28608 the same long the
// first computed. J4 pins that by changing +0x6A between them,
// which must make no difference.
//
// Everything called is stepped over: the blit request, the
// formatter at $28E3C, the delay at $28DB8, the sound at $158AC,
// the terrain rebuild at $16EC6 and the accumulate at $28608.
//
// FIVE OF THE SIX ARE PORTS AND ARE STOPPED AT BY SYMBOL, all five
// substituted before this routine was, so the C calls them by name and
// their ROM entries are never reached. The sixth was the BIOS thunk at
// $142, and it is gone from this script for a different reason: a
// substituted routine does not call the BIOS, it stages the request
// through the BIOS blit call, so the descriptor and the page word are
// read from THAT call's arguments. src/bios.c says why.
//
// IT IS bios_blit_now AND NOT bios_stage_blit, and the difference is
// one argument. The staging record is a HOST witness: eleven of them
// sat in sis_work_free, written on the board and read by nobody, and
// they pushed .bss into Atari's stack below $401D42. So the cartridge
// build drops the `stage` pointer entirely and calls
// bios_blit_now(entry, desc, arg). Every offset below is one long
// lower than it was for that reason.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

let SYM_FMT = m.address(0, "sis_num_print");
let SYM_HOLD = m.address(0, "sis_frame_hold");
let SYM_SOUND = m.address(0, "sis_sound_request");
let SYM_TERRAIN = m.address(0, "sis_level_enter");
let SYM_ADD = m.address(0, "sis_score_add");
let SYM_BLIT = m.address(0, "bios_blit_now");
if SYM_FMT == () || SYM_HOLD == () || SYM_SOUND == () || SYM_TERRAIN == ()
   || SYM_ADD == () || SYM_BLIT == () {
    throw "118d2: a callee did not resolve, so every arm below would " +
        "read as a routine that calls nothing";
}

const P0 = 0x400018;
const P1 = 0x4000FA;
const NPLAY = 0x400396;
const LEVEL = 0x400394;
const CRAM = 0xB00000;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// Step over the call the machine is already parked on, reading
// its arguments first. Running forward to an address the PC is
// already on would execute the call instead of skipping it,
// which for the frame delay here means spinning under a masked
// fixture until the watchdog fires.
fn pop_here(m, n) {
    let sp = m.regs(0)["A7"];
    let args = [];
    let i = 0;

    while i < n {
        args.push(h::rd32(m, sp + 4 + i * 4));
        i += 1;
    }
    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
    args
}

fn pop_over(m, entry, n) {
    m.run_until(0, entry, 200000);
    let sp = m.regs(0)["A7"];
    let args = [];
    let i = 0;

    while i < n {
        args.push(h::rd32(m, sp + 4 + i * 4));
        i += 1;
    }
    m.set_reg(0, "pc", h::rd32(m, sp));
    m.set_reg(0, "a7", sp + 4);
    args
}

// Both players staged, `st0` and `st1` their +0x18 states and
// `sc0`/`sc1` their +0x6A scores.
fn stage(m, st0, sc0, st1, sc1, nplay, level) {
    h::budget(m, 5);
    for k in 0..0x100 {
        h::poke8(m, 0x400018 + k, 0);
        h::poke8(m, 0x4000FA + k, 0);
    }
    h::poke8(m, 0x400018 + 0x18, st0 & 0xFF);
    h::poke8(m, 0x4000FA + 0x18, st1 & 0xFF);
    h::poke16(m, 0x400018 + 0x6A, sc0 & 0xFFFF);
    h::poke16(m, 0x4000FA + 0x6A, sc1 & 0xFFFF);
    h::poke16(m, 0x400396, nplay);
    h::poke16(m, 0x400394, level);
    for k in 0..0x20 {
        h::poke16(m, 0xB00000 + k * 2, 0x5A5A);
    }
}

fn run_it(m) {
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x118D2);
}

h::arm_trap(m);

// J0: with nobody finished, both walks do nothing and only the
// color RAM moves. The first pass is read before the second
// overwrites it, by stopping at the delay.
stage(m, 0, 0, 0, 0, 2, 1);
run_it(m);
m.run_until(0, SYM_HOLD, 200000);
h::check_clean(m, "j0");
want(h::rd16(m, CRAM + 0x00), 0, "j0 the first pass clears $B00000");
want(h::rd16(m, CRAM + 0x08), 0, "j0 and $B00008");
want(h::rd16(m, CRAM + 0x3A), 0, "j0 and $B0003A");
want(h::rd16(m, CRAM + 0x10), 0, "j0 and $B00010");
want(h::rd16(m, CRAM + 0x18), 0, "j0 and $B00018");
want(h::rd16(m, CRAM + 0x12), 0xAFFF, "j0 and sets $B00012");
want(h::rd16(m, CRAM + 0x1A), 0xAFFF, "j0 and $B0001A");
want(h::rd16(m, CRAM + 0x16), 0xF00F, "j0 and $B00016");
want(h::rd16(m, CRAM + 0x1E), 0xAF00, "j0 and $B0001E");
vectors += 1;
print("j0 ok");

// J1: the sound id is a LONG from the table at $1EF92, indexed by
// the level less one, and the terrain rebuild runs only for a
// level under 6.
// THE HOLD'S LENGTH IS A VECTOR AND WAS NOT: J0 parked on the delay
// and this stepped over it without reading what it had been handed,
// so $28 became $30 and all eleven arms still passed.
let held = pop_here(m, 1);
want(held[0], 0x28, "j1 the panel holds for $28 frames");
vectors += 1;
let snd = pop_over(m, SYM_SOUND, 1);
want(snd[0], h::rd32(m, m.address(0, "sis_levelcue")), "j1 level 1 takes the table's first long");
m.run_until(0, [SYM_TERRAIN, SYM_ADD, 0x400160], 200000);
want(m.pc(0), SYM_TERRAIN, "j1 a level under 6 rebuilds the terrain");
vectors += 1;
print("j1 ok");

// J5 is read here, at the end of the same run: the second color
// pass sets the five the first cleared and clears the two it
// set.
pop_here(m, 0);
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j5");
want(h::rd16(m, CRAM + 0x00), 0xAFFF, "j5 the second pass sets $B00000");
want(h::rd16(m, CRAM + 0x08), 0xAFFF, "j5 and $B00008");
want(h::rd16(m, CRAM + 0x3A), 0xAFFF, "j5 and $B0003A");
want(h::rd16(m, CRAM + 0x10), 0xAFFF, "j5 and $B00010");
want(h::rd16(m, CRAM + 0x18), 0xAFFF, "j5 and $B00018");
want(h::rd16(m, CRAM + 0x06), 0xF00F, "j5 and sets $B00006");
want(h::rd16(m, CRAM + 0x0E), 0xAF00, "j5 and $B0000E");
want(h::rd16(m, CRAM + 0x12), 0, "j5 and clears $B00012");
want(h::rd16(m, CRAM + 0x1A), 0, "j5 and $B0001A");
vectors += 1;
print("j5 ok");

// J2: a finished player 0. Its three bytes are stamped, the
// score is clamped at $63 and multiplied by $64, and the
// formatter gets the per-player constants.
stage(m, 3, 0x64, 2, 0, 2, 6);
h::poke8(m, P0 + 0xD8, 0x5A);
h::poke8(m, P0 + 0x71, 0);
h::poke8(m, P0 + 0x70, 0x5A);
run_it(m);
// bios_blit_now(entry, desc, arg): three longs. The page is a
// uint16_t in the prototype and the ABI still gives it a whole long,
// zero in the high half, which is why it reads with rd32: an rd16
// there reads that zero and reported $0 against $2000.
let b0sp = 0;
m.run_until(0, SYM_BLIT, 200000);
b0sp = m.regs(0)["A7"];
let b0 = [h::rd32(m, b0sp + 4), h::rd32(m, b0sp + 8),
          h::rd32(m, b0sp + 12)];
m.set_reg(0, "pc", h::rd32(m, b0sp));
m.set_reg(0, "a7", b0sp + 4);
want(b0[0], 0x2572, "j2 the blit is the BIOS word blitter");
// OUR OBJECT, RESOLVED FROM THE ELF, not Atari's $22B82. The port
// hands the BIOS src/textdesc.c's descriptor, which holds the same
// fields and points at our copy of the same text; `make check-desc`
// is what compares those fields. A literal here would only ever say
// that the two are at different addresses.
    want(b0[1], m.address(0, "sis_bonuspanel"),
         "j2 player 0 blits sis_bonuspanel[0]");
want(b0[2], 0x2000, "j2 with attribute $2000");
let f0 = pop_over(m, SYM_FMT, 6);
want(f0[0], 0x63 * 0x64, "j2 the score clamps at $63 and scales by $64");
want(f0[1], 0, "j2 the formatter's flags are zero");
want(f0[2], m.read(0, m.address(0, "sis_bonuscol")), "j2 the column comes from sis_bonuscol");
want(f0[3], 4, "j2 the row is 4");
want(f0[4], 5, "j2 the width is 5");
want(f0[5], 0x2000, "j2 and the attribute again");
want(h::rd16(m, P0 + 0xD8) / 0x100, 0, "j2 +0xD8 is cleared");
want(h::rd16(m, P0 + 0x70) / 0x100, 0, "j2 +0x70 is cleared");
want(h::rd16(m, P0 + 0x71) / 0x100, 0xFF, "j2 and +0x71 stamped $FF");
vectors += 1;
print("j2 ok");

// J3: player 1's constants differ, and an unfinished player 0 is
// skipped whole.
stage(m, 2, 0, 3, 5, 2, 6);
run_it(m);
m.run_until(0, SYM_BLIT, 200000);
let b1sp = m.regs(0)["A7"];
let b1 = [h::rd32(m, b1sp + 8), h::rd32(m, b1sp + 12)];
m.set_reg(0, "pc", h::rd32(m, b1sp));
m.set_reg(0, "a7", b1sp + 4);
want(b1[0], m.address(0, "sis_bonuspanel") + 0x18,
         "j3 player 1 blits sis_bonuspanel[2]");
want(b1[1], 0x2400, "j3 with attribute $2400");
let f1 = pop_over(m, SYM_FMT, 6);
want(f1[0], 5 * 0x64, "j3 its own score is scaled");
want(f1[2], m.read(0, m.address(0, "sis_bonuscol") + 1), "j3 and its own column");
want(f1[5], 0x2400, "j3 and its own attribute");
want(h::rd16(m, P0 + 0x71) / 0x100, 0, "j3 an unfinished player is skipped");
vectors += 1;
print("j3 ok");

// J4: the second walk hands over the long the FIRST walk
// computed, so changing +0x6A in between makes no difference.
// It also stamps +0x70 with $FF, undoing the first walk's clear.
pop_over(m, SYM_HOLD, 1);
pop_over(m, SYM_SOUND, 1);
h::poke16(m, P1 + 0x6A, 0x3E7);
let acc = pop_over(m, SYM_ADD, 2);
want(acc[0], P1, "j4 the second walk hands over the slot");
want(acc[1], 5 * 0x64, "j4 and the score the first walk computed");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "j4");
want(h::rd16(m, P1 + 0x70) / 0x100, 0xFF, "j4 and stamps +0x70 with $FF");
vectors += 1;
print("j4 ok");

// J6: THE OTHER SIDE OF THE TERRAIN GATE, which J1 cannot see. Race 6
// is the last and has nothing after it, so sis_level_enter is not
// called at all and the second walk follows the sound directly. A
// comparison written `<= 6`, or the test dropped, lands here.
stage(m, 3, 5, 0, 0, 2, 6);
run_it(m);
m.run_until(0, SYM_BLIT, 200000);
pop_here(m, 0);
pop_over(m, SYM_FMT, 0);
pop_over(m, SYM_HOLD, 0);
let snd6 = pop_over(m, SYM_SOUND, 1);
want(snd6[0], h::rd32(m, m.address(0, "sis_levelcue") + 5 * 4),
     "j6 race 6 takes the table's sixth long");
m.run_until(0, [SYM_TERRAIN, SYM_ADD, 0x400160], 200000);
want(m.pc(0), SYM_ADD, "j6 race 6 rebuilds no terrain");
vectors += 2;
print("j6 ok");

// J7: THE CLOCK BELOW THE CLAMP IS SCALED AND NOT CLAMPED, which J2
// (sitting on $64) and J3 (at 5) bracket without pinning: $63 exactly
// is the largest clock that passes through, and a clamp written `>=`
// would cut it to the same 9,900 J2 expects. The pair below is the
// only place the two readings differ.
stage(m, 3, 0x63, 0, 0, 2, 1);
run_it(m);
m.run_until(0, SYM_BLIT, 200000);
pop_here(m, 0);
let f63 = pop_over(m, SYM_FMT, 6);
want(f63[0], 0x63 * 0x64, "j7 a clock of $63 is paid in full");
vectors += 1;

stage(m, 3, 0x62, 0, 0, 2, 1);
run_it(m);
m.run_until(0, SYM_BLIT, 200000);
pop_here(m, 0);
let f62 = pop_over(m, SYM_FMT, 6);
want(f62[0], 0x62 * 0x64, "j7 and $62 is paid $62 rather than the clamp");
vectors += 1;
print("j7 ok");

// J8: A NEGATIVE CLOCK IS NOT CLAMPED EITHER, because the compare is
// signed: the ROM pays a negative figure through to the formatter and
// to $28608. An unsigned clamp would read -1 as past $63 and pay 9,900
// where the board pays -100.
stage(m, 3, 0xFFFF, 0, 0, 2, 1);
run_it(m);
m.run_until(0, SYM_BLIT, 200000);
pop_here(m, 0);
let fneg = pop_over(m, SYM_FMT, 6);
want(fneg[0], 0xFFFFFF9C, "j8 a clock of -1 pays -100");
vectors += 1;
print("j8 ok");

print("diff_118d2: " + vectors + " vectors ok");
