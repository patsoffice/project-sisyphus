// diff_28a96.rhai - ROM-vs-C differential for $28A96, the per-player
// clock driver under $28788.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_28a96.rhai \
//     --machine marblemadness <roms>
//
// Three passes over the player records at $400018, stride 226, as
// many as the word at $400396 names.
//
// PASS 1 ticks each player's clock through $28C38, whose record is
// the player's own +106 (word), +108 and +110: six bytes that are one
// struct sis_timer, which is what this script's three offsets were
// before the record named them. A mode of 8 at +26 skips the tick
// entirely. The answer's two bits then drive:
//
//   bit 0, the clock reached -1:  state +24 := 2, the clock zeroed
//     and disabled, the animation index +113 := $FF, and one word
//     published to $B0001E or $B00016 by the flag at +25. It also
//     raises a flag that pass 2 depends on.
//   bit 1, the clock moved:  a clock of exactly 4 clears the
//     animation index; a clock ABOVE 5 sets it to $FF and
//     republishes. A clock of 5, or below 4, leaves it alone -
//     $28B18 is "cmp.w (a3),d0" with d0 = 5 and a BGE, so the arm
//     runs only when 5 is NOT >= the clock.
//
// Every player then publishes a slot word through $286EE with an
// index of count + player - 1.
//
// PASS 2 runs only if pass 1 expired somebody. It sets $400390 to 4
// and walks the records again, acting on players still in state 1
// whose mode is not 6: a clock already at zero expires them, and a
// clock below 5 is clamped UP to 5.
//
// THE STALE POINTER IS REAL AND IS PINNED BELOW. Pass 2 never
// reloads a3. Its $286EE call at $28BD0 uses "pea a2@(106)", the
// CURRENT player, but its three clock writes at $28BA2, $28BA8 and
// $28BAA use a3 - which pass 1 left pointing at the LAST player's
// clock. So an early player taking the zero-clock path zeroes
// somebody else's clock and leaves its own alone. Reachable,
// because a mode-8 player is skipped by pass 1 and can arrive at
// pass 2 with a zero clock still in state 1.
//
// PASS 3 ticks one more clock at $40039E: bit 0 disables it, and
// bit 1 publishes through $286EE when the clock is under 11 and
// $400390 is 2.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE. $28A96 is substituted, so the entry
// patch has to be in the image under test.
let m = open_lenient("marblemadness", "build/romset-mod");
// THE ELF, FOR sis_timer_show BELOW. $286EE is substituted now, so
// the break that used to sit on its ROM entry has to name our
// symbol instead; resolving it needs the symbol table.
m.load_elf("build/rom3.elf");


const REC = 0x400018;
const STRIDE = 226;
const NPLAY = 0x400396;
const STATEW = 0x400390;
const AUX = 0x40039E;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Clear three records, the two state words and the published cells.
fn base(m, n) {
    h::budget(m, 1);
    h::arm_trap(m);
    for j in 0..(226 * 3) {
        h::poke8(m, 0x400018 + j, 0);
    }
    for j in 0..0x10 {
        h::poke8(m, 0x400390 + j, 0);
    }
    h::poke16(m, 0x400396, n);
    h::poke16(m, 0xB0001E, 0);
    h::poke16(m, 0xB00016, 0);
    // park the aux clock so pass 3 does nothing unless asked
    h::poke8(m, 0x40039E + 4, 0xFF);
}

// Stage one player: state, mode, flag, clock word and the two
// counter bytes.
fn player(m, i, state, mode, flag, clock, slow, fast) {
    let r = 0x400018 + i * 226;
    h::poke8(m, r + 24, state);
    h::poke8(m, r + 26, mode);
    h::poke8(m, r + 25, flag);
    h::poke16(m, r + 106, clock);
    h::poke8(m, r + 108, slow);
    h::poke8(m, r + 110, fast);
}

fn run(m) {
    h::plant(m, 0x401280, 0x28A96, "28a96", 60, []);
}

// ---------------- pass 1: the tick ----------------

// A mode of 8 skips the tick: the clock does not move at all.
base(m, 1);
player(m, 0, 1, 8, 0, 10, 9, 5);
run(m);
want(h::rd16(m, 0x400018 + 106), 10, "28a96 mode 8 leaves the clock word");
want(m.read(0, 0x400018 + 110), 5, "28a96 mode 8 leaves the fast byte");
vectors += 2;

// An ordinary tick moves only the fast byte.
base(m, 1);
player(m, 0, 1, 0, 0, 10, 9, 5);
run(m);
want(m.read(0, 0x400018 + 110), 4, "28a96 an ordinary tick steps the fast byte");
want(h::rd16(m, 0x400018 + 106), 10, "28a96 and leaves the clock word");
vectors += 2;

// A full rollover steps the clock word, and a clock above 5 sets
// the animation index to $FF and publishes.
base(m, 1);
player(m, 0, 1, 0, 0, 10, 0, 0);
h::poke8(m, 0x400018 + 113, 0x20);
run(m);
want(h::rd16(m, 0x400018 + 106), 9, "28a96 a rollover steps the clock word");
want(m.read(0, 0x400018 + 113), 0xFF, "28a96 a clock above 5 parks the index");
want(h::rd16(m, 0xB00016), 0xF00F, "28a96 and publishes to B00016");
vectors += 3;

// The flag at +25 sends the same publish to the other cell.
base(m, 1);
player(m, 0, 1, 0, 1, 10, 0, 0);
run(m);
want(h::rd16(m, 0xB0001E), 0xAF00, "28a96 the flag picks B0001E");
want(h::rd16(m, 0xB00016), 0, "28a96 and leaves B00016 alone");
vectors += 2;

// A clock of exactly 4 after the step CLEARS the index instead.
base(m, 1);
player(m, 0, 1, 0, 0, 5, 0, 0);
h::poke8(m, 0x400018 + 113, 0x20);
run(m);
want(h::rd16(m, 0x400018 + 106), 4, "28a96 the clock reaches 4");
want(m.read(0, 0x400018 + 113), 0, "28a96 a clock of 4 clears the index");
vectors += 2;

// A clock of exactly 5 does neither.
base(m, 1);
player(m, 0, 1, 0, 0, 6, 0, 0);
h::poke8(m, 0x400018 + 113, 0x20);
run(m);
want(h::rd16(m, 0x400018 + 106), 5, "28a96 the clock reaches 5");
want(m.read(0, 0x400018 + 113), 0x20, "28a96 a clock of 5 leaves the index");
vectors += 2;

// Below 4 also leaves it alone - the arm wants 5 NOT >= the clock.
base(m, 1);
player(m, 0, 1, 0, 0, 3, 0, 0);
h::poke8(m, 0x400018 + 113, 0x20);
run(m);
want(h::rd16(m, 0x400018 + 106), 2, "28a96 the clock reaches 2");
want(m.read(0, 0x400018 + 113), 0x20, "28a96 a clock of 2 leaves the index");
vectors += 2;

// ---------------- pass 1: expiry, and pass 2 ----------------

// A clock of 0 rolling to -1 expires the player and starts pass 2.
base(m, 1);
player(m, 0, 1, 0, 0, 0, 0, 0);
run(m);
want(m.read(0, 0x400018 + 24), 2, "28a96 expiry sets the state to 2");
want(h::rd16(m, 0x400018 + 106), 0, "28a96 expiry zeroes the clock word");
want(m.read(0, 0x400018 + 108), 0, "28a96 expiry zeroes the slow byte");
want(m.read(0, 0x400018 + 110), 0xFF, "28a96 expiry disables the fast byte");
want(m.read(0, 0x400018 + 113), 0xFF, "28a96 expiry parks the index");
want(h::rd16(m, 0x400390), 4, "28a96 an expiry sets the state word to 4");
vectors += 6;

// With nobody expiring, the state word is untouched.
base(m, 1);
h::poke16(m, 0x400390, 7);
player(m, 0, 1, 0, 0, 10, 9, 5);
run(m);
want(h::rd16(m, 0x400390), 7, "28a96 no expiry leaves the state word");
vectors += 1;

// Pass 2 clamps a surviving player's low clock UP to 5. Player 0
// expires; player 1 has a clock of 2 and is still in state 1.
base(m, 2);
player(m, 0, 1, 0, 0, 0, 0, 0);
player(m, 1, 1, 0, 0, 2, 9, 9);
run(m);
want(m.read(0, 0x400018 + 24), 2, "28a96 two players: player 0 expires");
want(h::rd16(m, 0x400018 + 226 + 106), 5,
     "28a96 pass 2 clamps a low clock up to 5");
vectors += 2;

// A player not in state 1 is skipped by pass 2.
base(m, 2);
player(m, 0, 1, 0, 0, 0, 0, 0);
player(m, 1, 3, 0, 0, 2, 9, 9);
run(m);
want(h::rd16(m, 0x400018 + 226 + 106), 2,
     "28a96 pass 2 skips a player not in state 1");
vectors += 1;

// Mode 6 is skipped by pass 2 as well.
base(m, 2);
player(m, 0, 1, 0, 0, 0, 0, 0);
player(m, 1, 1, 6, 0, 2, 9, 9);
run(m);
want(h::rd16(m, 0x400018 + 226 + 106), 2,
     "28a96 pass 2 skips mode 6");
vectors += 1;

// THE STALE POINTER. Player 0 is mode 8, so pass 1 never ticks it
// and it arrives at pass 2 in state 1 with a clock of zero. Player
// 1 expires in pass 1, which is what starts pass 2 and also leaves
// a3 pointing at player 1's clock.
//
// Pass 2 then expires player 0 - its state byte DOES change,
// because that write uses a2 - but the three clock writes go
// through a3, so player 1's clock record is the one zeroed and
// player 0's is left standing.
base(m, 2);
player(m, 0, 1, 8, 0, 0, 7, 7);
player(m, 1, 1, 0, 0, 0, 0, 0);
run(m);
want(m.read(0, 0x400018 + 24), 2, "28a96 stale: player 0 is expired");
want(m.read(0, 0x400018 + 108), 7,
     "28a96 stale: player 0's own slow byte is NOT cleared");
want(m.read(0, 0x400018 + 110), 7,
     "28a96 stale: player 0's own fast byte is NOT disabled");
want(m.read(0, 0x400018 + 226 + 110), 0xFF,
     "28a96 stale: player 1's fast byte is disabled instead");
vectors += 4;

// ---------------- pass 3: the aux clock ----------------

// The aux clock at $40039E ticks too, and bit 0 disables it.
base(m, 1);
player(m, 0, 1, 0, 0, 10, 9, 5);
h::poke16(m, 0x40039E, 0);
h::poke8(m, 0x40039E + 2, 0);
h::poke8(m, 0x40039E + 4, 0);
run(m);
want(m.read(0, 0x40039E + 4), 0xFF, "28a96 the aux clock expiring disables it");
vectors += 1;

// An ordinary aux tick leaves it enabled.
base(m, 1);
player(m, 0, 1, 0, 0, 10, 9, 5);
h::poke16(m, 0x40039E, 20);
h::poke8(m, 0x40039E + 2, 9);
h::poke8(m, 0x40039E + 4, 5);
run(m);
want(m.read(0, 0x40039E + 4), 4, "28a96 an ordinary aux tick steps it");
want(h::rd16(m, 0x40039E), 20, "28a96 and leaves the aux word");
vectors += 2;

// ---------------- what $286EE is told ----------------
//
// EVERY GROUP ABOVE READS THE RECORDS AND NONE OF THEM READS THE CALL.
// A teeth run moved the slot selector by one, moved the global clock's
// threshold from 11 to 12, dropped the state-word gate and gave the
// global announcement a slot's selector, and all four passed. The calls
// are what this routine is FOR: the clocks it ticks belong to $28C38 and
// the screen belongs to $286EE.
//
// $286EE is Atari's and its entry is reached, so the call can be broken
// at and returned from by hand, the way diff_28232 takes the blitter.

fn start(m) {
    h::poke32(m, 0x401280, 0x400160);
    m.set_reg(0, "sr", 0x2700);
    m.set_reg(0, "a7", 0x401280);
    m.set_reg(0, "pc", 0x28A96);
}

// Break at sis_timer_show, read its two longs, return without running
// it. The caller's own `addq.l #8,SP` then pops the arguments.
//
// NOT $286EE ANY MORE. $28A96 is substituted and so is $286EE, so our
// sis_count_tick calls sis_timer_show as a C function and the patched
// entry at $286EE is reached by nothing. Breaking there used to work
// only because the port went through a sis_rom_286ee thunk; with the
// thunk gone the break never fired, the tick ran to completion, and
// the script faulted on a line-F opcode in RAM where its fake return
// address led. The stack layout is unchanged: m68k gcc passes both
// arguments on the stack exactly as the ROM did.
fn told(m, what) {
    m.run_until(0, m.address(0, "sis_timer_show"), 200000);
    let sp = m.regs(0)["A7"];
    let ret = h::rd32(m, sp);
    let ptr = h::rd32(m, sp + 4);
    let sel = h::rd32(m, sp + 8);

    m.set_reg(0, "a7", sp + 4);
    m.set_reg(0, "pc", ret);
    [ptr, sel]
}

// Fill the three bytes $286EE writes, so a call that should not happen
// can be told from one that should.
//
// THREE BYTES AND NOT EIGHT. Filling the whole descriptor overwrites the
// POINTER at +2, which $286EE formats its digits through: the first
// version of this filled eight bytes, and the next group whose clock
// really did announce wrote a string through $EEEEEEEE and hung until
// the watchdog reset the machine. The column, the row and the link byte
// are what the routine's own row declares.
fn arm_desc(m) {
    h::poke8(m, 0x400434, 0xEE);
    h::poke8(m, 0x400435, 0xEE);
    h::poke8(m, 0x40043A, 0xEE);
}

fn want_silent(m, what) {
    want(m.read(0, 0x400434), 0xEE, what + " (column)");
    want(m.read(0, 0x400435), 0xEE, what + " (row)");
    want(m.read(0, 0x40043A), 0xEE, what + " (link)");
}

// P0: TWO PLAYERS AND ONE ANNOUNCEMENT. Player 0's clock rolls over, so
// it announces; player 1's only steps a prescaler, so it does not. The
// selector is the count plus the index less one, which is 1 here and 2
// for the other player: an index that dropped the `- 1` would answer 2.
base(m, 2);
player(m, 0, 1, 0, 0, 10, 0, 0);
player(m, 1, 1, 0, 0, 10, 9, 5);
start(m);
let t0 = told(m, "p0");
want(t0[0], 0x400018 + 106, "p0 the clock it is handed is player 0's");
want(t0[1], 1, "p0 and the selector is the count plus the index less one");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "p0");
vectors += 2;

// P1: THE SECOND PLAYER'S SELECTOR, which is the same arithmetic one
// step along. Player 0 is parked and player 1 rolls over.
base(m, 2);
player(m, 0, 1, 0, 0, 10, 9, 5);
player(m, 1, 1, 0, 0, 10, 0, 0);
start(m);
let t1 = told(m, "p1");
want(t1[0], 0x400018 + 226 + 106, "p1 the clock is player 1's");
want(t1[1], 2, "p1 and the selector steps with the index");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "p1");
vectors += 2;

// P2: THE GLOBAL CLOCK'S OWN ANNOUNCEMENT, which takes selector 3 where
// a slot takes 1 or 2. Its clock is set to roll over to 10, which is
// under the threshold, and the state word is 2.
base(m, 1);
player(m, 0, 1, 0, 0, 10, 9, 5);
h::poke16(m, 0x40039E, 11);
h::poke8(m, 0x40039E + 2, 0);
h::poke8(m, 0x40039E + 4, 0);
h::poke16(m, 0x400390, 2);
start(m);
let t2 = told(m, "p2");
want(t2[0], 0x40039E, "p2 the global clock is handed over");
want(t2[1], 3, "p2 with a selector of its own");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "p2");
vectors += 2;

// P3: ELEVEN IS NOT UNDER ELEVEN. The same staging one second higher,
// so the clock reads 11 after the tick: $28C16 is `cmp.w (a3),d0` with
// d0 = $B and a BLE, so the announcement is skipped. A threshold of 12
// would make this call.
base(m, 1);
player(m, 0, 1, 0, 0, 10, 9, 5);
arm_desc(m);
h::poke16(m, 0x40039E, 12);
h::poke8(m, 0x40039E + 2, 0);
h::poke8(m, 0x40039E + 4, 0);
h::poke16(m, 0x400390, 2);
run(m);
want_silent(m, "p3 a clock of 11 is not announced");
vectors += 1;

// P4: AND THE STATE WORD GATES IT TOO. A clock well under the threshold,
// with the state word on 7 rather than 2.
base(m, 1);
player(m, 0, 1, 0, 0, 10, 9, 5);
arm_desc(m);
h::poke16(m, 0x40039E, 11);
h::poke8(m, 0x40039E + 2, 0);
h::poke8(m, 0x40039E + 4, 0);
h::poke16(m, 0x400390, 7);
run(m);
want_silent(m, "p4 the global clock is announced only in state 2");
vectors += 1;

// P5: FIVE IS NOT UNDER FIVE in the second pass either. Player 0 expires
// and starts the pass; player 1 sits at exactly five and is left alone.
//
// AND THE CLOCK CANNOT SHOW THAT, which is why this group reads the call
// instead. The clamp writes 5, so a port that clamped at five as well
// would write 5 over 5 and the word would read the same either way: the
// first version of this group checked only the word and a `<=` passed.
// What differs is the ANNOUNCEMENT. Player 0's own call is intercepted
// and returned from, so the descriptor stays filled unless the second
// pass makes a call of its own.
base(m, 2);
player(m, 0, 1, 0, 0, 0, 0, 0);
player(m, 1, 1, 0, 0, 5, 9, 9);
arm_desc(m);
start(m);
let t5 = told(m, "p5");
want(t5[1], 1, "p5 the expiring player announces first");
m.run_until(0, 0x400160, 200000);
h::check_clean(m, "p5");
want(h::rd16(m, 0x400018 + 226 + 106), 5,
     "p5 a clock of exactly five is not clamped");
want_silent(m, "p5 and it is not announced either");
vectors += 2;

print("diff_28a96 ok: " + vectors + " vectors");
