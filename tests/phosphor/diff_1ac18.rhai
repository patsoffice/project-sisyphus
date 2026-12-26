// diff_1ac18.rhai - ROM-vs-C differential for $1AC18, the trackball
// delta reader under $28788.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1ac18.rhai \
//     --machine marblemadness <roms>
//
// For each of TWO players - a fixed count, not the $400396 word -
// and each of two axes, it reads a raw byte from the trackball port,
// subtracts the previous raw sample to get a delta, stores the new
// sample, and stores the delta:
//
//   player p, axis X: port $F20000 + p*4 + 1, prev +201, delta +199
//   player p, axis Y: port $F20000 + p*4 + 3, prev +200, delta +198
//
// The subtraction is a BYTE sub, so it wraps mod 256 and is read
// back signed. That is the whole point of the clamp that follows.
//
// THE CLAMP IS WRAP CORRECTION, and it inverts. When the delta is
// outside -96..96 AND its sign differs from the delta stored last
// time, the hardware counter is taken to have wrapped, so the delta
// is replaced by the extreme of the OTHER direction: a positive
// delta becomes -128 and a negative one becomes 127. Reading the two
// branches the other way round is the obvious mistake and it is
// silent, so both are vectors here.
//
// When the signs AGREE the out-of-range delta is kept as it stands.
//
// $F20000 does not answer a debug read, so the live sample cannot be
// staged. It does not need to be: the routine stores it at +201, so
// one call with a known previous sample reveals it, and every later
// vector picks a previous sample that puts the delta where it wants
// it.
//
// BUT THAT COSTS THIS FILE THE PORT MAPPING ENTIRELY, which is worth
// stating because nothing in the vectors below hints at it. All four
// ports read 0 on the board, so the four are INDISTINGUISHABLE here:
// reading +$3 for X and +$1 for Y passes every vector, and so does
// stepping the port by 2 instead of 4. Both were mutated in and both
// passed.
//
// tests/test_trackball.c is where they are told apart. The host side
// answers each port from an array, so four different values pin which
// byte reaches which field, and that is the group that cannot exist
// here rather than one that was left out.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE: $1AC18 is substituted. Dormant, this
// file ran against Atari's own code and reported its vectors agreeing
// with themselves.
let m = open_lenient("marblemadness", "build/romset-mod");

const REC = 0x400018;
const STRIDE = 226;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Stage both players' four cells, then run.
fn roll(m, px, py, dx, dy) {
    h::budget(m, 1);
    h::arm_trap(m);
    for p in 0..2 {
        let r = 0x400018 + p * 226;
        h::poke8(m, r + 201, px);
        h::poke8(m, r + 200, py);
        h::poke8(m, r + 199, dx);
        h::poke8(m, r + 198, dy);
    }
    h::plant(m, 0x401280, 0x1AC18, "1ac18", 30, []);
}

// One call with a previous sample of 0 leaves the live sample in
// +201 and +200.
roll(m, 0, 0, 0, 0);
let livex = m.read(0, 0x400018 + 201);
let livey = m.read(0, 0x400018 + 200);
let livex1 = m.read(0, 0x400018 + 226 + 201);
print("player 0 live sample x=$" + livex.to_hex() + " y=$" + livey.to_hex());
print("player 1 live sample x=$" + livex1.to_hex());

// An in-range delta passes through untouched. Choosing the previous
// sample as live-50 makes the delta exactly 50.
roll(m, (livex - 50) & 0xFF, (livey - 20) & 0xFF, 0, 0);
want(m.read(0, 0x400018 + 199), 50, "1ac18 an in-range x delta passes");
want(m.read(0, 0x400018 + 198), 20, "1ac18 an in-range y delta passes");
want(m.read(0, 0x400018 + 201), livex, "1ac18 stores the new x sample");
vectors += 3;

// BOTH players are walked, on a 226-byte stride, and the count is a
// fixed 2 rather than the $400396 word. The staging above gave both
// records the same previous sample, so player 1 must land on the
// same delta - and a record 226 bytes further on must NOT.
want(m.read(0, 0x400018 + 226 + 199), 50, "1ac18 player 1 gets its delta");
want(m.read(0, 0x400018 + 226 + 201), livex1,
     "1ac18 player 1 stores its own sample");
want(m.read(0, 0x400018 + 452 + 199), 0,
     "1ac18 stops after two players");
vectors += 3;

// The fixed count of 2 really is fixed: setting the player-count
// word to 1 changes nothing.
h::budget(m, 1);
h::arm_trap(m);
h::poke16(m, 0x400396, 1);
for p in 0..3 {
    let r = 0x400018 + p * 226;
    h::poke8(m, r + 201, (livex - 50) & 0xFF);
    h::poke8(m, r + 199, 0);
}
h::plant(m, 0x401280, 0x1AC18, "1ac18 count", 30, []);
want(m.read(0, 0x400018 + 226 + 199), 50,
     "1ac18 ignores the player-count word");
vectors += 1;

// 96 is inside the window and 97 is outside, so the boundary is
// where the comparisons say it is.
roll(m, (livex - 96) & 0xFF, (livey - 96) & 0xFF, 1, 1);
want(m.read(0, 0x400018 + 199), 96, "1ac18 a delta of 96 is in range");
vectors += 1;

// Out of range with AGREEING signs: kept as it stands. A previous
// delta of 1 is positive, as is a delta of 97.
roll(m, (livex - 97) & 0xFF, (livey - 97) & 0xFF, 1, 1);
want(m.read(0, 0x400018 + 199), 97,
     "1ac18 out of range but agreeing signs keeps the delta");
vectors += 1;

// Out of range with DIFFERING signs: a positive delta becomes -128.
roll(m, (livex - 97) & 0xFF, (livey - 97) & 0xFF, 0xFF, 0xFF);
want(m.read(0, 0x400018 + 199), 0x80,
     "1ac18 a positive delta against a negative one becomes -128");
want(m.read(0, 0x400018 + 198), 0x80, "1ac18 the same on the y axis");
vectors += 2;

// And a negative delta becomes 127. A delta of -97 is live+97.
roll(m, (livex + 97) & 0xFF, (livey + 97) & 0xFF, 1, 1);
want(m.read(0, 0x400018 + 199), 127,
     "1ac18 a negative delta against a positive one becomes 127");
vectors += 1;

// -96 is the inclusive edge of the window, so it is kept whatever
// the previous delta was.
roll(m, (livex + 96) & 0xFF, (livey + 96) & 0xFF, 1, 1);
want(m.read(0, 0x400018 + 199), 0xA0, "1ac18 a delta of -96 is in range");
vectors += 1;

// -97 with an agreeing (negative) previous delta is kept.
roll(m, (livex + 97) & 0xFF, (livey + 97) & 0xFF, 0xFF, 0xFF);
want(m.read(0, 0x400018 + 199), 0x9F,
     "1ac18 -97 against a negative previous delta is kept");
vectors += 1;

// The two axes are independent: a clamped x must not disturb y.
roll(m, (livex - 97) & 0xFF, (livey - 10) & 0xFF, 0xFF, 0);
want(m.read(0, 0x400018 + 199), 0x80, "1ac18 x clamps");
want(m.read(0, 0x400018 + 198), 10, "1ac18 while y passes through");
vectors += 2;

print("diff_1ac18 ok: " + vectors + " vectors");
