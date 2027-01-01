// diff_1101e.rhai - board differential for $1101E, the master state
// machine at $400390.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1101e.rhai \
//     --machine marblemadness <roms>
//
// Seven arms, reached through a jump table at $011062 whose word
// entries are relative to the table itself:
//
//   state 0  $0111B8    state 4  $0111C2
//   state 1  $0110EA    state 5  $011070
//   state 2  $011202    state 6  $0113D0
//   state 3  $011332
//
// Three registers carry cells throughout: A2 is $400018 (the slot
// base, also reached as +$6E, +$BC and +$19E), A3 is $400390 (the
// master word itself) and A4 is $40075A (the timer).
//
// $011034 and $01104C bound the table SIGNED - below 0 or above 6
// falls past every arm to the tail, which for this routine is a
// bare return rather than a call.
//
// WHY IT STEPS OVER EVERY CALLEE. project-sisyphus-fjs6's wall:
// $28DEA and $28DB8 pace on the $400016 VBLANK spin, $11428 and
// $10504 wait too, and seven of the callees are not ported at all.
// Breaking at each one and returning from it by hand -
// diff_11428.rhai's technique - makes the dispatch, the call order
// and the arguments the observable, which is what this routine
// owns.
//
// AND IT GOES ONE STEP FURTHER: at a break, D0 can be SET before
// returning, which simulates the callee's answer. That is what
// lets this script pin the two arms whose control flow depends on
// a routine nobody has ported yet - state 4 on $16A20's effect and
// state 2 on $11B18's answers - entirely from the board.
//
// FOUR FINDINGS WORTH THE VECTORS.
//
//   1. STATE 2 HAS DEAD CODE, and the decompiler hides it. $0112A8
//      and $0112AA turn "did the two $4686 answers match" into a
//      0 or 1 with SEQ then NEG.B, and $0112AE then compares that
//      against NINE. The branch is therefore always taken and the
//      block at $0112B6-$0112C8 - which would zero whichever of
//      $4000D4 and $4001B6 is smaller - CAN NEVER RUN. Ghidra
//      renders it as `if ((cVar2 == cVar3) == true)`, which reads
//      like a live test. Vector set 2b forces the two answers
//      equal at the breaks and shows both cells survive.
//   2. STATE 3'S BOUND IS INCLUSIVE AND SIGNED. $0113B6 is a
//      CMP.W against 5 with BGE, so $400394 of exactly 5 still
//      takes $10504 and state 0; 6 and above goes to state 6.
//   3. STATE 1'S ROTATION WRAPS AT 2, not at 3. $011188's CMP.W
//      against 2 with BGE leaves $400392 alone when it is 2 or
//      less and clears it only when it has passed 2.
//   4. STATE 4 SAVES $400008 BEFORE CLEARING IT and restores that
//      saved byte only on the $400390 == 0 path. Ghidra hoists the
//      read into the function prologue, which makes it look like
//      something every arm does; it is state 4's alone.
//
// The scheduling trap this ROM uses everywhere is here five times
// over - $0110A2, $0112B0, $0112F4, $0113BC and $011126 put the
// stack cleanup BETWEEN a compare and its branch, which is safe
// only because ADDQ and LEA onto an address register leave the
// condition codes alone.

import "mach" as h;

const STK = 0x401280;

const MASTER = 0x400390;
const SETUP = 0x400392;
const TIMER = 0x40075A;
const SLOTS = 0x400018;
const F86 = 0x400086;
const F3E2 = 0x4003E2;
const F3E4 = 0x4003E4;
const F3E8 = 0x4003E8;
const F3EA = 0x4003EA;
const F3EE = 0x4003EE;
const F3F0 = 0x4003F0;
const F3A4 = 0x4003A4;
const F3AC = 0x4003AC;
const F394 = 0x400394;
const F396 = 0x400396;
const F460 = 0x400460;
const F39A = 0x40039A;
const F768 = 0x400768;
const W6 = 0x400006;
const W8 = 0x400008;
const WA = 0x40000A;
const BALL0 = 0x4000D4;
const BALL1 = 0x4001B6;
const T54 = 0x400654;
const T56 = 0x400656;
const T58 = 0x400658;

let vectors = 0;

// WHICH ADDRESS A CALLEE IS AT, AND IT DEPENDS ON THE LEG. On the
// stock image every callee is Atari's, at the ROM address this script
// has always used. On the patched image twenty-two of them are OURS, and
// our $1101E calls them as C functions: the patched ROM entry is never
// executed, so a break there never fires. NONE OF THE CARTRIDGE CALLEES
// IS ATARI'S ANY MORE - $11B18 was the last and is sis_initials_enter
// below. The four BIOS routines still are, and this script breaks at the
// SERVICE ($2678, $4686, $3F78, $4790) rather than at the thunk, so
// those four work unchanged on both legs.
//
// KEEPING THIS LIST IS PART OF PORTING A CALLEE, not a follow-up. A
// routine missing from port_sym below is still broken at its ROM
// address on the patched leg, where nothing executes it any more, and
// the run dies as "the watchdog reset the machine before cpu 0 reached
// $0xxxxx" rather than as anything naming the real cause. $18A88 did
// exactly that. The comment above also claimed $12186 was Atari's long
// after it was mapped, so trust the table, not the prose.
fn port_sym(rom) {
    if rom == 0x10504 { return "sis_round_start"; }
    if rom == 0x10FCE { return "sis_frame_drive"; }
    if rom == 0x158AC { return "sis_sound_request"; }
    if rom == 0x11428 { return "sis_screen_blank"; }
    if rom == 0x10456 { return "sis_game_start"; }
    if rom == 0x16EC6 { return "sis_level_enter"; }
    if rom == 0x11654 { return "sis_credits_page"; }
    if rom == 0x28232 { return "sis_coin_line"; }
    if rom == 0x11452 { return "sis_attract_step"; }
    if rom == 0x28DEA { return "sis_frame_wait"; }
    if rom == 0x26B2A { return "sis_lvlpal_load"; }
    if rom == 0x288F8 { return "sis_288f8"; }
    if rom == 0x15884 { return "sis_15884"; }
    if rom == 0x118D2 { return "sis_bonus_show"; }
    if rom == 0x121A6 { return "sis_palette_clear"; }
    if rom == 0x28580 { return "sis_text_init"; }
    if rom == 0x28C7E { return "sis_alpha_clear"; }
    if rom == 0x28CA6 { return "sis_mob_reset"; }
    if rom == 0x12174 { return "sis_tiles_clear"; }
    if rom == 0x12186 { return "sis_tiles_clear_cols"; }
    if rom == 0x28DB8 { return "sis_frame_hold"; }
    if rom == 0x18A88 { return "sis_final_tally"; }
    if rom == 0x11B18 { return "sis_initials_enter"; }
    ""
}

fn brk(m, ported, rom) {
    if !ported { return rom; }
    let s = port_sym(rom);
    if s == "" { return rom; }
    m.address(0, s)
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

// Enter $1101E with the master word set and sentinels everywhere an
// arm might write. Nothing else is staged: no callee ever runs.
// A limit of 0 resets unconditionally, which this script needs:
// its vectors are long enough that the eight-frame watchdog budget
// has to restart at each one rather than only once a frame has
// elapsed. reset() clears work RAM, so every cell is staged below.
fn enter(m, ported, state) {
    h::budget(m, 0);
    h::arm_trap(m);
    h::poke16(m, 0x400390, state);
    h::poke16(m, 0x400392, 0x5A5A);
    h::poke16(m, 0x40075A, 0x5A5A);
    h::poke8(m, 0x400086, 0x5A);
    h::poke8(m, 0x4003E2, 0x5A);
    h::poke8(m, 0x4003E4, 0x5A);
    h::poke8(m, 0x4003E8, 0x5A);
    h::poke16(m, 0x4003EA, 0x5A5A);
    h::poke8(m, 0x4003EE, 0x5A);
    h::poke8(m, 0x4003F0, 0x10);
    h::poke8(m, 0x4003A4, 0x5A);
    h::poke8(m, 0x4003AC, 0x5A);
    h::poke16(m, 0x400394, 0x5A5A);
    h::poke16(m, 0x400396, 0x5A5A);
    h::poke8(m, 0x400460, 0x5A);
    h::poke8(m, 0x40039A, 0x5A);
    h::poke16(m, 0x400768, 0x5A5A);
    h::poke8(m, 0x400006, 0x5A);
    h::poke8(m, 0x400008, 0x5A);
    h::poke8(m, 0x40000A, 0x5A);
    h::poke32(m, 0x4000D4, 0x5A5A5A5A);
    h::poke32(m, 0x4001B6, 0x5A5A5A5A);
    h::poke8(m, 0x400654, 0);
    h::poke8(m, 0x400656, 0);
    h::poke8(m, 0x400658, 0);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", if ported {
        m.address(0, "sis_game_step")
    } else {
        0x1101E
    });
}

fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

// Break at a callee and step out.
fn through(m, ported, callee, what) {
    m.run_until(0, brk(m, ported, callee), 8);
    step_over(m);
}

// Break at a callee, check its first long argument, step out.
fn through1(m, ported, callee, exp, what) {
    m.run_until(0, brk(m, ported, callee), 8);
    let sp = m.regs(0)["A7"];
    let got = h::rd32(m, sp + 4);
    if got != exp {
        throw what + ": argument " + got + " want " + exp;
    }
    step_over(m);
}

// Break at a callee and hand back an answer in D0.
fn answer(m, ported, callee, d0, what) {
    m.run_until(0, brk(m, ported, callee), 8);
    m.set_reg(0, "d0", d0);
    step_over(m);
}

// ALREADY THERE IS NOT AN ERROR, AND A TAIL CALL IS WHY. Where an arm's
// LAST act is a call, GCC emits a jump rather than a jsr-then-rts: our
// $1101E reaches sis_frame_drive at $3A49A with `jmp`, so the return
// address on the stack at that symbol's entry is $1101E's OWN - $400160
// - and step_over lands on it directly. Atari's copy pays the jsr and
// returns through its own epilogue, so on that leg there is still a
// stretch to run. Both end in the same place with the same state, which
// is what check_clean then reads; running until a PC the machine is
// already sitting at would execute the trap word instead.
fn finish(m, what) {
    if m.pc(0) != 0x400160 {
        m.run_until(0, 0x400160, 8);
    }
    h::check_clean(m, what);
}

// BOTH IMAGES, AND THE EXPECTATIONS ARE THE SAME ON EACH. Every want()
// below was derived from the disassembly rather than from either run, so
// running the vectors twice asks both Atari's routine and ours to match
// the same reading - a stronger claim than comparing the two to each
// other, which would pass if both were wrong the same way.
for ported in [false, true] {
    let m = leg(ported);
    let before = vectors;
    // ---------------- out of range ----------------

    // The table is bounded signed and the tail is a bare return, so an
    // out-of-range master word changes nothing at all.
    enter(m, ported, 0xFFFF);
    finish(m, "1101e negative");
    want(h::rd16(m, SETUP), 0x5A5A, "1101e a negative state writes nothing");
    want(m.read(0, F3F0), 0x10, "1101e nor bumps the frame byte");
    vectors += 2;

    enter(m, ported, 7);
    finish(m, "1101e above");
    want(h::rd16(m, SETUP), 0x5A5A, "1101e state 7 writes nothing");
    vectors += 1;

    // ---------------- state 0 ----------------

    enter(m, ported, 0);
    through(m, ported, 0x10FCE, "1101e state0 frame");
    finish(m, "1101e state0");
    want(h::rd16(m, MASTER), 0, "1101e state 0 leaves the master word");
    vectors += 2;

    // ---------------- state 5, every callee already ported ----------

    // $400396 of 1 picks jingle $62; anything else picks $63.
    enter(m, ported, 5);
    h::poke16(m, F396, 1);
    through1(m, ported, 0x158AC, 2, "1101e state5 first sound");
    through1(m, ported, 0x158AC, 0, "1101e state5 second sound");
    through(m, ported, 0x11428, "1101e state5 clear-down");
    through1(m, ported, 0x158AC, 0x62, "1101e state5 picks 62 for 400396 of 1");
    through(m, ported, 0x10456, "1101e state5 slot reset");
    through(m, ported, 0x16EC6, "1101e state5 level setup");
    through(m, ported, 0x10504, "1101e state5 round prep");
    finish(m, "1101e state5");
    want(m.read(0, F86), 0xFF, "1101e state 5 sets 400086 to FF");
    want(m.read(0, F3E2), 0, "1101e state 5 clears 4003E2");
    want(h::rd16(m, MASTER), 0, "1101e state 5 falls to state 0");
    // $400394 takes the SIGN-EXTENDED byte from sis_startlevel. The
    // ported leg reads our array; the stock leg has no ELF of ours, so
    // it keeps Atari's $1F1C8.
    let rom = m.read(0, if ported {
        m.address(0, "sis_startlevel")
    } else {
        0x1F1C8
    });
    let expect = rom;
    if rom > 0x7F {
        expect = 0x10000 - (0x100 - rom);
    }
    want(h::rd16(m, F394), expect,
         "1101e state 5 takes 400394 from the 1F1C8 byte");
    vectors += 11;

    enter(m, ported, 5);
    h::poke16(m, F396, 2);
    through1(m, ported, 0x158AC, 2, "1101e state5b first sound");
    through1(m, ported, 0x158AC, 0, "1101e state5b second sound");
    through(m, ported, 0x11428, "1101e state5b clear-down");
    through1(m, ported, 0x158AC, 0x63, "1101e state5 picks 63 otherwise");
    through(m, ported, 0x10456, "1101e state5b slot reset");
    through(m, ported, 0x16EC6, "1101e state5b level setup");
    through(m, ported, 0x10504, "1101e state5b round prep");
    finish(m, "1101e state5b");
    vectors += 8;

    // ---------------- state 1 ----------------

    // $4003EE of 1 with $4003EA at or above $18 deregisters the three
    // flavor-B descriptors and forces the timer to -1.
    enter(m, ported, 1);
    h::poke8(m, F3EE, 1);
    h::poke16(m, F3EA, 0x18);
    h::poke16(m, SETUP, 2);
    through1(m, ported, 0x2678,
             desc(m, ported, "sis_push1start", 0, 0x00022A56), "1101e state1 dereg one");
    through1(m, ported, 0x2678,
             desc(m, ported, "sis_push1start", 1, 0x00022A56), "1101e state1 dereg two");
    through1(m, ported, 0x2678,
             desc(m, ported, "sis_push1start", 2, 0x00022A56), "1101e state1 dereg three");
    // The timer is -1, and $400392 of 2 takes the $11654 branch.
    through(m, ported, 0x11654, "1101e state1 loader");
    through(m, ported, 0x28232, "1101e state1 attract");
    finish(m, "1101e state1");
    want(h::rd16(m, TIMER), 0, "1101e state 1 clears the timer after the kick");
    want(h::rd16(m, SETUP), 2, "1101e the 11654 branch leaves 400392 at 2");
    want(m.read(0, F86), 0x5A, "1101e the 11654 branch writes no 400086");
    vectors += 8;

    // $400392 other than 2 takes the $11452 branch, which also stamps
    // $400086 and forces $400392 to 2.
    enter(m, ported, 1);
    h::poke8(m, F3EE, 1);
    h::poke16(m, F3EA, 0x18);
    h::poke16(m, SETUP, 0);
    through1(m, ported, 0x2678,
             desc(m, ported, "sis_push1start", 0, 0x00022A56), "1101e state1b dereg one");
    through1(m, ported, 0x2678,
             desc(m, ported, "sis_push1start", 1, 0x00022A56), "1101e state1b dereg two");
    through1(m, ported, 0x2678,
             desc(m, ported, "sis_push1start", 2, 0x00022A56), "1101e state1b dereg three");
    through(m, ported, 0x11452, "1101e state1b setup machine");
    through(m, ported, 0x28232, "1101e state1b attract");
    finish(m, "1101e state1b");
    want(m.read(0, F86), 0xFF, "1101e the 11452 branch stamps 400086");
    want(h::rd16(m, SETUP), 2, "1101e and forces 400392 to 2");
    vectors += 7;

    // $17 is below the bound, so no dereg and no kick; with $4003EE
    // non-zero and not 1 the second test is skipped as well, so the
    // timer keeps the value it came in with.
    enter(m, ported, 1);
    h::poke8(m, F3EE, 1);
    h::poke16(m, F3EA, 0x17);
    h::poke16(m, TIMER, 5);
    through(m, ported, 0x28232, "1101e state1c attract");
    finish(m, "1101e state1c");
    want(h::rd16(m, TIMER), 4, "1101e 17 does not kick, so the timer counts");
    vectors += 2;

    // $4003EE of 0 with $4003EA at or above $0C forces the timer to -1
    // without any dereg.
    enter(m, ported, 1);
    h::poke8(m, F3EE, 0);
    h::poke16(m, F3EA, 0x0C);
    h::poke16(m, SETUP, 2);
    through(m, ported, 0x11654, "1101e state1d loader");
    through(m, ported, 0x28232, "1101e state1d attract");
    finish(m, "1101e state1d");
    want(h::rd16(m, TIMER), 0, "1101e the 4003EE-zero path also kicks");
    vectors += 3;

    // $0B is one short of that bound.
    enter(m, ported, 1);
    h::poke8(m, F3EE, 0);
    h::poke16(m, F3EA, 0x0B);
    h::poke16(m, TIMER, 5);
    through(m, ported, 0x28232, "1101e state1e attract");
    finish(m, "1101e state1e");
    want(h::rd16(m, TIMER), 4, "1101e 0B does not kick");
    vectors += 2;

    // The countdown: a timer of 1 reaches zero and rotates $400392,
    // which wraps only once it has PASSED 2.
    enter(m, ported, 1);
    h::poke8(m, F3EE, 0x5A);
    h::poke16(m, F3EA, 0);
    h::poke16(m, TIMER, 1);
    h::poke16(m, SETUP, 2);
    through(m, ported, 0x28232, "1101e rotate attract");
    through(m, ported, 0x11452, "1101e rotate setup machine");
    // The rotation lands $400392 on 0, and the master word is still 1,
    // so the arm's own tail reaches the frame driver as well.
    through(m, ported, 0x10FCE, "1101e rotate frame driver");
    finish(m, "1101e rotate");
    want(h::rd16(m, TIMER), 0, "1101e the countdown reached zero");
    want(h::rd16(m, SETUP), 0, "1101e 400392 of 2 rotates to 0");
    vectors += 4;

    enter(m, ported, 1);
    h::poke8(m, F3EE, 0x5A);
    h::poke16(m, F3EA, 0);
    h::poke16(m, TIMER, 1);
    h::poke16(m, SETUP, 1);
    through(m, ported, 0x28232, "1101e rotate2 attract");
    through(m, ported, 0x11452, "1101e rotate2 setup machine");
    finish(m, "1101e rotate2");
    want(h::rd16(m, SETUP), 2, "1101e 400392 of 1 rotates to 2 and stays");
    vectors += 3;

    // With $400392 at 0 and the master word still 1, the frame driver
    // runs at the end of the arm.
    enter(m, ported, 1);
    h::poke8(m, F3EE, 0x5A);
    h::poke16(m, F3EA, 0);
    h::poke16(m, TIMER, 0);
    h::poke16(m, SETUP, 0);
    through(m, ported, 0x28232, "1101e state1f attract");
    through(m, ported, 0x10FCE, "1101e state1f frame driver");
    finish(m, "1101e state1f");
    vectors += 3;

    // ---------------- state 4 ----------------

    // $16A20's effect on the master word decides the tail, so D0 is
    // irrelevant here and the word itself is what matters. Poking it
    // at the break is how both tails get pinned without running the
    // interval, which on either side takes 420 frames of holds.
    //
    // THE BREAK IS PER LEG NOW THAT $16A20 IS PORTED. Our $1101E calls
    // sis_round_over by symbol, so the ROM entry is never fetched and
    // the run would carry straight on through the whole interval
    // instead of stopping - every vector below would then measure the
    // routine's real effect rather than the poked one.
    let over = if ported {
        m.address(0, "sis_round_over")
    } else {
        0x16A20
    };
    enter(m, ported, 4);
    h::poke8(m, W8, 0x77);
    through(m, ported, 0x28DEA, "1101e state4 frame wait");
    m.run_until(0, [over], 8);
    want(m.read(0, W8), 0, "1101e state 4 clears 400008 before the call");
    want(m.read(0, F39A), 1, "1101e state 4 raises 40039A");
    h::poke16(m, MASTER, 0);
    step_over(m);
    finish(m, "1101e state4");
    want(m.read(0, W8), 0x77,
         "1101e state 4 restores the SAVED 400008 when the word is 0");
    want(h::rd16(m, MASTER), 0, "1101e and leaves the master word at 0");
    vectors += 5;

    enter(m, ported, 4);
    h::poke8(m, W8, 0x77);
    through(m, ported, 0x28DEA, "1101e state4b frame wait");
    m.run_until(0, [over], 8);
    h::poke16(m, MASTER, 3);
    step_over(m);
    finish(m, "1101e state4b");
    want(h::rd16(m, MASTER), 2,
         "1101e a non-zero word sends state 4 to state 2");
    want(m.read(0, F460), 0xFF, "1101e and stamps 400460");
    want(m.read(0, W8), 0, "1101e leaving 400008 cleared, not restored");
    vectors += 4;

    // ---------------- state 2 ----------------

    // The seven $4790 arguments. $4003A4 of 1 makes the first index 2
    // and the second 3 - 2 = 1.
    enter(m, ported, 2);
    h::poke8(m, F3A4, 1);
    h::poke16(m, F396, 2);
    h::poke32(m, BALL0, 0x11112222);
    h::poke32(m, BALL1, 0x33334444);
    h::poke8(m, T54, 1);
    h::poke8(m, T56, 2);
    h::poke8(m, T58, 0x80);
    m.run_until(0, 0x4790, 8);
    let sp = m.regs(0)["A7"];
    want(h::rd32(m, sp + 4), 0x11112222, "1101e 4790 arg0 is the first ball");
    want(h::rd32(m, sp + 8), 2, "1101e 4790 arg1 is the first index");
    want(h::rd32(m, sp + 12), 0x33334444, "1101e 4790 arg2 is the second ball");
    want(h::rd32(m, sp + 16), 1, "1101e 4790 arg3 is 3 minus the first");
    want(h::rd32(m, sp + 20), 1, "1101e 4790 arg4 is the 400654 byte");
    want(h::rd32(m, sp + 24), 2, "1101e 4790 arg5 is the 400656 byte");
    want(h::rd32(m, sp + 28), 0xFFFFFF80,
         "1101e 4790 arg6 sign-extends the 400658 byte");
    step_over(m);
    want(m.read(0, F3AC), 0, "1101e state 2 clears 4003AC");
    vectors += 8;

    through(m, ported, 0x11428, "1101e state2 clear-down");
    through1(m, ported, 0x26B2A, 0, "1101e state2 level table");
    // Both $4686 answers forced EQUAL, which would fire the block at
    // $0112B6 if that block were reachable. It is not: the boolean is
    // compared against 9.
    answer(m, ported, 0x4686, 5, "1101e state2 first classify");
    answer(m, ported, 0x4686, 5, "1101e state2 second classify");
    answer(m, ported, 0x11B18, 0, "1101e state2 first check");
    answer(m, ported, 0x11B18, 0, "1101e state2 second check");
    through(m, ported, 0x3F78, "1101e state2 budget");
    through(m, ported, 0x288F8, "1101e state2 sound pick");
    through(m, ported, 0x11452, "1101e state2 setup machine");
    finish(m, "1101e state2");
    want(h::rd32(m, BALL0), 0x11112222,
         "1101e the dead block does not zero the first ball");
    want(h::rd32(m, BALL1), 0x33334444,
         "1101e nor the second, even with equal answers");
    want(h::rd16(m, MASTER), 1, "1101e state 2 falls to state 1");
    want(h::rd16(m, F394), 1, "1101e state 2 sets 400394 to 1");
    want(h::rd16(m, SETUP), 2, "1101e state 2 sets 400392 to 2");
    want(h::rd16(m, TIMER), 0x96, "1101e state 2 arms the timer at 96");
    want(m.read(0, F3E4), 0, "1101e state 2 clears 4003E4");
    vectors += 16;

    // $400396 of 1 makes BOTH indices 0.
    enter(m, ported, 2);
    h::poke8(m, F3A4, 1);
    h::poke16(m, F396, 1);
    h::poke32(m, BALL0, 0x11112222);
    h::poke32(m, BALL1, 0x33334444);
    m.run_until(0, 0x4790, 8);
    sp = m.regs(0)["A7"];
    want(h::rd32(m, sp + 8), 0, "1101e 400396 of 1 zeroes the first index");
    want(h::rd32(m, sp + 16), 0, "1101e and the second index too");
    step_over(m);
    vectors += 2;

    // A non-1 $4003A4 makes the first index 1 and the second 2.
    enter(m, ported, 2);
    h::poke8(m, F3A4, 0);
    h::poke16(m, F396, 2);
    m.run_until(0, 0x4790, 8);
    sp = m.regs(0)["A7"];
    want(h::rd32(m, sp + 8), 1, "1101e a non-1 4003A4 gives a first index of 1");
    want(h::rd32(m, sp + 16), 2, "1101e and a second of 2");
    step_over(m);
    vectors += 2;

    // A non-zero answer from EITHER $11B18 suppresses the trailing
    // $11452. Reaching the trap without it is the proof.
    enter(m, ported, 2);
    h::poke8(m, F3A4, 0);
    h::poke16(m, F396, 2);
    h::poke16(m, F3EA, 0xFFFF);
    through(m, ported, 0x4790, "1101e state2c audit");
    through(m, ported, 0x11428, "1101e state2c clear-down");
    through1(m, ported, 0x26B2A, 0, "1101e state2c level table");
    answer(m, ported, 0x4686, 1, "1101e state2c first classify");
    answer(m, ported, 0x4686, 2, "1101e state2c second classify");
    answer(m, ported, 0x11B18, 1, "1101e state2c first check");
    answer(m, ported, 0x11B18, 0, "1101e state2c second check");
    // $4003EA of -1 skips the budget call entirely.
    through(m, ported, 0x288F8, "1101e state2c sound pick");
    finish(m, "1101e state2c");
    want(h::rd16(m, F3EA), 0xFFFF,
         "1101e a 4003EA of -1 is left alone, with no budget call");
    want(h::rd16(m, MASTER), 1, "1101e state 2 still falls to state 1");
    vectors += 10;

    // ---------------- state 3 ----------------

    // $400394 of 3 adds the $11 jingle; the bound at 5 is inclusive,
    // so 4 becomes 5 and still takes $10504 and state 0.
    enter(m, ported, 3);
    h::poke16(m, F394, 3);
    through(m, ported, 0x15884, "1101e state3 death sound");
    through1(m, ported, 0x158AC, 0x11, "1101e state3 jingle for 400394 of 3");
    through(m, ported, 0x118D2, "1101e state3 unported leaf");
    through(m, ported, 0x28DEA, "1101e state3 frame wait");
    through(m, ported, 0x121A6, "1101e state3 palette clear");
    through(m, ported, 0x12186, "1101e state3 strided clear");
    through(m, ported, 0x28580, "1101e state3 descriptors");
    through1(m, ported, 0x28C7E, 0, "1101e state3 text blank from row 0");
    through(m, ported, 0x28CA6, "1101e state3 object list");
    through(m, ported, 0x10504, "1101e state3 round prep");
    finish(m, "1101e state3");
    want(h::rd16(m, F768), 0xFFFF, "1101e state 3 sets 400768 to -1");
    want(h::rd16(m, F394), 4, "1101e state 3 bumps 400394");
    want(m.read(0, F39A), 1, "1101e state 3 raises 40039A");
    want(m.read(0, F3F0), 0x11, "1101e state 3 bumps the frame byte");
    want(m.read(0, F460), 0xFF, "1101e state 3 stamps 400460");
    want(m.read(0, W6), 0, "1101e state 3 clears 400006");
    want(m.read(0, W8), 0, "1101e state 3 clears 400008");
    want(m.read(0, WA), 0, "1101e state 3 clears 40000A");
    want(h::rd16(m, MASTER), 0, "1101e state 3 under the bound goes to 0");
    vectors += 19;

    // $400394 of 4 becomes 5, which is still at the bound.
    enter(m, ported, 3);
    h::poke16(m, F394, 4);
    through(m, ported, 0x15884, "1101e state3b death sound");
    through(m, ported, 0x118D2, "1101e state3b unported leaf");
    through(m, ported, 0x28DEA, "1101e state3b frame wait");
    through(m, ported, 0x121A6, "1101e state3b palette clear");
    through(m, ported, 0x12186, "1101e state3b strided clear");
    through(m, ported, 0x28580, "1101e state3b descriptors");
    through1(m, ported, 0x28C7E, 0, "1101e state3b text blank");
    through(m, ported, 0x28CA6, "1101e state3b object list");
    through(m, ported, 0x10504, "1101e state3b round prep");
    finish(m, "1101e state3b");
    want(h::rd16(m, F394), 5, "1101e 400394 of 4 becomes 5");
    want(h::rd16(m, MASTER), 0, "1101e and 5 is still under the bound");
    vectors += 11;

    // 5 becomes 6, which passes it and goes to state 6 with no prep.
    enter(m, ported, 3);
    h::poke16(m, F394, 5);
    through(m, ported, 0x15884, "1101e state3c death sound");
    through(m, ported, 0x118D2, "1101e state3c unported leaf");
    through(m, ported, 0x28DEA, "1101e state3c frame wait");
    through(m, ported, 0x121A6, "1101e state3c palette clear");
    through(m, ported, 0x12186, "1101e state3c strided clear");
    through(m, ported, 0x28580, "1101e state3c descriptors");
    through1(m, ported, 0x28C7E, 0, "1101e state3c text blank");
    through(m, ported, 0x28CA6, "1101e state3c object list");
    finish(m, "1101e state3c");
    want(h::rd16(m, F394), 6, "1101e 400394 of 5 becomes 6");
    want(h::rd16(m, MASTER), 6, "1101e which sends state 3 to state 6");
    vectors += 11;

    // A $400394 that is not 3 makes no jingle call at all - reaching
    // $118D2 as the first call after the death sound proves it.
    enter(m, ported, 3);
    h::poke16(m, F394, 1);
    through(m, ported, 0x15884, "1101e state3d death sound");
    through(m, ported, 0x118D2, "1101e state3d goes straight to the leaf");
    vectors += 1;

    // ---------------- state 6 ----------------

    enter(m, ported, 6);
    through(m, ported, 0x12174, "1101e state6 playfield clear");
    through1(m, ported, 0x26B2A, 0, "1101e state6 level table");
    through1(m, ported, 0x158AC, 0x1B, "1101e state6 sound");
    through(m, ported, 0x18A88, "1101e state6 game-over tally");
    through1(m, ported, 0x28DB8, 0xB4, "1101e state6 paces 180 frames");
    finish(m, "1101e state6");
    want(m.read(0, W6), 0, "1101e state 6 clears 400006");
    want(m.read(0, W8), 0, "1101e state 6 clears 400008");
    want(m.read(0, WA), 0, "1101e state 6 clears 40000A");
    want(m.read(0, F3E8), 0, "1101e state 6 clears 4003E8");
    want(m.read(0, F3E2), 0, "1101e state 6 clears 4003E2");
    want(h::rd16(m, MASTER), 2, "1101e state 6 goes to state 2");
    vectors += 11;

    print("  " + (if ported { "ours" } else { "Atari" }) + ": " +
          (vectors - before) + " vectors");
}

print("diff_1101e ok: " + vectors + " vectors over both images");
