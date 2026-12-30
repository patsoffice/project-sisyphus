// diff_1464a.rhai - board differential for $1464A, the one-shot
// cold-boot init. Single caller, $117B2.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1464a.rhai \
//     --machine marblemadness <roms>
//
// WHY IT STEPS OVER EVERY CALLEE, and here it is not only fjs6's
// wall but a hard requirement: $014762 calls $1010A, which is
// `move.w #$2000,sr` - it UNMASKS. On an unbooted machine the
// VBLANK handler then faults, which is the whole of bead
// project-sisyphus-fjs6. Letting that call run would end the
// script. $28DEA and $28DB8 pace frames as well.
//
// So every callee is broken at and returned from by hand, and
// where the ROM uses an answer, D0 is SET at the break to supply
// one. That is what lets this pin the $40D8-driven branches and
// the $41C8 gating without either routine running.
//
// THE DRAIN LOOP AT $014836 DOES NOT TERMINATE ON ITS OWN, and
// this is the find worth recording. It waits a frame, then
// decrements sis_snd_disable, and when ITS OWN decrement reaches
// zero it calls $100E0 - which arms the cell at 300 again. So the
// loop's own countdown can never end it. The exit at $014842 is
// taken only when the cell is ALREADY zero after the wait.
//
// WHAT ZEROES IT IS THE SOUND BOARD, which the descriptor this
// block registers says outright: $228E2 points at "6502 NOT
// RESPONDING!". $100E0 arms the cell and the only thing that clears
// it is the 255 event the BIOS video service posts, popped by
// $10146. So the loop is a board waiting for its 6502 to answer,
// and on a dead one the banner stays up, which is the intent rather
// than a hang. The map cell carries the same reading.
//
// Neither a masked plant nor a host model has that handler, so
// both sides must emulate it. Here the cell is poked at the
// $28DEA break, which is also what pins the exit condition.
//
// THE THREE-WAY BRANCH ON $40000E:
//
//   negative  everything from $01477E to $0147FE is skipped
//   zero      the full banner path, including $28580 and the
//             $2A24 registration of $22A1A, which points at
//             "SOFTWARE EXCEPTION ERROR"
//   positive  $400390 is still cleared and $26B2A still runs, but
//             $014794 skips $28580 and $2A24 and $0147EA skips the
//             $2678 deregistration
//
// EVERY CARTRIDGE CALLEE IS OURS NOW. $11AD8 is sis_scores_default
// and was the last of the ten; what is still Atari's below is the
// six BIOS services, reached through the trampolines on both legs.
// $4420 ($0148CC, a counter write) and $428E ($0148DC, the
// high-score insert) have their answers discarded, so the arm is
// complete without either running, and their arguments are asserted
// so a reader can see what they are handed.
//
// TWO $40D8 ANSWERS DRIVE REAL BRANCHES, which is why that entry
// had to be modeled rather than staged:
//
//   counter $B masked to $FF goes to $4003DE; $E0 or over - a
//     SIGNED compare at $014876 - forces both $4003EA and $4003DE
//     to -1, and under it the cell is masked to its low two bits
//   counter $C goes to $4003DC, and bit 15 set strips that bit and
//     then makes the $4420 and $428E calls

import "mach" as h;

const STK = 0x401280;

const W0 = 0x400000;
const W2 = 0x400002;
const WE = 0x40000E;
const SLOTS = 0x400018;
const MARB = 0x4009A4;
const MASTER = 0x400390;
const F396 = 0x400396;
const F39C = 0x40039C;
const F39E = 0x40039E;
const F3A2 = 0x4003A2;
const F3A8 = 0x4003A8;
const F3AA = 0x4003AA;
const F3AC = 0x4003AC;
const F3B2 = 0x4003B2;
const F3B4 = 0x4003B4;
const F3B8 = 0x4003B8;
const F3DC = 0x4003DC;
const F3DE = 0x4003DE;
const F3E2 = 0x4003E2;
const F3E6 = 0x4003E6;
const F3EA = 0x4003EA;
const F3EE = 0x4003EE;
const F3F0 = 0x4003F0;
const F408 = 0x400408;
const F45C = 0x40045C;
const F45E = 0x40045E;
const F460 = 0x400460;

let vectors = 0;

// WHICH ADDRESS A CALLEE IS AT, AND IT DEPENDS ON THE LEG. On the stock
// image every callee is Atari's, at the ROM address this script has
// always used. On the patched image all TEN cartridge callees are ours
// and sis_boot_init reaches them as C functions, so the patched entry
// is never executed and a break there never fires.
//
// THE SIX BIOS BREAKS NEED NO MAPPING, and that is the trampoline table
// earning its keep: this script breaks at the SERVICE ($2A24, $2678,
// $40D8, $4420, $428E, $41C8) rather than at the thunk, and the port
// reaches each of them through the same thunk the ROM does. The pushed
// arguments land at the service's own sp+4 either way, which is what
// src/biosabi.h promises and what through1 reads.
fn port_sym(rom) {
    if rom == 0x1010A { return "sis_irq_unmask"; }
    if rom == 0x10392 { return "sis_records_free"; }
    if rom == 0x100E0 { return "sis_boot_screen"; }
    if rom == 0x11AD8 { return "sis_scores_default"; }
    if rom == 0x121A6 { return "sis_palette_clear"; }
    if rom == 0x158AC { return "sis_sound_request"; }
    if rom == 0x26B2A { return "sis_lvlpal_load"; }
    if rom == 0x28580 { return "sis_text_init"; }
    if rom == 0x28DB8 { return "sis_frame_hold"; }
    if rom == 0x28DEA { return "sis_frame_wait"; }
    if rom == 0x1464A { return "sis_boot_init"; }
    ""
}

fn brk(m, ported, rom) {
    if !ported { return rom; }
    let s = port_sym(rom);
    if s == "" { return rom; }
    let a = m.address(0, s);
    if a == () || a == 0 {
        throw "diff_1464a: no symbol for " + s;
    }
    a
}

fn leg(ported) {
    let mm = open_lenient("marblemadness", if ported {
        "build/romset-mod"
    } else {
        "build/romset-stock"
    });
    if ported { mm.load_elf("build/rom3.elf"); }
    mm
}

// A DESCRIPTOR, BY LEG. Atari's bytes on the stock leg and our own
// object on the ported one: the port hands the BIOS src/textdesc.c's
// record, which holds the same fields and points at our copy of the
// same text. `make check-desc` is what compares those fields; this
// only says which descriptor the leg passed.
//
// The symbol is resolved rather than tried, so a table the linker
// dropped throws here instead of quietly reading as Atari's address.
fn desc(m, ported, sym, idx, rom) {
    if ported { m.address(0, sym) + idx * 12 } else { rom + idx * 12 }
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Enter $1464A with sentinels in every cell it writes.
fn enter(m, ported, we, b8) {
    h::budget(m, 0);
    h::arm_trap(m);
    h::poke8(m, 0x40000E, we);
    h::poke16(m, 0x4003B8, b8);
    h::poke16(m, 0x400000, 0x5A5A);
    h::poke16(m, 0x400002, 0x5A5A);
    h::poke16(m, 0x400390, 0x5A5A);
    h::poke16(m, 0x400396, 0x5A5A);
    h::poke8(m, 0x40039C, 0x5A);
    h::poke16(m, 0x40039E, 0x5A5A);
    h::poke8(m, 0x4003A2, 0x5A);
    h::poke8(m, 0x4003A8, 0x5A);
    h::poke8(m, 0x4003AA, 0x5A);
    h::poke8(m, 0x4003AC, 0x5A);
    h::poke8(m, 0x4003B2, 0x5A);
    h::poke8(m, 0x4003B4, 0x5A);
    h::poke16(m, 0x4003DC, 0x5A5A);
    h::poke16(m, 0x4003DE, 0x5A5A);
    h::poke8(m, 0x4003E2, 0x5A);
    h::poke8(m, 0x4003E6, 0x5A);
    h::poke16(m, 0x4003EA, 0x5A5A);
    h::poke8(m, 0x4003EE, 0x5A);
    h::poke8(m, 0x4003F0, 0x10);
    h::poke32(m, 0x400408, 0x5A5A5A5A);
    h::poke16(m, 0x40045C, 0x5A5A);
    h::poke8(m, 0x40045E, 0x5A);
    h::poke8(m, 0x400460, 0x5A);
    // The two slots and the two marble records, sentinelled far
    // enough to cover where a THIRD record of each would be: slot
    // 2's +$18 is at +$1DC and marble 2's at +$110, so the "no
    // third record" assertions are about the pass stopping rather
    // than about untouched RAM.
    for j in 0..0x220 {
        h::poke8(m, 0x400018 + j, 0x5A);
    }
    for j in 0..0x140 {
        h::poke8(m, 0x4009A4 + j, 0x5A);
    }
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", brk(m, ported, 0x1464A));
}

fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

fn through(m, callee, what) {
    m.run_until(0, callee, 8);
    step_over(m);
}

fn through1(m, callee, exp, what) {
    m.run_until(0, callee, 8);
    let sp = m.regs(0)["A7"];
    let got = h::rd32(m, sp + 4);
    if got != exp {
        throw what + ": argument " + got + " want " + exp;
    }
    step_over(m);
}

fn answer(m, callee, d0, what) {
    m.run_until(0, callee, 8);
    m.set_reg(0, "d0", d0);
    step_over(m);
}

fn finish(m, what) {
    m.run_until(0, 0x400160, 8);
    h::check_clean(m, what);
}

// The prologue every path runs: the unmask, the frame bump and the
// arm-record reset.
fn prologue(m, ported, what) {
    through(m, brk(m, ported, 0x1010A), what + " unmask");
    through(m, brk(m, ported, 0x10392), what + " arm reset");
}

// The tail every path runs, from the first $40D8 onward. `bcred`
// is what counter $B answers and `copt` what counter $C does.
//
// THE TWO HIGH-SCORE CHECKS ARE EXCLUSIVE, not sequential. $014900
// is a BRA past the second pair, so an EMPTY first record runs
// $11AD8(0) and the routine goes straight to the sound; only an
// occupied first record leads to $41C8(4) at all. The decompiler
// renders the pair as an if/else, which is right, but it reads
// like two independent checks.
fn tail(m, ported, bcred, copt, hisrec, what) {
    answer(m, 0x40D8, bcred, what + " credit counter");
    answer(m, 0x40D8, copt, what + " option counter");
    if (copt & 0x8000) != 0 {
        // Only a set bit 15 reaches these two.
        m.run_until(0, 0x4420, 8);
        let sp = m.regs(0)["A7"];
        let n = h::rd32(m, sp + 4);
        if n != 0x0C {
            throw what + ": 4420 counter " + n + " want 0C";
        }
        step_over(m);
        through1(m, 0x428E, 0, what + " high-score insert");
    }
    // The staged record at $401E00 holds a zero long, so the first
    // check is the empty one and the second pair is skipped.
    answer(m, 0x41C8, hisrec, what + " first high score");
    through1(m, brk(m, ported, 0x11AD8), 0, what + " empty first record");
    // AND THIS IS WHERE THE EXCLUSIVITY IS ACTUALLY CHECKED, which a
    // through1 straight to the sound cue is not: an extra $41C8(4) in
    // between changes no cell and no argument, so a port that ran both
    // checks in sequence passed all 130 vectors. Breaking on BOTH the
    // unpack and the cue and reading which one stopped is what tells
    // the two apart. The vectors that reach here all leave rank 0
    // blank, so $14900's BRA is the only correct answer.
    m.run_until(0, [0x41C8, brk(m, ported, 0x158AC)], 8);
    want(m.pc(0), brk(m, ported, 0x158AC),
         what + " a blank rank 0 ends the high-score check");
    want(h::rd32(m, m.regs(0)["A7"] + 4), 0x61, what + " sound");
    step_over(m);
}

// BOTH IMAGES, SAME VECTORS. Every callee this routine has is ours
// now, so a single-image run would compare Atari with Atari and say
// nothing about the port. The stock leg is the control and the
// patched leg is the subject; brk() above is what points each break
// at whichever of the two is actually there.
for ported in [false, true] {
    let m = leg(ported);

    // ---------------- 1: a negative $40000E skips the block ----------

    // Nothing between $01477E and $0147FE runs, so $400390 keeps its
    // sentinel and no registration happens.
    enter(m, ported, 0xFF, 0);
    prologue(m, ported, "1464a negative");
    through(m, brk(m, ported, 0x28580), "1464a negative descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a negative pace");
    // $4003B8 of zero skips the whole second block.
    tail(m, ported, 0, 0, 0x401E00, "1464a negative");
    finish(m, "1464a negative");
    want(h::rd16(m, MASTER), 0x5A5A,
         "1464a a negative 40000E leaves the master word");
    // Everything in the prologue still ran.
    want(h::rd16(m, W0), 0, "1464a clears the first scroll word");
    want(h::rd16(m, W2), 0, "1464a clears the second");
    want(h::rd16(m, F396), 1, "1464a sets 400396 to 1");
    want(m.read(0, F3A8), 0xFF, "1464a stamps 4003A8");
    want(m.read(0, F3AA), 0xFF, "1464a stamps 4003AA");
    want(m.read(0, F460), 0xFF, "1464a stamps 400460");
    want(h::rd32(m, F408), 0x0040040C, "1464a points 400408 at 40040C");
    want(m.read(0, F39C), 0, "1464a clears 40039C");
    want(h::rd16(m, F45C), 0, "1464a clears 40045C");
    want(m.read(0, F45E), 0, "1464a clears 40045E");
    want(m.read(0, F3E2), 0, "1464a clears 4003E2");
    want(m.read(0, F3E6), 0, "1464a clears 4003E6");
    want(m.read(0, F3EE), 0, "1464a clears 4003EE");
    want(m.read(0, F3B2), 0, "1464a clears 4003B2");
    want(m.read(0, F3B4), 0, "1464a clears 4003B4");
    // THREE frame bumps, on every path: $014768, $01488E between the
    // two counter reads, and $014920.
    want(m.read(0, F3F0), 0x13, "1464a bumps the frame byte three times");
    // The slot pass: two slots $E2 apart.
    want(m.read(0, SLOTS + 0x18), 0, "1464a clears slot 0 status");
    want(m.read(0, SLOTS + 0x6E), 0xFF, "1464a stamps slot 0 at +6E");
    want(m.read(0, SLOTS + 0x70), 0xFF, "1464a stamps slot 0 at +70");
    want(m.read(0, SLOTS + 0x71), 0xFF, "1464a stamps slot 0 at +71");
    want(m.read(0, SLOTS + 0xC0), 0x41, "1464a fills slot 0 at +C0");
    want(m.read(0, SLOTS + 0xC1), 0x41, "1464a fills slot 0 at +C1");
    want(m.read(0, SLOTS + 0xC2), 0x41, "1464a fills slot 0 at +C2");
    want(m.read(0, SLOTS + 0xE2 + 0x18), 0, "1464a clears slot 1 status");
    want(m.read(0, SLOTS + 0xE2 + 0xC0), 0x41, "1464a fills slot 1");
    want(m.read(0, SLOTS + 2 * 0xE2 + 0x18), 0x5A,
         "1464a there is no third slot");
    // And the parallel marble pass, stride $7C.
    want(m.read(0, MARB + 0x18), 0, "1464a clears marble 0 status");
    want(m.read(0, MARB + 0x7C + 0x18), 0, "1464a clears marble 1 status");
    want(m.read(0, MARB + 2 * 0x7C + 0x18), 0x5A,
         "1464a there is no third marble record");
    vectors += 31;

    // ---------------- 2: $40000E of zero, the full state-0 path -----

    enter(m, ported, 0, 0);
    prologue(m, ported, "1464a zero");
    through1(m, brk(m, ported, 0x26B2A), 0, "1464a zero level table");
    through(m, brk(m, ported, 0x28580), "1464a zero first descriptors");
    // $2A24 takes the descriptor, the destination and the attribute.
    m.run_until(0, 0x2A24, 8);
    let sp = m.regs(0)["A7"];
    want(h::rd32(m, sp + 4), desc(m, ported, "sis_faultdesc", 0, 0x00022A1A),
         "1464a zero registers sis_faultdesc");
    want(h::rd32(m, sp + 8), 0x3400, "1464a zero at 3400");
    want(h::rd32(m, sp + 12), 0x28, "1464a zero with attribute 28");
    step_over(m);
    // The first drain: $4003AC was just cleared and $40039E holds $1E,
    // so it waits. Poking $4003AC at the break is the handler.
    m.run_until(0, brk(m, ported, 0x28DEA), 8);
    want(h::rd16(m, F39E), 0x1E, "1464a arms 40039E at 1E");
    want(m.read(0, F3A2), 0, "1464a clears 4003A2 after stamping it");
    h::poke8(m, F3AC, 1);
    step_over(m);
    through1(m, 0x2678, desc(m, ported, "sis_faultdesc", 0, 0x00022A1A),
             "1464a zero deregisters sis_faultdesc");
    through(m, brk(m, ported, 0x121A6), "1464a zero palette clear");
    through(m, brk(m, ported, 0x28580), "1464a zero second descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a zero pace");
    tail(m, ported, 0, 0, 0x401E00, "1464a zero");
    finish(m, "1464a zero");
    want(h::rd16(m, MASTER), 0, "1464a a zero 40000E clears the master word");
    vectors += 9;

    // The first drain also exits when $40039E goes to -1 instead.
    enter(m, ported, 0, 0);
    prologue(m, ported, "1464a f39e");
    through1(m, brk(m, ported, 0x26B2A), 0, "1464a f39e level table");
    through(m, brk(m, ported, 0x28580), "1464a f39e first descriptors");
    through(m, 0x2A24, "1464a f39e registration");
    m.run_until(0, brk(m, ported, 0x28DEA), 8);
    h::poke16(m, F39E, 0xFFFF);
    step_over(m);
    through1(m, 0x2678, desc(m, ported, "sis_faultdesc", 0, 0x00022A1A),
             "1464a f39e deregisters");
    through(m, brk(m, ported, 0x121A6), "1464a f39e palette clear");
    through(m, brk(m, ported, 0x28580), "1464a f39e second descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a f39e pace");
    tail(m, ported, 0, 0, 0x401E00, "1464a f39e");
    finish(m, "1464a f39e");
    vectors += 2;

    // ---------------- 3: a positive $40000E ----------------

    // $400390 is still cleared and $26B2A still runs, but $28580 and
    // the registration are skipped, and so is the deregistration.
    enter(m, ported, 1, 0);
    prologue(m, ported, "1464a positive");
    through1(m, brk(m, ported, 0x26B2A), 0, "1464a positive level table");
    m.run_until(0, brk(m, ported, 0x28DEA), 8);
    // THE OTHER START BUTTON, and the reason this is a 2 where the
    // vector above pokes a 1: $147D2 masks the edge byte with 3, and a
    // port narrowing that to either bit alone passes whichever vector
    // happens to poke the bit it kept. Two vectors, one bit each, is
    // what pins the pair.
    h::poke8(m, F3AC, 2);
    step_over(m);
    through(m, brk(m, ported, 0x121A6), "1464a positive palette clear");
    through(m, brk(m, ported, 0x28580), "1464a positive descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a positive pace");
    tail(m, ported, 0, 0, 0x401E00, "1464a positive");
    finish(m, "1464a positive");
    want(h::rd16(m, MASTER), 0,
         "1464a a positive 40000E still clears the master word");
    vectors += 6;

    // ---------------- 4: the second drain ----------------

    // $4003B8 non-zero runs the second block. Its exit is taken only
    // when the cell is already zero after a wait, so the poke at the
    // break is the VBLANK handler's own countdown.
    enter(m, ported, 0xFF, 2);
    prologue(m, ported, "1464a drain");
    through(m, brk(m, ported, 0x28580), "1464a drain descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a drain pace");
    through1(m, brk(m, ported, 0x26B2A), 0, "1464a drain level table");
    m.run_until(0, 0x2A24, 8);
    sp = m.regs(0)["A7"];
    want(h::rd32(m, sp + 4), desc(m, ported, "sis_sndfaildesc", 0, 0x000228E2),
         "1464a drain registers sis_sndfaildesc");
    want(h::rd32(m, sp + 8), 0x3400, "1464a drain at 3400");
    step_over(m);
    // One wait with the cell left alone: the loop decrements 2 to 1
    // and goes round.
    through(m, brk(m, ported, 0x28DEA), "1464a drain first wait");
    // Second wait, and now the handler lands it on zero, which is the
    // only way out.
    m.run_until(0, brk(m, ported, 0x28DEA), 8);
    want(h::rd16(m, F3B8), 1, "1464a the drain decremented its own cell");
    h::poke16(m, F3B8, 0);
    step_over(m);
    through1(m, 0x2678, desc(m, ported, "sis_sndfaildesc", 0, 0x000228E2),
             "1464a drain deregisters sis_sndfaildesc");
    through(m, brk(m, ported, 0x121A6), "1464a drain palette clear");
    tail(m, ported, 0, 0, 0x401E00, "1464a drain");
    finish(m, "1464a drain");
    vectors += 5;

    // The loop's OWN decrement reaching zero calls $100E0 instead of
    // exiting, which is the finding this script exists to pin.
    enter(m, ported, 0xFF, 1);
    prologue(m, ported, "1464a rearm");
    through(m, brk(m, ported, 0x28580), "1464a rearm descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a rearm pace");
    through1(m, brk(m, ported, 0x26B2A), 0, "1464a rearm level table");
    through(m, 0x2A24, "1464a rearm registration");
    through(m, brk(m, ported, 0x28DEA), "1464a rearm wait");
    // 1 - 1 = 0, so $100E0 is reached rather than the exit.
    m.run_until(0, brk(m, ported, 0x100E0), 8);
    want(h::rd16(m, F3B8), 0, "1464a the drain hit zero by itself");
    step_over(m);
    // And then the loop goes round again, so the exit still needs the
    // cell to be zero at the top - which it is, because $100E0 was
    // stepped over and never re-armed it.
    through1(m, 0x2678, desc(m, ported, "sis_sndfaildesc", 0, 0x000228E2),
             "1464a rearm deregisters");
    through(m, brk(m, ported, 0x121A6), "1464a rearm palette clear");
    tail(m, ported, 0, 0, 0x401E00, "1464a rearm");
    finish(m, "1464a rearm");
    vectors += 3;

    // ---------------- 5: the two counter answers ----------------

    // Counter $B at or over $E0 - a SIGNED compare - forces both
    // $4003EA and $4003DE to -1.
    enter(m, ported, 0xFF, 0);
    prologue(m, ported, "1464a credit high");
    through(m, brk(m, ported, 0x28580), "1464a credit high descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a credit high pace");
    tail(m, ported, 0xE0, 0, 0x401E00, "1464a credit high");
    finish(m, "1464a credit high");
    want(h::rd16(m, F3EA), 0xFFFF, "1464a an E0 credit forces 4003EA to -1");
    want(h::rd16(m, F3DE), 0xFFFF, "1464a and 4003DE with it");
    vectors += 2;

    // Under $E0 the cell keeps only its low two bits.
    enter(m, ported, 0xFF, 0);
    prologue(m, ported, "1464a credit low");
    through(m, brk(m, ported, 0x28580), "1464a credit low descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a credit low pace");
    tail(m, ported, 0xDF, 0, 0x401E00, "1464a credit low");
    finish(m, "1464a credit low");
    want(h::rd16(m, F3DE), 3, "1464a DF masks to its low two bits");
    want(h::rd16(m, F3EA), 0, "1464a and leaves 4003EA at the cleared 0");
    vectors += 2;

    // The masking is to a BYTE first, so a wide answer loses its high
    // half before the $E0 test ever sees it.
    //
    // $0100 AND NOT $FF02, which this vector answered for as long as it
    // has existed and which cannot tell the two readings apart: the
    // $E0 test sends both down the low road and the `and` with 3 then
    // erases the high half anyway, so widening the mask to a word
    // passes. $0100 is where they part - a byte mask makes it 0 and
    // takes the low road, a word mask makes it 256, which is over $E0,
    // and the cell comes out at -1 instead.
    enter(m, ported, 0xFF, 0);
    prologue(m, ported, "1464a credit wide");
    through(m, brk(m, ported, 0x28580), "1464a credit wide descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a credit wide pace");
    tail(m, ported, 0x0100, 0, 0x401E00, "1464a credit wide");
    finish(m, "1464a credit wide");
    want(h::rd16(m, F3DE), 0, "1464a a wide credit answer is masked to FF");
    want(h::rd16(m, F3EA), 0, "1464a so it is not read as free play");
    vectors += 2;

    // Counter $C with bit 15 set strips that bit and makes the two
    // staged calls; tail() asserts their arguments.
    enter(m, ported, 0xFF, 0);
    prologue(m, ported, "1464a opt");
    through(m, brk(m, ported, 0x28580), "1464a opt descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a opt pace");
    tail(m, ported, 0, 0x8123, 0x401E00, "1464a opt");
    finish(m, "1464a opt");
    want(h::rd16(m, F3DC), 0x0123, "1464a bit 15 is stripped from 4003DC");
    vectors += 2;

    // ---------------- 6: the high-score gating ----------------

    // A record whose first long is NON-zero suppresses that $11AD8
    // call. Staging a non-zero long at the record the answer points at
    // is how that is driven.
    enter(m, ported, 0xFF, 0);
    h::poke32(m, 0x401E00, 0x11111111);
    h::poke32(m, 0x401E20, 0);
    prologue(m, ported, "1464a held");
    through(m, brk(m, ported, 0x28580), "1464a held descriptors");
    through1(m, brk(m, ported, 0x28DB8), 0x3C, "1464a held pace");
    answer(m, 0x40D8, 0, "1464a held credit counter");
    answer(m, 0x40D8, 0, "1464a held option counter");
    answer(m, 0x41C8, 0x401E00, "1464a held first high score");
    // No $11AD8 for the first, because the long is non-zero.
    answer(m, 0x41C8, 0x401E20, "1464a held second high score");
    through1(m, brk(m, ported, 0x11AD8), 4,
             "1464a held only the second check runs");
    through1(m, brk(m, ported, 0x158AC), 0x61, "1464a held sound");
    finish(m, "1464a held");
    vectors += 2;
}

print("diff_1464a ok: " + vectors + " vectors");
