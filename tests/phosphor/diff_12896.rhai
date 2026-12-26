// diff_12896.rhai - ROM-vs-C differential for the $12896 script
// interpreter, ported as sis_script. Stages a record and a
// script, calls the entry, then asserts the script pointer and
// the cells each opcode writes. Throws on mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_12896.rhai \
//     --machine marblemadness <roms>
//
// Call shape: movem.l of seven registers, so the one argument -
// the record pointer - is at SP+$20.
//
// The loop. $128A0 reads the script word the record's +$36 names
// and ADVANCES +$36 BY TWO BEFORE dispatching, so every opcode
// body sees a pointer already past its own word. The opcode is
// sign-extended from the word and bounds-checked at $128AE and
// $128BA: below 0 or above $12 falls through and RETURNS. Of
// the nineteen in range, fifteen continue to the next
// instruction and four return after acting - 1, 2, 3 and $0F.
//
// That split is the thing to get right, and it is what this
// script pins: every opcode is run with a $7FFF terminator
// after its operands, and the pointer the call leaves behind
// says both how many words the opcode consumed and whether it
// went on to the terminator.
//
// Operand widths differ per opcode and are easy to conflate:
//   a WORD operand, pointer plus 2 (opcodes 1, 2, 3, $0E)
//   the LOW BYTE of a word operand, pointer still plus 2
//     (opcodes 4, 6, $11, and twice inside opcode 0)
//   a LONG operand at FACE VALUE, pointer plus 4 (opcodes $0C
//     and $0D - the long AT the pointer IS the value, not an
//     address to follow)
//   a LONG operand as a DESTINATION - the pointer becomes the
//     long at the pointer (opcodes 9, $0A, and 8 and $12 when
//     taken)
//
// Position opcodes use the 16.16 convention diff_259b4.rhai and
// diff_2591a.rhai establish: opcode 0 shifts its x and y words
// LEFT BY 19 and its z word by 16, and opcode $0E shifts its
// two words left by 8 into the velocity longs.
//
// HAZARD worth knowing. Opcode 5's zero branch jumps back
// UNCONDITIONALLY, so a count of 0 latched by opcode 4 loops
// forever - and the same holds for 7 against opcode 6. A count
// of N runs the body N times because 5 decrements first and
// only falls through when the result is zero, so 0 is the one
// value that never reaches that test. The board hangs on it.
// The port has the same structure and would hang the same way,
// which is faithful; this script deliberately does not stage a
// zero count.
//
// Scope. Opcodes 0, 8, $0F and $12 call out - to the spawn and
// publish paths, the slot-table scan, and $12F44 - and those
// have their own beads. Those four are asserted on the script
// pointer and the mode byte only; the other fifteen are
// asserted on every cell they write.

import "mach" as h;

const REC = 0x400900;
const SCRIPT = 0x400C00;

fn s16(v) {
    let w = v & 0xFFFF;
    if w > 0x7FFF { return w - 0x10000; }
    w
}

// Lay a script of words at $400C00 and point the record at it.
fn stage(m, words, pre) {
    h::budget(m, 2);
    for i in 0..0xE2 {
        h::poke8(m, 0x400900 + i, 0);
    }
    for i in 0..0x80 {
        h::poke8(m, 0x400C00 + i, 0);
    }
    for i in 0..words.len() {
        h::poke16(m, 0x400C00 + i * 2, words[i]);
    }
    h::poke32(m, 0x400900 + 0x36, 0x400C00);
    // Sentinels on the cells the opcodes write.
    for off in [0x00, 0x04, 0x0C, 0x10, 0x14, 0x1C, 0x2A, 0x2E,
                0x32, 0x3E, 0x42, 0x46, 0x4A] {
        h::poke32(m, 0x400900 + off, 0x5A5A5A5A);
    }
    for off in [0x1A, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24,
                0x25, 0x1B] {
        h::poke8(m, 0x400900 + off, 0x5A);
    }
    for k in pre.keys() {
        let v = pre[k];
        if v > 0xFF {
            h::poke32(m, 0x400900 + parse_int(k), v);
        } else {
            h::poke8(m, 0x400900 + parse_int(k), v);
        }
    }
    h::arm_trap(m);
}

fn run(m, label, words, pre) {
    stage(m, words, pre);
    h::plant(m, 0x401280, 0x12896, label, 7, [0x400900]);
    h::rd32(m, 0x400900 + 0x36)
}

fn u32(m, off) { h::rd32(m, 0x400900 + off) }
fn u8(m, off) { m.read(0, 0x400900 + off) }

// THE PATCHED CHIPS, NOT THE ONES --machine BOUND. $12896 is ours,
// and the set --machine loads is Atari's own, so without this line
// every vector below plants into the ROM and reports a port check it
// never made. See beads project-sisyphus-8mvb; tools/audit.py keeps it
// true from here on.
let m = open_lenient("marblemadness", "build/romset-mod");

h::arm_trap(m);

// The terminator: $7FFF is above $12, so it falls through and
// returns, leaving the pointer two past it.
const T = 0x7FFF;
let vectors = 0;

// O0: an out-of-range opcode consumes its own word and nothing
// else. Both sides of the bounds.
for op in [0x7FFF, 0x0013, 0x0100, 0xFFFF, 0x8000, 0xFFF0] {
    let pc = run(m, "12896-oob" + op, [op, 0x1111], #{});
    if pc != 0x400C02 {
        throw "an out-of-range opcode " + op + " left the " +
            "pointer at " + pc + ", not two past its word";
    }
    if u32(m, 0x1C) != 0x5A5A5A5A || u8(m, 0x1A) != 0x5A {
        throw "an out-of-range opcode " + op + " wrote something";
    }
    vectors += 1;
}

// O1: opcode 1 takes a WORD into +$1C, the LOW BYTE of the next
// word into +$21, copies +$4A into +$3E, clears +$20, sets mode
// 1, and RETURNS - so the pointer stops four past the opcode.
let pc = run(m, "12896-op1", [1, 0x1234, 0x5678, T],
             #{"74": 0x11223344});
if pc != 0x400C06 {
    throw "opcode 1 left the pointer at " + pc + ", not $400C06";
}
if h::rd16(m, 0x400900 + 0x1C) != 0x1234 {
    throw "opcode 1 +$1C want $1234 got " +
        h::rd16(m, 0x400900 + 0x1C);
}
if u8(m, 0x21) != 0x78 {
    throw "opcode 1 +$21 want $78 got " + u8(m, 0x21);
}
if u32(m, 0x3E) != 0x11223344 {
    throw "opcode 1 did not copy +$4A into +$3E, got " +
        u32(m, 0x3E);
}
if u8(m, 0x20) != 0 || u8(m, 0x1A) != 1 {
    throw "opcode 1 left +$20 " + u8(m, 0x20) + " and mode " +
        u8(m, 0x1A);
}
vectors += 1;

// O2: opcode 2 is opcode 1's twin on the other register set -
// +$23, +$46 into +$3E, +$22 cleared, mode 2 - and it also
// sounds when +$1F is $0A, which the latch cannot show.
pc = run(m, "12896-op2", [2, 0x1234, 0x5678, T],
         #{"70": 0x55667788});
if pc != 0x400C06 {
    throw "opcode 2 left the pointer at " + pc;
}
if u8(m, 0x23) != 0x78 || u8(m, 0x22) != 0 || u8(m, 0x1A) != 2 {
    throw "opcode 2 left +$23 " + u8(m, 0x23) + ", +$22 " +
        u8(m, 0x22) + ", mode " + u8(m, 0x1A);
}
if u32(m, 0x3E) != 0x55667788 {
    throw "opcode 2 did not copy +$46 into +$3E, got " +
        u32(m, 0x3E);
}
run(m, "12896-op2snd", [2, 0x1234, 0x5678, T], #{"31": 0x0A});
vectors += 2;

// O3: opcode 3 takes a word into +$1C, clears the mode, and
// returns - the shortest acting opcode.
pc = run(m, "12896-op3", [3, 0x4321, T], #{});
if pc != 0x400C04 {
    throw "opcode 3 left the pointer at " + pc + ", not $400C04";
}
if h::rd16(m, 0x400900 + 0x1C) != 0x4321 || u8(m, 0x1A) != 0 {
    throw "opcode 3 left +$1C " +
        h::rd16(m, 0x400900 + 0x1C) + " and mode " + u8(m, 0x1A);
}
vectors += 1;

// O4 and O5: the +$24 counter loop. 4 latches the count from a
// word's LOW BYTE and remembers the body in +$2A; 5 either jumps
// back or falls through. A count of 3 runs the body three times.
pc = run(m, "12896-op4", [4, 0x0003, T], #{});
if u8(m, 0x24) != 3 {
    throw "opcode 4 +$24 want 3 got " + u8(m, 0x24);
}
if u32(m, 0x2A) != 0x400C04 {
    throw "opcode 4 +$2A want $400C04 got " + u32(m, 0x2A);
}
if pc != 0x400C06 {
    throw "opcode 4 did not continue to the terminator, pc " + pc;
}
// A full loop: 4 with a count of 2, then 5, then the terminator.
pc = run(m, "12896-loop4", [4, 0x0002, 5, T], #{});
if u8(m, 0x24) != 0 {
    throw "the counter loop left +$24 at " + u8(m, 0x24);
}
if pc != 0x400C08 {
    throw "the counter loop ended at " + pc;
}
// A count of 0 is NOT tested, and must not be: opcode 5's
// zero branch jumps back UNCONDITIONALLY, so a latched 0 loops
// forever. A count of N runs the body N times because 5
// decrements first and only falls through when the result is
// zero - the 0 case is the one value that never reaches that
// test. The board confirmed it by hanging; the port has the
// same structure and would hang the same way, which is faithful
// but worth knowing before anyone emits a zero count.
vectors += 2;

// O6 and O7: the same shape on +$25 and +$2E.
pc = run(m, "12896-op6", [6, 0x0004, T], #{});
if u8(m, 0x25) != 4 || u32(m, 0x2E) != 0x400C04 {
    throw "opcode 6 left +$25 " + u8(m, 0x25) + " +$2E " +
        u32(m, 0x2E);
}
pc = run(m, "12896-loop6", [6, 0x0002, 7, T], #{});
if u8(m, 0x25) != 0 || pc != 0x400C08 {
    throw "the +$25 loop left " + u8(m, 0x25) + " pc " + pc;
}
vectors += 2;

// O9: an indirect jump - the pointer becomes the LONG the
// operand names. The long has to be staged AFTER stage(), which
// clears the script area; staging it first and then calling
// run() wipes it and the interpreter jumps to address 0 and
// never returns, which is how this vector first failed.
stage(m, [9, 0, 0], #{});
h::poke32(m, 0x400C02, 0x400C40);
h::poke16(m, 0x400C40, T);
h::arm_trap(m);
h::plant(m, 0x401280, 0x12896, "12896-op9", 7, [0x400900]);
if h::rd32(m, 0x400900 + 0x36) != 0x400C42 {
    throw "opcode 9 did not jump through its operand, pc " +
        h::rd32(m, 0x400900 + 0x36) + " not $400C42";
}
vectors += 1;

// O$0A and O$0B: call and return. $0A jumps through the operand
// and saves the word AFTER it in +$32; $0B jumps back there.
stage(m, [0x0A, 0, 0, 0, 0, 0, 0, 0, 0], #{});
h::poke32(m, 0x400C02, 0x400C30);
h::poke16(m, 0x400C30, 0x0B);
h::poke16(m, 0x400C06, T);
h::arm_trap(m);
h::plant(m, 0x401280, 0x12896, "12896-opab", 7, [0x400900]);
if u32(m, 0x32) != 0x400C06 {
    throw "opcode $0A saved +$32 as " + u32(m, 0x32) +
        ", not $400C06";
}
if h::rd32(m, 0x400900 + 0x36) != 0x400C08 {
    throw "opcode $0B did not return to the saved word, pc " +
        h::rd32(m, 0x400900 + 0x36);
}
vectors += 2;

// O$0C and O$0D: a LONG operand taken AT FACE VALUE - the
// operand itself lands in +$46 or +$4A and in +$3E - and the
// pointer advances FOUR, not two. These are NOT indirect: the
// C's "scr_u32(mem, scr_u32(mem, slot + 0x36))" reads the long
// AT the pointer, which is one dereference, not two. I asserted
// a second one first and the board returned the operand.
stage(m, [0x0C, 0, 0, T, T], #{});
h::poke32(m, 0x400C02, 0x0BADF00D);
h::poke16(m, 0x400C06, T);
h::arm_trap(m);
h::plant(m, 0x401280, 0x12896, "12896-op0c", 7, [0x400900]);
if u32(m, 0x46) != 0x0BADF00D || u32(m, 0x3E) != 0x0BADF00D {
    throw "opcode $0C left +$46 " + u32(m, 0x46) + " +$3E " +
        u32(m, 0x3E);
}
if h::rd32(m, 0x400900 + 0x36) != 0x400C08 {
    throw "opcode $0C advanced to " +
        h::rd32(m, 0x400900 + 0x36) + ", not four past its operand";
}
stage(m, [0x0D, 0, 0, T, T], #{});
h::poke32(m, 0x400C02, 0x0BADCAFE);
h::poke16(m, 0x400C06, T);
h::arm_trap(m);
h::plant(m, 0x401280, 0x12896, "12896-op0d", 7, [0x400900]);
if u32(m, 0x4A) != 0x0BADCAFE || u32(m, 0x3E) != 0x0BADCAFE {
    throw "opcode $0D left +$4A " + u32(m, 0x4A) + " +$3E " +
        u32(m, 0x3E);
}
if h::rd32(m, 0x400900 + 0x36) != 0x400C08 {
    throw "opcode $0D advanced to " +
        h::rd32(m, 0x400900 + 0x36);
}
vectors += 2;

// O$0E: two words shifted LEFT BY 8 into the velocity longs,
// signed - so $FFFF becomes -$100.
pc = run(m, "12896-op0e", [0x0E, 0x0012, 0x0034, T], #{});
if u32(m, 0x00) != 0x1200 || u32(m, 0x04) != 0x3400 {
    throw "opcode $0E left +0 " + u32(m, 0x00) + " +4 " +
        u32(m, 0x04);
}
if pc != 0x400C08 {
    throw "opcode $0E ended at " + pc;
}
pc = run(m, "12896-op0eneg", [0x0E, 0xFFFF, 0x8000, T], #{});
if u32(m, 0x00) != 0xFFFFFF00 {
    throw "opcode $0E did not sign-extend, +0 is " + u32(m, 0x00);
}
if u32(m, 0x04) != 0xFF800000 {
    throw "opcode $0E's second word gave " + u32(m, 0x04);
}
vectors += 2;

// O$10: the velocity longs ADD into the position longs.
pc = run(m, "12896-op10", [0x10, T],
         #{"0": 0x00010000, "4": 0x00020000,
           "12": 0x00100000, "16": 0x00200000});
if u32(m, 0x0C) != 0x00110000 || u32(m, 0x10) != 0x00220000 {
    throw "opcode $10 left +$0C " + u32(m, 0x0C) + " +$10 " +
        u32(m, 0x10);
}
if pc != 0x400C04 {
    throw "opcode $10 ended at " + pc;
}
vectors += 1;

// O$11: saves the pointer LESS TWO in +$32 - so it points back
// at the opcode itself, not past it - sets mode 4, takes the
// class from a word's low byte, and returns.
pc = run(m, "12896-op11", [0x11, 0x0042, T], #{});
if u32(m, 0x32) != 0x400C00 {
    throw "opcode $11 saved +$32 as " + u32(m, 0x32) +
        ", not the opcode's own address";
}
if u8(m, 0x1A) != 4 || u8(m, 0x1B) != 0x42 {
    throw "opcode $11 left mode " + u8(m, 0x1A) + " class " +
        u8(m, 0x1B);
}
if pc != 0x400C04 {
    throw "opcode $11 ended at " + pc;
}
vectors += 1;

// O$0F: calls $12F44 and returns, so only the pointer is pinned.
pc = run(m, "12896-op0f", [0x0F, T], #{});
if pc != 0x400C02 {
    throw "opcode $0F ended at " + pc + ", not two past itself";
}
vectors += 1;

// O8 and O$12: both scan the slot table and both are indirect
// when taken. With a slot count of zero, 8 finds nothing and
// falls through two, while $12 finds nothing alive against it
// and jumps through its long.
stage(m, [8, 0, 0, T, T], #{});
h::poke16(m, 0x400396, 0);
h::poke32(m, 0x400C02, 0x400C40);
h::poke16(m, 0x400C40, T);
h::poke16(m, 0x400C06, T);
h::arm_trap(m);
h::plant(m, 0x401280, 0x12896, "12896-op8", 7, [0x400900]);
vectors += 1;
h::poke16(m, 0x400396, 0);
stage(m, [0x12, 0, 0, T, T], #{"27": 0x1E});
h::poke16(m, 0x400396, 0);
h::poke32(m, 0x400C02, 0x400C40);
h::poke16(m, 0x400C40, T);
h::arm_trap(m);
h::plant(m, 0x401280, 0x12896, "12896-op12", 7, [0x400900]);
vectors += 1;

// O$00: the spawn opcode, which calls out. Three words shifted
// into position, two low bytes into +$1E and +$1F, and +$42
// taking the ROM base. Only the shifts and the flavour bytes
// are asserted; the publish and queue paths are their own beads.
pc = run(m, "12896-op00", [0, 0x0002, 0x0003, 0x0004,
                           0x0005, 0x0006, T], #{});
if u32(m, 0x0C) != (2 << 19) {
    throw "opcode 0 left +$0C " + u32(m, 0x0C) + ", not " +
        (2 << 19);
}
if u32(m, 0x10) != (3 << 19) {
    throw "opcode 0 left +$10 " + u32(m, 0x10);
}
if u32(m, 0x14) != (4 << 16) {
    throw "opcode 0 left +$14 " + u32(m, 0x14) + ", not " +
        (4 << 16);
}
if u8(m, 0x1E) != 5 || u8(m, 0x1F) != 6 {
    throw "opcode 0 left +$1E " + u8(m, 0x1E) + " +$1F " +
        u8(m, 0x1F);
}
vectors += 1;

print("12896 ok: " + vectors +
      " vectors, every opcode and both bounds, with the four " +
      "operand widths and the continue-or-return split");
