// diff_26b88.rhai - ROM-vs-C differential for $26B88, the patch
// applier under $28788.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26b88.rhai \
//     --machine marblemadness <roms>
//
// $26B88 drains a byte stack and applies one record per byte.
//
// The stack grows UP from $40040C and $400408 holds a pointer one
// past the top. There are two guards at the loop head:
//
//   $26B92  tst.l (a2)        a ZERO pointer returns at once
//   $26B9E  cmpa.l (a2),a1    with a1 = $40040C, and "bcc", which
//                             is UNSIGNED: the loop ends when the
//                             floor is at or above the pointer
//
// ONLY THE SECOND IS A VECTOR, and this header said both were until
// the port was mutated to find out. A zero cursor is already below
// the floor, so the unsigned compare returns on it too: deleting the
// `tst.l` from sis_palette_drain passes the "a zero pointer writes
// nothing" vector below. The two can only disagree for a floor below
// zero. The vector is kept because it pins the BEHAVIOR on a zero
// cursor, which the lock in the push depends on; what it cannot do is
// tell you which guard delivered it.
//
// A popped byte indexes the record-pointer table at $20AE4 by four.
// The record's first byte is a word count, its second indexes the
// destination-pointer table at $20840 by four, and the words follow
// from the record's third byte on. Each word is stored through its
// own destination long:
//
//   for i in 0..count:
//       *(word *)*(long *)($20840 + listidx * 4 + i * 4) = rec[2 + i]
//
// so index 0 names record $2094C, which writes four words to
// $B002C2, $B002C4, $B002C6 and $B002C8.
//
// Nothing below is hardcoded from that reading: every expectation
// is read out of the ROM tables at the offset the script predicts,
// so a wrong stride or a wrong table base fails on the value.
//
// The inner bound is "cmp.w d1,d0; bge", signed, and d1 is the
// count byte sign-extended - so a count with bit 7 set is negative
// and copies NOTHING. The records the game uses are all small
// positive counts; the port reads it the ROM's way regardless.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE, now that $26B88 is substituted.
let m = open_lenient("marblemadness", "build/romset-mod");

const SP = 0x400408;
const FLOOR = 0x40040C;
const RECTAB = 0x20AE4;
const DSTTAB = 0x20840;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// Clear the sprite cells the records below write into.
fn clear_dst(m) {
    for j in 0..0x40 {
        h::poke16(m, 0xB002C0 + j * 2, 0x0000);
        h::poke16(m, 0xB00480 + j * 2, 0x0000);
    }
}

// Stage a stack of ids, lowest-addressed first. The routine pops
// from the top, so the LAST id given is applied first.
fn stage(m, ids) {
    h::budget(m, 1);
    h::arm_trap(m);
    clear_dst(m);
    let i = 0;
    while i < ids.len() {
        h::poke8(m, 0x40040C + i, ids[i]);
        i += 1;
    }
    h::poke32(m, 0x400408, 0x40040C + ids.len());
}

// ---------------- the two guards ----------------

// A zero pointer returns before anything is touched.
h::budget(m, 1);
h::arm_trap(m);
clear_dst(m);
h::poke32(m, 0x400408, 0);
h::plant(m, 0x401280, 0x26B88, "26b88 null", 30, []);
want(h::rd16(m, 0xB002C2), 0, "26b88 a zero pointer writes nothing");
want(h::rd32(m, 0x400408), 0, "26b88 a zero pointer moves nothing");
vectors += 2;

// A pointer equal to the floor is an empty stack.
h::budget(m, 1);
h::arm_trap(m);
clear_dst(m);
h::poke32(m, 0x400408, 0x40040C);
h::plant(m, 0x401280, 0x26B88, "26b88 empty", 30, []);
want(h::rd16(m, 0xB002C2), 0, "26b88 an empty stack writes nothing");
want(h::rd32(m, 0x400408), 0x40040C, "26b88 an empty stack moves nothing");
vectors += 2;

// ---------------- one record ----------------

// Everything expected is read back out of the ROM at the offsets
// the reading predicts.
let rec0 = h::rd32(m, 0x20AE4);
let cnt0 = m.read(0, rec0);
let lst0 = m.read(0, rec0 + 1);
print("record 0 at $" + rec0.to_hex() + " count " + cnt0 + " list " + lst0);

stage(m, [0]);
h::plant(m, 0x401280, 0x26B88, "26b88 one", 30, []);
want(h::rd32(m, 0x400408), 0x40040C, "26b88 pops the one id");
for i in 0..cnt0 {
    let dst = h::rd32(m, 0x20840 + lst0 * 4 + i * 4);
    let word = h::rd16(m, rec0 + 2 + i * 2);
    want(h::rd16(m, dst), word, "26b88 record 0 word " + i);
}
vectors += 1 + cnt0;

// ---------------- a second record, and ordering ----------------

let rec4 = h::rd32(m, 0x20AE4 + 16);
let cnt4 = m.read(0, rec4);
let lst4 = m.read(0, rec4 + 1);
print("record 4 at $" + rec4.to_hex() + " count " + cnt4 + " list " + lst4);

stage(m, [4]);
h::plant(m, 0x401280, 0x26B88, "26b88 four", 30, []);
for i in 0..cnt4 {
    let dst = h::rd32(m, 0x20840 + lst4 * 4 + i * 4);
    let word = h::rd16(m, rec4 + 2 + i * 2);
    want(h::rd16(m, dst), word, "26b88 record 4 word " + i);
}
vectors += cnt4;

// Both ids on the stack: the whole stack drains in ONE call, which
// is what makes the outer loop a loop rather than a single pop.
stage(m, [0, 4]);
h::plant(m, 0x401280, 0x26B88, "26b88 both", 30, []);
want(h::rd32(m, 0x400408), 0x40040C, "26b88 drains the whole stack");
for i in 0..cnt0 {
    let dst = h::rd32(m, 0x20840 + lst0 * 4 + i * 4);
    want(h::rd16(m, dst), h::rd16(m, rec0 + 2 + i * 2),
         "26b88 both: record 0 word " + i);
}
for i in 0..cnt4 {
    let dst = h::rd32(m, 0x20840 + lst4 * 4 + i * 4);
    want(h::rd16(m, dst), h::rd16(m, rec4 + 2 + i * 2),
         "26b88 both: record 4 word " + i);
}
vectors += 1 + cnt0 + cnt4;

print("diff_26b88 ok: " + vectors + " vectors");
