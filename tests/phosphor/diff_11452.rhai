// diff_11452.rhai - board differential for $11452, the setup state
// machine at $400392.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_11452.rhai \
//     --machine marblemadness <roms>
//
// WHAT $11452 IS. A prologue, a four-way dispatch on the word at
// $400392, and a common tail. Every arm is calls plus cell writes,
// so the arguments and the order are the behaviour:
//
//   prologue  $4790 with seven zero longs, then $400460 = $FF
//   dispatch  state < 0 or > 3 goes straight to the tail
//   state 0   $158AC(1), $4003E2 = 0, $11428, then $4003E4++ and
//             a split on whether it is still 7 or under
//   state 1   $40075A = 1
//   state 2   the full clear: $11428, $26B2A(0), $26B66($13), five
//             cells, $28DEA, $18CD2(3, -2), $11FF8(-1), $17044,
//             timer 300, then a conditional jingle
//   state 3   $26B2A(0), two $2572 copies, timer 200, then
//             $4003DC bit 14 sets $4003E6
//   tail      $11654, always, on every path including the
//             out-of-range one
//
// Three registers hold cells throughout: A2 is $40075A (the timer),
// A4 is $4003E4 (the pass count) and A3 is $4003E6 (the jingle
// flag).
//
// WHY IT STEPS OVER EVERY CALLEE. project-sisyphus-fjs6's wall,
// now unavoidable in four different ways at once: $4790 chases
// ($401FFC) which is garbage on an unbooted machine, $11428 and
// $28DEA spin on $400016 for a VBLANK handler a masked plant
// cannot run, and $10504 waits too. Breaking at each callee and
// returning from it by hand - diff_11428.rhai's technique, also
// used by diff_11654.rhai - makes the dispatch and the arguments
// the observable, which is exactly what this routine owns. Its
// callees all have their own coverage.
//
// FIVE FACTS WORTH THE VECTORS.
//
//   1. THE RE-DISPATCH IS REAL. State 0 past its eighth pass fills
//      two slots with $41, forces $400392 to 3, clears the count,
//      and JUMPS BACK to the dispatch at $011488 - so one call
//      runs the state-0 tail AND the whole of state 3. Vector 6
//      follows it through both.
//   2. OUT OF RANGE IS NOT A NO-OP. $011498 and $0114A4 send a
//      negative or above-3 state straight to $011648, which still
//      calls $11654. The prologue has already run by then.
//   3. THE PASS TEST IS A SIGNED BYTE COMPARE AND INCLUSIVE.
//      $0114DC/$0114E2 are CMPI.B #7 then BLE, so a count that
//      reaches exactly 7 still takes the under path and only 8
//      tips it over. Vectors 5 and 6 sit on either side.
//   4. THE $41 FILL WRITES ITS THREE BYTES HIGH TO LOW, at +$C2,
//      +$C1 then +$C0 of each of two stride-$E2 slots. Order is
//      not observable in the result, but the three offsets and the
//      stride are, and nothing else in the slot may move.
//   5. $10504 IS GATED ON THE MASTER WORD. $011552 compares
//      $400390 against 1 and skips $10504 when it differs, while
//      $10456 and $16EC6 run either way.
//
// ONE SCHEDULING TRAP, the same one $11654 has and worth recording
// twice: $0114E0 puts ADDQ.L #4,A7 between the CMPI.B at $0114DC
// and the BLE at $0114E2, and $0115D6 and $01163E do the same with
// LEA. That is safe only because ADDQ and LEA onto an ADDRESS
// register leave the condition codes alone.
//
// AND ONE STACK FACT: no arm pops as it goes. State 2 pushes 20
// bytes across six calls and clears them with one LEA $14(A7),A7
// at $0115D6; state 3 does the same at $01163E. The stack grows
// across the whole arm.

// IT OPENS build/romset-mod. While this row was dormant it ran on the
// stock machine --machine binds, so every vector below asserted Atari's
// $11452 against the specification and would have passed whatever a
// port did.
//
// AND THE BREAKPOINTS MOVED WITH THE PORTS. Eight of the thirteen
// callees are ours, and sis_attract_step calls those directly rather
// than through the entry patch, so a break at their ROM address would
// never fire and every `through` would run to its frame limit. The
// five still Atari's are reached through romcall.h, which calls the
// literal address, so those breakpoints stay where they were; so do
// $4790 and $2572, which bios_perform reaches through its thunks.

import "mach" as h;

let m = open_lenient("marblemadness", "build/romset-mod");
m.load_elf("build/rom3.elf");

// THE CREDITS ARE OURS NOW. $18F5C hands the blitter &sis_creditdesc[0]
// for the roles and &sis_creditdesc[1] for the names, so keying these
// on Atari's $22D26 and $22D32 would compare our pointer with Atari's
// and could never match. The two sit twelve bytes apart because the
// chains interleave; see src/textdesc.c.
let credit_role = m.address(0, "sis_creditdesc");
let credit_name = credit_role + 12;

let SYM_SOUND = m.address(0, "sis_sound_request");
let SYM_BLANK = m.address(0, "sis_screen_blank");
let SYM_PALQ = m.address(0, "sis_palette_push");
let SYM_WAIT = m.address(0, "sis_frame_wait");
let SYM_SCATTER = m.address(0, "sis_attract_spawn");
let SYM_SCORES = m.address(0, "sis_scores_show");
let SYM_RAND = m.address(0, "sis_rand");
let SYM_START = m.address(0, "sis_game_start");
let SYM_LEVEL = m.address(0, "sis_level_enter");
// $26B2A IS OURS NOW, so the six breaks below name the port: our own
// callers reach sis_lvlpal_load directly and never the patched ROM
// entry, which is what made this script time out at frame 5 the
// first run after it landed.
let SYM_LVLPAL = m.address(0, "sis_lvlpal_load");
// AND $10504 IS OURS NOW, the same story one routine later:
// our $11452 calls sis_round_start as a C function, so the
// break below has to name the port and not the ROM entry.
let SYM_ROUND = m.address(0, "sis_round_start");

const STK = 0x401280;

const STATE = 0x400392;
const TIMER = 0x40075A;
const COUNT = 0x4003E4;
const JINGLE = 0x4003E6;
const E2 = 0x4003E2;
const F460 = 0x400460;
const TOGGLE = 0x400394;
const PTRCELL = 0x400446;

// THE SCRIPTS ARE OURS NOW, so the two vectors below cannot derive the
// expected cursor from Atari's $1D364 any more: that table holds
// $2419E and $241F2 and the port stores the address of its own copy.
// WHICH SCRIPT THE TOGGLE PICKS is the claim either way, and the two
// symbols are as distinct as the two longs were.
let SYM_CHASE0 = m.address(0, "sis_chasescript0");
let SYM_CHASE1 = m.address(0, "sis_chasescript1");
if SYM_CHASE0 == () || SYM_CHASE1 == () {
    throw "11452: the chase scripts did not resolve, so the two " +
        "cursor vectors would compare nothing";
}
const F396 = 0x400396;
const MASTER = 0x400390;
const OPT = 0x4003DC;
const SLOTS = 0x400018;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Enter $11452 with the dispatch word and the three register cells
// staged, and sentinels in everything an arm may or may not write.
fn enter(m, state, count, jingle, master, opt) {
    h::budget(m, 1);
    h::arm_trap(m);
    h::poke16(m, 0x400392, state);
    h::poke8(m, 0x4003E4, count);
    h::poke8(m, 0x4003E6, jingle);
    h::poke16(m, 0x400390, master);
    h::poke16(m, 0x4003DC, opt);
    h::poke16(m, 0x40075A, 0x5A5A);
    h::poke8(m, 0x4003E2, 0x5A);
    h::poke8(m, 0x400460, 0x5A);
    h::poke16(m, 0x400394, 0);
    h::poke32(m, 0x400446, 0x5A5A5A5A);
    h::poke16(m, 0x400396, 0x5A5A);
    h::poke16(m, 0x400000, 0x5A5A);
    h::poke16(m, 0x400002, 0x5A5A);
    h::poke8(m, 0x400006, 0x5A);
    h::poke8(m, 0x400008, 0x5A);
    h::poke8(m, 0x40000A, 0x5A);
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x11452);
}

fn step_over(m) {
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    ret
}

// Break at a callee, take no view of its arguments, step out.
fn through(m, callee, what) {
    m.run_until(0, callee, 5);
    step_over(m);
}

// Break at a callee and check one long argument before stepping out.
fn through1(m, callee, exp, what) {
    m.run_until(0, callee, 5);
    let sp = m.regs(0)["A7"];
    let got = h::rd32(m, sp + 4);
    if got != exp {
        throw what + ": argument " + got + " want " + exp;
    }
    step_over(m);
}

// sis_palette_push's PARAMETER IS AN int16_t AND ITS ARGUMENT IS STILL
// A LONG: GCC pads it to four bytes, emitting the same `pea 13` the
// ROM has, so through1 reads it. Written down because the prototype
// invites a word read, and a word read at SP+4 takes the high half and
// reports 0.

// Two long arguments.
fn through2(m, callee, e0, e1, what) {
    m.run_until(0, callee, 5);
    let sp = m.regs(0)["A7"];
    let a = h::rd32(m, sp + 4);
    let b = h::rd32(m, sp + 8);
    if a != e0 {
        throw what + ": first argument " + a + " want " + e0;
    }
    if b != e1 {
        throw what + ": second argument " + b + " want " + e1;
    }
    step_over(m);
}

// The prologue, which every path runs: the audit fold with seven
// zero longs, then the $FF byte.
fn prologue(m, what) {
    m.run_until(0, 0x4790, 5);
    let sp = m.regs(0)["A7"];
    for i in 0..7 {
        let got = h::rd32(m, sp + 4 + i * 4);
        if got != 0 {
            throw what + ": audit argument " + i + " is " + got +
                " want 0";
        }
    }
    step_over(m);
}

// Finish at the trap, having first stepped through the tail call
// that every path makes.
fn tail(m, what) {
    // $11654 IS OURS NOW, so the stop names sis_credits_page: $11452 is
    // substituted too, which makes the tail an ordinary C call inside
    // our own code and leaves the patched entry unreached. Naming the
    // ROM address here stopped the fixture at the trap it had armed.
    m.run_until(0, m.address(0, "sis_credits_page"), 5);
    let back = step_over(m);
    // THE RETURN MAY ALREADY BE THE TRAP. The ROM reaches the tail with
    // a `jsr` and an `rts` after it, so the address under SP is inside
    // $11452; the port tail-calls it, and both rom3_11452 and
    // sis_attract_step are `jmp`, so the address under SP is the
    // planted $400160 itself. Running on from there would execute the
    // illegal word instead of stopping at it, and the fixture would
    // report the trap it armed as a fault.
    if back != 0x400160 {
        m.run_until(0, 0x400160, 5);
    }
    h::check_clean(m, what);
}

// ---------------- 1: the prologue and an out-of-range state ----

// A negative state skips every arm but still runs the prologue and
// still calls the tail.
enter(m, 0xFFFF, 0, 0, 1, 0);
prologue(m, "11452 negative");
tail(m, "11452 negative");
// $1147C runs after the audit call returns, so this is checked
// once the path has finished rather than at the break.
want(m.read(0, F460), 0xFF, "11452 the prologue sets 400460 to FF");
want(h::rd16(m, TIMER), 0x5A5A,
     "11452 a negative state writes no timer");
want(m.read(0, E2), 0x5A, "11452 a negative state writes no 4003E2");
vectors += 10;

// Above 3 goes the same way.
enter(m, 4, 0, 0, 1, 0);
prologue(m, "11452 above");
tail(m, "11452 above");
want(h::rd16(m, TIMER), 0x5A5A, "11452 state 4 writes no timer");
vectors += 9;

// ---------------- 2: state 1 ----------------

enter(m, 1, 0, 0, 1, 0);
prologue(m, "11452 state1");
tail(m, "11452 state1");
want(h::rd16(m, TIMER), 1, "11452 state 1 arms the timer at 1");
want(m.read(0, E2), 0x5A, "11452 state 1 writes nothing else");
vectors += 10;

// ---------------- 3: state 2, the full clear ----------------

// The jingle flag is zero, so the tail after the timer is skipped.
enter(m, 2, 0, 0, 1, 0);
prologue(m, "11452 state2");
through(m, SYM_BLANK, "11452 state2 clear-down");
through1(m, SYM_LVLPAL, 0, "11452 state2 level table");
through1(m, SYM_PALQ, 0x13, "11452 state2 queue push");
through(m, SYM_WAIT, "11452 state2 frame wait");
through2(m, SYM_SCATTER, 3, 0xFFFFFFFE, "11452 state2 scatter");
through1(m, SYM_SCORES, 0xFFFFFFFF, "11452 state2 high scores");
// THE TWO $17044 STOPS ARE OUR SYMBOL. sis_attract_step is ours and
// calls sis_title_stamp as a plain C call, so the patched ROM entry
// is never executed and `through` would run out its 5-frame budget.
let STAMP_SYM = m.address(0, "sis_title_stamp");
if STAMP_SYM == () {
    throw "11452: sis_title_stamp is not in the image";
}
through(m, STAMP_SYM, "11452 state2 row copy");
tail(m, "11452 state2");
want(h::rd16(m, TIMER), 300, "11452 state 2 arms the timer at 300");
// The five cells are cleared between the queue push and the wait.
want(h::rd16(m, 0x400000), 0, "11452 state 2 clears the first word");
want(h::rd16(m, 0x400002), 0, "11452 state 2 clears the second word");
want(m.read(0, 0x400006), 0, "11452 state 2 clears 400006");
want(m.read(0, 0x400008), 0, "11452 state 2 clears 400008");
want(m.read(0, 0x40000A), 0, "11452 state 2 clears 40000A");
want(m.read(0, JINGLE), 0, "11452 state 2 leaves a clear flag clear");
vectors += 22;

// With the jingle flag set, $13A98 picks an index and $158AC gets
// the LOW BYTE of the long the $1EFAA table holds for it. The flag
// is cleared afterwards.
enter(m, 2, 0, 1, 1, 0);
prologue(m, "11452 jingle");
through(m, SYM_BLANK, "11452 jingle clear-down");
through1(m, SYM_LVLPAL, 0, "11452 jingle level table");
through1(m, SYM_PALQ, 0x13, "11452 jingle queue push");
through(m, SYM_WAIT, "11452 jingle frame wait");
through2(m, SYM_SCATTER, 3, 0xFFFFFFFE, "11452 jingle scatter");
through1(m, SYM_SCORES, 0xFFFFFFFF, "11452 jingle high scores");
through(m, STAMP_SYM, "11452 jingle row copy");
through1(m, SYM_RAND, 3, "11452 jingle picks from three");
m.run_until(0, SYM_SOUND, 5);
let sp = m.regs(0)["A7"];
let id = h::rd32(m, sp + 4);
step_over(m);
tail(m, "11452 jingle");
want(m.read(0, JINGLE), 0, "11452 the jingle clears its own flag");
want(h::rd16(m, TIMER), 300, "11452 the jingle path still arms 300");
// The id comes from the ROM table, so pin that it is one of the
// entries rather than hard-coding the RNG's choice.
//
// FOUR ENTRIES AND NOT THREE. $13A98 advances once per bit of its
// bound and masks with that many bits, so sis_rand(3) answers 0
// through 3 and the fourth long is reachable. A three-entry check
// would throw on a correct port one draw in four, which is the worst
// kind of check: green most of the time.
let ids = [];
for q in 0..4 {
    ids.push(h::rd32(m, m.address(0, "sis_levelcue") + 0x18 + q * 4));
}
let seen = false;
for q in 0..4 {
    if id == ids[q] { seen = true; }
}
if !seen {
    throw "11452 jingle id " + id + " is not one of the four " +
        "1EFAA entries";
}
vectors += 21;

// ---------------- 4: state 3 ----------------

// Bit 14 of $4003DC clear leaves the jingle flag alone.
enter(m, 3, 0, 0, 1, 0);
prologue(m, "11452 state3");
through1(m, SYM_LVLPAL, 0, "11452 state3 level table");
through2(m, 0x2572, credit_role, 0x3000, "11452 state3 first copy");
through2(m, 0x2572, credit_name, 0x3400, "11452 state3 second copy");
tail(m, "11452 state3");
want(h::rd16(m, TIMER), 200, "11452 state 3 arms the timer at 200");
want(m.read(0, JINGLE), 0,
     "11452 state 3 with bit 14 clear sets no flag");
vectors += 16;

// Bit 14 set raises the jingle flag for the next pass.
enter(m, 3, 0, 0, 1, 0x4000);
prologue(m, "11452 state3 opt");
through1(m, SYM_LVLPAL, 0, "11452 state3 opt level table");
through2(m, 0x2572, credit_role, 0x3000, "11452 state3 opt first copy");
through2(m, 0x2572, credit_name, 0x3400, "11452 state3 opt second copy");
tail(m, "11452 state3 opt");
want(m.read(0, JINGLE), 1, "11452 bit 14 of 4003DC raises the flag");
want(h::rd16(m, TIMER), 200, "11452 state 3 still arms 200");
vectors += 16;

// Only bit 14 counts: a word with the other bits set does nothing.
enter(m, 3, 0, 0, 1, 0xBFFF);
prologue(m, "11452 state3 mask");
through1(m, SYM_LVLPAL, 0, "11452 state3 mask level table");
through2(m, 0x2572, credit_role, 0x3000, "11452 mask first copy");
through2(m, 0x2572, credit_name, 0x3400, "11452 mask second copy");
tail(m, "11452 state3 mask");
want(m.read(0, JINGLE), 0, "11452 only bit 14 of 4003DC counts");
vectors += 15;

// ---------------- 5: state 0 under the pass limit ----------------

// A count of 6 becomes 7, which is still "7 or under" because
// $0114E2 is a BLE, so the under path runs.
enter(m, 0, 6, 0, 1, 0);
prologue(m, "11452 state0");
through1(m, SYM_SOUND, 1, "11452 state0 sound");
through(m, SYM_BLANK, "11452 state0 clear-down");
through(m, SYM_START, "11452 state0 slot reset");
through(m, SYM_LEVEL, "11452 state0 level setup");
through(m, SYM_ROUND, "11452 state0 round prep");
tail(m, "11452 state0");
want(m.read(0, COUNT), 7, "11452 state 0 bumps the pass count");
want(m.read(0, E2), 0, "11452 state 0 clears 4003E2");
want(h::rd16(m, TIMER), 0, "11452 the under path clears the timer");
want(h::rd16(m, TOGGLE), 1, "11452 the under path toggles 400394");
want(h::rd16(m, F396), 1, "11452 the under path sets 400396 to 1");
want(h::rd32(m, PTRCELL), SYM_CHASE1,
     "11452 the under path pulls the toggled pointer");
vectors += 18;

// The toggle picks the other table entry, and $10504 is skipped
// when the master word is not 1 while $10456 and $16EC6 still run.
enter(m, 0, 0, 0, 2, 0);
h::poke16(m, TOGGLE, 1);
prologue(m, "11452 other");
through1(m, SYM_SOUND, 1, "11452 other sound");
through(m, SYM_BLANK, "11452 other clear-down");
through(m, SYM_START, "11452 other slot reset");
through(m, SYM_LEVEL, "11452 other level setup");
tail(m, "11452 other");
want(h::rd16(m, TOGGLE), 0, "11452 the toggle flips back to 0");
want(h::rd32(m, PTRCELL), SYM_CHASE0,
     "11452 a toggle of 0 pulls the first pointer");
want(m.read(0, COUNT), 1, "11452 the pass count still bumped");
vectors += 15;

// A COUNT WITH ITS HIGH BIT SET TAKES THE UNDER PATH, because $114DC
// is CMPI.B and $114E2 a BLE: $80 becomes $81, which is -127 as a
// signed byte and therefore "7 or under", where an unsigned reading
// would see 129 and tip over into the fill. Added after a teeth run
// showed the three counts above - 0, 6 and 7 - left the signedness
// unprobed, so a port written with an unsigned compare passed every
// one of them.
enter(m, 0, 0x80, 0, 2, 0);
prologue(m, "11452 signed");
through1(m, SYM_SOUND, 1, "11452 signed sound");
through(m, SYM_BLANK, "11452 signed clear-down");
through(m, SYM_START, "11452 signed slot reset");
through(m, SYM_LEVEL, "11452 signed level setup");
tail(m, "11452 signed");
want(m.read(0, COUNT), 0x81, "11452 a high count still bumps");
want(h::rd16(m, STATE), 0,
     "11452 a high count does not tip the state over");
// NOT ASSERTED HERE: that the fill did not run. The slot bytes read
// back as 0 on this path whatever happens, because $10456 clears the
// slots after the branch, so a sentinel check there would be of the
// clear and not of the fill. The count and the untouched state are
// what the under path leaves behind.
vectors += 11;

// ---------------- 6: state 0 past the limit, and the re-dispatch -

// A count of 7 becomes 8, which tips it over: the $41 fill runs,
// the state is forced to 3, the count is cleared, and the dispatch
// is re-entered - so state 3's whole arm runs in the same call.
enter(m, 0, 7, 0, 1, 0x4000);
// Sentinel far enough to cover where a third slot WOULD be, so
// the "there is no third slot" assertion below is about the fill
// stopping rather than about untouched RAM.
for j in 0..0x290 {
    h::poke8(m, 0x400018 + j, 0x5A);
}
prologue(m, "11452 over");
through1(m, SYM_SOUND, 1, "11452 over sound");
through(m, SYM_BLANK, "11452 over clear-down");
// No slot reset and no level setup on this path - straight into
// state 3's arm by way of the re-dispatch.
through1(m, SYM_LVLPAL, 0, "11452 over level table");
through2(m, 0x2572, credit_role, 0x3000, "11452 over first copy");
through2(m, 0x2572, credit_name, 0x3400, "11452 over second copy");
tail(m, "11452 over");
want(h::rd16(m, STATE), 3, "11452 the over path forces state 3");
want(m.read(0, COUNT), 0, "11452 the over path clears the pass count");
want(h::rd16(m, TIMER), 200, "11452 the re-dispatch armed state 3");
want(m.read(0, JINGLE), 1, "11452 the re-dispatch saw bit 14 too");
// Three bytes per slot at +$C0, +$C1 and +$C2, two slots $E2 apart,
// and nothing either side of them.
want(m.read(0, SLOTS + 0xC0), 0x41, "11452 slot 0 fills C0");
want(m.read(0, SLOTS + 0xC1), 0x41, "11452 slot 0 fills C1");
want(m.read(0, SLOTS + 0xC2), 0x41, "11452 slot 0 fills C2");
want(m.read(0, SLOTS + 0xBF), 0x5A, "11452 slot 0 leaves BF alone");
want(m.read(0, SLOTS + 0xC3), 0x5A, "11452 slot 0 leaves C3 alone");
want(m.read(0, SLOTS + 0xE2 + 0xC0), 0x41, "11452 slot 1 fills C0");
want(m.read(0, SLOTS + 0xE2 + 0xC1), 0x41, "11452 slot 1 fills C1");
want(m.read(0, SLOTS + 0xE2 + 0xC2), 0x41, "11452 slot 1 fills C2");
want(m.read(0, SLOTS + 2 * 0xE2 + 0xC0), 0x5A,
     "11452 there is no third slot");
vectors += 26;

print("diff_11452 ok: " + vectors + " vectors");
