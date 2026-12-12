// diff_1912c.rhai - ROM-vs-C differential for $1912C, the
// record walk, ported as sis_1912c. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1912c.rhai \
//     --machine marblemadness <roms>
//
// ONE GATE OVER THE WHOLE ROUTINE. Unless the word at $400394
// holds 4, nothing happens at all: no counter moves and no
// record is touched. J0 pins that, because it is the cheapest
// way for a port to be wrong in a way no other case would show.
//
// THE SCAN DECIDES WHAT THE RECORDS BECOME. First the player
// slots at $400018 are walked on a $E2 stride against the count
// word at $400396, looking for one that is live at +0x18, holds
// $3F6E in the word at +0x14, and carries 1 at +0x1B. Finding
// one sets a flag, and that single flag is then written into
// EVERY live record's +0x1A - except a record already in mode
// 2, which keeps it. J2 to J4 separate those three outcomes.
//
// THE LIMIT DEPENDS ON THE MODE IT JUST WROTE. Mode 1 ticks
// every frame, anything else every third, and the counter at
// +0x24 is only cleared when the limit is reached. Past that
// the record splits three ways on +0x25 and the mode, and all
// three end in $199D6 regardless.
//
// Nine records on a $28 stride from $401890. J8 walks the last
// one, which a count or stride that is off by anything would
// miss.
//
// No boot is needed or wanted: every cell read is poked first.

import "mach" as h;

const GATE = 0x400394;   // the word the whole routine is gated on
const PLAY = 0x400018;   // player slots, stride $E2
const CNT = 0x400396;    // how many of them to scan
const RECS = 0x401890;   // nine records, stride $28

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got $" + got.to_hex() + " want $" + exp.to_hex();
    }
}

// All nine records dead, so a case stages only what it means to.
fn clear_recs(m, recs) {
    for k in 0..9 {
        let r = recs + k * 0x28;

        for j in 0..0x28 {
            h::poke8(m, r + j, 0);
        }
    }
}

// One live record. The sequence pointer at +0x1C points at a
// long that is NOT the $FFFFFFFF terminator unless a case says.
fn put_rec(m, recs, k, mode, f25, seq) {
    let r = recs + k * 0x28;

    h::poke8(m, r + 0x18, 1);
    h::poke8(m, r + 0x1A, mode);
    h::poke8(m, r + 0x1B, 0);
    h::poke8(m, r + 0x24, 0);
    h::poke8(m, r + 0x25, f25);
    h::poke32(m, r + 0x1C, seq);
}

// The player scan: by default nothing matches it.
fn clear_play(m, play, cnt) {
    h::poke16(m, cnt, 1);
    h::poke8(m, play + 0x18, 0);
    h::poke16(m, play + 0x14, 0);
    h::poke8(m, play + 0x1B, 0);
}

fn call_1912c(m, label) {
    h::plant(m, 0x401280, 0x1912C, label, 200000, [])
}

h::arm_trap(m);

// J0: the gate shut. Nothing is touched, counter included.
h::poke16(m, GATE, 0);
clear_recs(m, RECS);
clear_play(m, PLAY, CNT);
put_rec(m, RECS, 0, 0, 0, 0x401F00);
h::poke8(m, RECS + 0x24, 5);
call_1912c(m, "j0");
want(h::rd16(m, RECS + 0x24) / 0x100, 5, "j0 a shut gate touches nothing");
vectors += 1;
print("j0 ok");

// J1: the gate open but the record dead, so it is skipped and
// its counter does not move either.
h::poke16(m, GATE, 4);
clear_recs(m, RECS);
clear_play(m, PLAY, CNT);
h::poke8(m, RECS + 0x24, 5);
call_1912c(m, "j1");
want(h::rd16(m, RECS + 0x24) / 0x100, 5, "j1 a dead record is skipped");
vectors += 1;
print("j1 ok");

// J2: live, and the scan found nothing, so the mode takes the
// clear flag and the counter bumps to 1.
h::poke16(m, GATE, 4);
clear_recs(m, RECS);
clear_play(m, PLAY, CNT);
put_rec(m, RECS, 0, 5, 0, 0x401F00);
h::poke32(m, 0x401F00, 0);
call_1912c(m, "j2");
want(h::rd16(m, RECS + 0x1A) / 0x100, 0, "j2 no match clears the mode");
want(h::rd16(m, RECS + 0x24) / 0x100, 1, "j2 the counter bumps");
vectors += 1;
print("j2 ok");

// J3: a player that matches all three tests sets the flag, and
// every live record takes it.
h::poke16(m, GATE, 4);
clear_recs(m, RECS);
clear_play(m, PLAY, CNT);
h::poke8(m, PLAY + 0x18, 1);
h::poke16(m, PLAY + 0x14, 0x3F6E);
h::poke8(m, PLAY + 0x1B, 1);
put_rec(m, RECS, 0, 5, 0, 0x401F00);
h::poke32(m, 0x401F00, 0);
call_1912c(m, "j3");
want(h::rd16(m, RECS + 0x1A) / 0x100, 1, "j3 a match sets the mode");
vectors += 1;
print("j3 ok");

// J4: a record already in mode 2 keeps it, match or no match.
h::poke16(m, GATE, 4);
clear_recs(m, RECS);
clear_play(m, PLAY, CNT);
h::poke8(m, PLAY + 0x18, 1);
h::poke16(m, PLAY + 0x14, 0x3F6E);
h::poke8(m, PLAY + 0x1B, 1);
put_rec(m, RECS, 0, 2, 0, 0x401F00);
h::poke32(m, 0x401F00, 0);
call_1912c(m, "j4");
want(h::rd16(m, RECS + 0x1A) / 0x100, 2, "j4 mode 2 is kept");
vectors += 1;
print("j4 ok");

// J5: mode 1 ticks every frame, so a counter of 0 reaches the
// limit of 1 at once and is cleared.
h::poke16(m, GATE, 4);
clear_recs(m, RECS);
clear_play(m, PLAY, CNT);
h::poke8(m, PLAY + 0x18, 1);
h::poke16(m, PLAY + 0x14, 0x3F6E);
h::poke8(m, PLAY + 0x1B, 1);
put_rec(m, RECS, 0, 1, 0, 0x401F00);
h::poke32(m, 0x401F00, 0);
call_1912c(m, "j5");
want(h::rd16(m, RECS + 0x24) / 0x100, 0, "j5 mode 1 clears the counter");
vectors += 1;
print("j5 ok");

// J6: +0x25 of 7 with mode 2 advances the sequence pointer by 4
// and stops there, the entry not being the terminator.
h::poke16(m, GATE, 4);
clear_recs(m, RECS);
clear_play(m, PLAY, CNT);
put_rec(m, RECS, 0, 2, 7, 0x401F00);
h::poke8(m, RECS + 0x24, 3);
h::poke32(m, 0x401F04, 0);
call_1912c(m, "j6");
want(h::rd32(m, RECS + 0x1C), 0x401F04, "j6 mode 2 advances the pointer");
vectors += 1;
print("j6 ok");

// J7: +0x25 of 7 with any other mode folds the velocity into
// the position instead, and bumps +0x1B rather than the pointer.
h::poke16(m, GATE, 4);
clear_recs(m, RECS);
clear_play(m, PLAY, CNT);
put_rec(m, RECS, 0, 0, 7, 0x401F00);
h::poke8(m, RECS + 0x24, 3);
h::poke32(m, RECS, 0x10000);
h::poke32(m, RECS + 0x0C, 0x40000);
call_1912c(m, "j7");
want(h::rd32(m, RECS + 0x0C), 0x50000, "j7 the fold moves the position");
want(h::rd32(m, RECS + 0x1C), 0x401F00, "j7 the pointer stays put");
// +0x1B is an ODD offset, so it is the low half of the word at
// +0x1A; a word read AT it would return +0x1C's high byte.
want(h::rd16(m, RECS + 0x1A) & 0xFF, 1, "j7 +0x1B bumped");
vectors += 1;
print("j7 ok");

// J8: the ninth record is reached, which an off-by-one count or
// a wrong stride would miss.
h::poke16(m, GATE, 4);
clear_recs(m, RECS);
clear_play(m, PLAY, CNT);
put_rec(m, RECS, 8, 5, 0, 0x401F00);
h::poke32(m, 0x401F00, 0);
call_1912c(m, "j8");
want(h::rd16(m, RECS + 8 * 0x28 + 0x24) / 0x100, 1,
     "j8 the ninth record is walked");
vectors += 1;
print("j8 ok");

print("diff_1912c: " + vectors + " vectors ok");
