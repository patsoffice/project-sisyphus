// diff_1a8d2.rhai - ROM-vs-C differential for $1A8D2, the sprite
// emitter $26F3E runs twenty-three times. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_1a8d2.rhai \
//     --machine marblemadness <roms>
//
// It appends one entry per sprite part to FOUR PARALLEL STREAMS,
// through the four cursors of sis_mobcur, and numbers each from
// sis_mobseq:
//
//   $4003FA -> the picture word ored with the caller's attribute
//   $4003FE -> the encoded x
//   $4003F6 -> the encoded y, ored with the flip bit
//   $400402 -> the sequence number, then sis_mobseq is bumped
//
// All four advance by one word per part. WHICH CURSOR TAKES WHAT is
// the thing a wrong port gets wrong invisibly if the streams are
// staged at the same place, so every vector here stages them 128
// bytes apart in real motion-object RAM and reads all three back.
//
// THE POSITION ENCODING is (delta + base + offset) << 5 & $3FE0,
// masked AFTER the shift, so a sum past nine bits wraps into the
// field rather than clamping. V6 pins that.
//
// THE ATTRIBUTE BYTE GOES IN THE LOW BYTE OF THE Y WORD, which is not
// what it looks like it should be: $1A94A ors it into D4's low byte
// with `or.b` and $1A958 ors all of D4 into the masked position, so
// the byte's bits 5 to 7 OVERLAP the position field's bottom three.
// Writing these vectors against a high-byte placement is what caught
// it, and a port that shifted the byte up eight would pass any vector
// whose attribute byte is zero.
//
// TWO LIST FORMATS, chosen by the first byte of the part list. A
// count is format A: one x offset, one attribute byte and one y
// offset, then that many picture words, so the whole run shares a row
// and a palette and steps only in x. A $FF is format B: a byte is
// skipped, then a count and one x offset, and then EACH part carries
// its own attribute byte and y offset before its word.
//
// THE FLIP IS BIT 0 OF THE PART POINTER and does two things at once:
// $8000 into every y word and the x step reversed from +$100 to
// -$100. A port that did one and not the other passes any vector
// that only reads one stream, which is why V4 and V5 read both.
//
// A FRAME OF -1 EMITS NOTHING AND MOVES NOTHING, which is what V7
// pins. $1A906 jumps to the EPILOGUE rather than the rts, so the ROM
// stores the cursors back with the values it loaded - but those are
// the same values, so an early `return` is INDISTINGUISHABLE here and
// in any state-comparing oracle. V7 does not claim to check which
// shape the port took, only that -1 leaves everything as it was.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE: $1A8D2 is substituted.
let m = open_lenient("marblemadness", "build/romset-mod");

const SATTR = 0xA02080;   // what $4003FA walks
const SX = 0xA02100;      // what $4003FE walks
const SY = 0xA02000;      // what $4003F6 walks
const SSEQ = 0xA02180;    // what $400402 walks
const FRAME = 0x401400;   // a staged struct sis_frame
const PARTS = 0x401420;   // a staged part list

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Clear the four streams, point the cursors at them, and zero the
// sequence counter. The streams are filled with a sentinel first so a
// stream a port never touched is distinguishable from one it wrote a
// zero into.
fn arena(m) {
    h::budget(m, 1);
    h::arm_trap(m);
    // 48 words and not 8: V10 runs 32 parts and the streams are 64
    // words apart, so this clears past the longest run without
    // reaching the next stream's base.
    for k in 0..48 {
        h::poke16(m, 0xA02080 + k * 2, 0xDEAD);
        h::poke16(m, 0xA02100 + k * 2, 0xDEAD);
        h::poke16(m, 0xA02000 + k * 2, 0xDEAD);
        h::poke16(m, 0xA02180 + k * 2, 0xDEAD);
    }
    h::poke32(m, 0x4003FA, 0xA02080);
    h::poke32(m, 0x4003FE, 0xA02100);
    h::poke32(m, 0x4003F6, 0xA02000);
    h::poke32(m, 0x400402, 0xA02180);
    h::poke16(m, 0x400406, 0);
}

// A frame descriptor: two signed bases and the part-list pointer, with
// `flip` set into bit 0.
fn frame(m, bx, by, flip) {
    h::poke8(m, 0x401400, bx);
    h::poke8(m, 0x401401, by);
    h::poke8(m, 0x401402, 0x5A);
    h::poke8(m, 0x401403, 0x5A);
    h::poke32(m, 0x401408, 0x401420 + flip);
}

// Format A: count, x offset, attribute byte, y offset, then `count`
// picture words.
fn parts_a(m, count, xoff, abyte, yoff, words) {
    h::poke8(m, 0x401420, count);
    h::poke8(m, 0x401421, xoff);
    h::poke8(m, 0x401422, abyte);
    h::poke8(m, 0x401423, yoff);
    for k in 0..words.len() {
        h::poke16(m, 0x401424 + k * 2, words[k]);
    }
}

// Format B: $FF, a skipped byte, count, x offset, then per part an
// attribute byte, a y offset and a picture word.
fn parts_b(m, count, xoff, trips) {
    h::poke8(m, 0x401420, 0xFF);
    h::poke8(m, 0x401421, 0x5A);
    h::poke8(m, 0x401422, count);
    h::poke8(m, 0x401423, xoff);
    let at = 0x401424;
    for t in trips {
        h::poke8(m, at, t[0]);
        h::poke8(m, at + 1, t[1]);
        h::poke16(m, at + 2, t[2]);
        at += 4;
    }
}

fn emit(m, label, dx, dy, attr) {
    h::plant(m, 0x401280, 0x1A8D2, label, 200, [0x401400, dx, dy, attr]);
}

fn enc(v) {
    ((v * 32) & 0x3FE0)
}

// ---- V1: format A, one part, every stream read ----

arena(m);
frame(m, 3, 5, 0);
parts_a(m, 1, 2, 0x11, 4, [0x1234]);
emit(m, "1a8d2 a1", 0x10, 0x20, 0x4000);
want(h::rd16(m, 0xA02100), enc(0x10 + 3 + 2), "1a8d2 a1 x");
want(h::rd16(m, 0xA02000), enc(0x20 + 5 + 4) | 0x11,
     "1a8d2 a1 y carries the attribute byte in its low byte");
want(h::rd16(m, 0xA02080), 0x1234 | 0x4000, "1a8d2 a1 picture ored");
want(h::rd16(m, 0xA02180), 0, "1a8d2 a1 sequence");
want(h::rd16(m, 0x400406), 1, "1a8d2 a1 counter bumped once");
vectors += 5;

// And the cursors advanced by exactly one word each.
want(h::rd32(m, 0x4003FA), 0xA02082, "1a8d2 a1 attr cursor");
want(h::rd32(m, 0x4003FE), 0xA02102, "1a8d2 a1 x cursor");
want(h::rd32(m, 0x4003F6), 0xA02002, "1a8d2 a1 y cursor");
want(h::rd32(m, 0x400402), 0xA02182, "1a8d2 a1 seq cursor");
vectors += 4;

// Nothing beyond the first entry of any stream was touched.
want(h::rd16(m, 0xA02082), 0xDEAD, "1a8d2 a1 wrote one attr word");
want(h::rd16(m, 0xA02102), 0xDEAD, "1a8d2 a1 wrote one x word");
vectors += 2;

// ---- V2: format A, a run, which shares y and steps x ----

arena(m);
frame(m, 0, 0, 0);
parts_a(m, 3, 0, 0x22, 1, [0xAAAA, 0xBBBB, 0xCCCC]);
emit(m, "1a8d2 a3", 0, 0, 0);
for k in 0..3 {
    want(h::rd16(m, 0xA02100 + k * 2), (enc(0) + k * 0x100) & 0xFFFF,
         "1a8d2 a3 x steps by 100 at " + k);
    want(h::rd16(m, 0xA02000 + k * 2), enc(1) | 0x22,
         "1a8d2 a3 y is shared at " + k);
    want(h::rd16(m, 0xA02180 + k * 2), k, "1a8d2 a3 sequence at " + k);
}
want(h::rd16(m, 0xA02080), 0xAAAA, "1a8d2 a3 first word");
want(h::rd16(m, 0xA02082), 0xBBBB, "1a8d2 a3 second word");
want(h::rd16(m, 0xA02084), 0xCCCC, "1a8d2 a3 third word");
want(h::rd16(m, 0x400406), 3, "1a8d2 a3 counter bumped three times");
vectors += 13;

// ---- V3: format B, where y and the attribute are PER PART ----

arena(m);
frame(m, 0, 0, 0);
parts_b(m, 3, 0, [[0x10, 1, 0x1111], [0x20, 2, 0x2222], [0x30, 3, 0x3333]]);
emit(m, "1a8d2 b3", 0, 0, 0);
for k in 0..3 {
    want(h::rd16(m, 0xA02000 + k * 2), enc(k + 1) | ((k + 1) * 0x10),
         "1a8d2 b3 y and attribute both vary at " + k);
    want(h::rd16(m, 0xA02100 + k * 2), (enc(0) + k * 0x100) & 0xFFFF,
         "1a8d2 b3 x still steps at " + k);
}
want(h::rd16(m, 0xA02080), 0x1111, "1a8d2 b3 first word");
want(h::rd16(m, 0xA02084), 0x3333, "1a8d2 b3 third word");
want(h::rd16(m, 0x400406), 3, "1a8d2 b3 counter");
vectors += 9;

// ---- V4 and V5: the flip, in BOTH of its effects ----

// Format A flipped: $8000 into y and the x step reversed.
arena(m);
frame(m, 0, 0, 1);
parts_a(m, 3, 0, 0, 0, [1, 2, 3]);
emit(m, "1a8d2 a flip", 0, 0, 0);
for k in 0..3 {
    want(h::rd16(m, 0xA02000 + k * 2), 0x8000,
         "1a8d2 a flip sets 8000 in y at " + k);
    want(h::rd16(m, 0xA02100 + k * 2), (0x10000 - k * 0x100) & 0xFFFF,
         "1a8d2 a flip steps x backwards at " + k);
}
vectors += 6;

// Format B flipped, which keeps the flip across its per-part reset of
// the attribute byte. $1A982 ands back to $8000 before oring.
arena(m);
frame(m, 0, 0, 1);
parts_b(m, 2, 0, [[0x10, 0, 1], [0x20, 0, 2]]);
emit(m, "1a8d2 b flip", 0, 0, 0);
want(h::rd16(m, 0xA02000), 0x8000 | 0x10,
     "1a8d2 b flip keeps 8000 beside the first attribute byte");
want(h::rd16(m, 0xA02002), 0x8000 | 0x20,
     "1a8d2 b flip keeps it across the reset");
want(h::rd16(m, 0xA02102), 0xFF00, "1a8d2 b flip steps x backwards");
vectors += 3;

// ---- V6: the mask is applied AFTER the shift, so it wraps ----

// A sum of $200 shifts to $4000, which the mask takes to 0, and $201
// to $4020 which it takes to $20. A port that masked before shifting
// or that clamped would answer differently for both.
arena(m);
frame(m, 0, 0, 0);
parts_a(m, 1, 0, 0, 0, [0]);
emit(m, "1a8d2 wrap0", 0x200, 0x200, 0);
want(h::rd16(m, 0xA02100), 0, "1a8d2 a sum of 200 wraps the x field to 0");
want(h::rd16(m, 0xA02000), 0, "1a8d2 and the y field");
vectors += 2;

arena(m);
frame(m, 0, 0, 0);
parts_a(m, 1, 1, 0, 1, [0]);
emit(m, "1a8d2 wrap1", 0x200, 0x200, 0);
want(h::rd16(m, 0xA02100), 0x20, "1a8d2 a sum of 201 wraps to 20");
want(h::rd16(m, 0xA02000), 0x20, "1a8d2 and the y field too");
vectors += 2;

// ---- V7: a frame of -1 emits nothing and moves nothing ----

arena(m);
h::poke32(m, 0x4003FA, 0xA02086);
h::poke32(m, 0x4003FE, 0xA02106);
h::poke32(m, 0x4003F6, 0xA02006);
h::poke32(m, 0x400402, 0xA02186);
h::poke16(m, 0x400406, 0x1234);
h::plant(m, 0x401280, 0x1A8D2, "1a8d2 none", 200, [0xFFFFFFFF, 1, 2, 3]);
want(h::rd32(m, 0x4003FA), 0xA02086, "1a8d2 -1 leaves the attr cursor");
want(h::rd32(m, 0x4003FE), 0xA02106, "1a8d2 -1 leaves the x cursor");
want(h::rd32(m, 0x4003F6), 0xA02006, "1a8d2 -1 leaves the y cursor");
want(h::rd32(m, 0x400402), 0xA02186, "1a8d2 -1 leaves the seq cursor");
want(h::rd16(m, 0x400406), 0x1234, "1a8d2 -1 leaves the counter");
want(h::rd16(m, 0xA02086), 0xDEAD, "1a8d2 -1 emits nothing");
vectors += 6;

// ---- V8: the bases are SIGNED ----

arena(m);
frame(m, 0xFD, 0xFB, 0);   // -3 and -5
parts_a(m, 1, 0, 0, 0, [0]);
emit(m, "1a8d2 signed base", 0x10, 0x20, 0);
want(h::rd16(m, 0xA02100), enc(0x10 - 3), "1a8d2 a negative x base");
want(h::rd16(m, 0xA02000), enc(0x20 - 5), "1a8d2 a negative y base");
vectors += 2;

// And the part offsets are signed too.
arena(m);
frame(m, 0, 0, 0);
parts_a(m, 1, 0xFE, 0, 0xFC, [0]);   // -2 and -4
emit(m, "1a8d2 signed off", 0x10, 0x20, 0);
want(h::rd16(m, 0xA02100), enc(0x10 - 2), "1a8d2 a negative x offset");
want(h::rd16(m, 0xA02000), enc(0x20 - 4), "1a8d2 a negative y offset");
vectors += 2;

// ---- V9: the counter carries on from where it was ----

arena(m);
h::poke16(m, 0x400406, 0x40);
frame(m, 0, 0, 0);
parts_a(m, 2, 0, 0, 0, [0, 0]);
emit(m, "1a8d2 seq base", 0, 0, 0);
want(h::rd16(m, 0xA02180), 0x40, "1a8d2 the sequence starts where it was");
want(h::rd16(m, 0xA02182), 0x41, "1a8d2 and counts up");
want(h::rd16(m, 0x400406), 0x42, "1a8d2 and is left past the run");
vectors += 3;

// ---- V10: a 32-part run, against the ROM at depth ----

// The short runs above all fit in a handful of iterations. This one
// walks the loop 32 times and compares EVERY entry of all four streams
// against Atari's, which is what a host test of the same property
// could not do: the answers here are the ROM's, not mine. It also
// reaches part offsets that carry the x sum past the $3FE0 field and
// back round, which no shorter vector does.
arena(m);
frame(m, 1, 1, 0);
parts_a(m, 32, 3, 0x07, 5, []);
for k in 0..32 {
    h::poke16(m, 0x401424 + k * 2, 0x1000 + k);
}
emit(m, "1a8d2 a32", 0x40, 0x50, 0x0800);
for k in 0..32 {
    want(h::rd16(m, 0xA02080 + k * 2), (0x1000 + k) | 0x0800,
         "1a8d2 a32 picture at " + k);
    want(h::rd16(m, 0xA02100 + k * 2),
         (enc(0x40 + 1 + 3) + k * 0x100) & 0xFFFF,
         "1a8d2 a32 x at " + k);
    want(h::rd16(m, 0xA02000 + k * 2), enc(0x50 + 1 + 5) | 0x07,
         "1a8d2 a32 y at " + k);
    want(h::rd16(m, 0xA02180 + k * 2), k, "1a8d2 a32 sequence at " + k);
}
want(h::rd16(m, 0x400406), 32, "1a8d2 a32 counter");
want(h::rd32(m, 0x4003FA), 0xA02080 + 64, "1a8d2 a32 attr cursor");
want(h::rd16(m, 0xA02080 + 64), 0xDEAD, "1a8d2 a32 stopped at 32");
vectors += 131;

print("diff_1a8d2 ok: " + vectors + " vectors - four streams kept " +
      "apart, both list formats, the flip in both of its effects, the " +
      "mask after the shift, a frame of -1 and a 32-part run");
