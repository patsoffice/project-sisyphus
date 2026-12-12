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
// the player's own +106 (word), +108 and +110. A mode of 8 at +26
// skips the tick entirely. The answer's two bits then drive:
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

print("diff_28a96 ok: " + vectors + " vectors");
