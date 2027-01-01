// diff_26bee.rhai - ROM-vs-C differential for $26BEE and $26C78,
// the two per-player animation publishers the VBLANK chain runs
// through $28788.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_26bee.rhai \
//     --machine marblemadness <roms>
//
// The two are near-twins and the differences are the whole point of
// pinning them together. Both walk the player records at $400018 on
// a 226-byte stride, for as many players as the word at $400396
// names, and both publish one word from a ROM table to a hardware
// cell. They differ in five ways:
//
//                     $26BEE            $26C78
//   index byte        record +112       record +113
//   extra gate        +216 must be 0    none
//   index shift       asr.l #2 then x2  asr.l #1 then x2
//   tables            $20B34 / $20B54   $20B74 / $20B94
//   publish to        $B00006 / $B0000E $B00016 / $B0001E
//   wrap bound        63                31
//
// In each pair the second of the two is chosen when the record's
// flag byte at +25 is non-zero.
//
// Rather than hardcode the published words, every vector reads the
// ROM table at the offset it expects and asserts the hardware cell
// equals THAT. A wrong shift then fails on the value, not merely on
// a number nobody can check against the ROM.
//
// Two signed reads are pinned because both are easy to miss:
//
// - the index is sign-extended before the shift, so an index with
//   bit 7 set reads BELOW the table rather than far above it.
// - the wrap test is a "ble", which is SIGNED, so a negative index
//   never wraps. $26C78 with index $80 advances to $81 and stays.
//
// Neither is reachable while the routine's own wrap keeps the index
// in range, but the port reads them the same way the ROM does.
//
// THE NEGATIVE INDEX USED TO TELL THE TABLES APART, AND NOTHING DOES
// NOW. $20B74 and $20B94 are byte-for-byte copies of $20B34 and
// $20B54, so a $26C78 that read the first pair publishes the IDENTICAL
// WORD for every index the wrap allows: pointing it at sis_pulsetab0
// was mutated in and every in-range vector passed. Only an index below
// the base separated them, because 128 bytes below $20B74 and 128
// below $20B34 are different ROM.
//
// THAT ASSERTION IS GONE, and this says so rather than letting the
// header keep promising it. The four tables are sis_pulsetab0 to 3
// now, declared arrays that src/palette.c indexes directly, so an
// index of -64 reads 128 bytes below OUR array - whatever the linker
// put there - and not below $20B74. No declaration can fix that: the
// bytes it wants belong to other cells and our .rodata order is the
// linker's to choose under -fdata-sections and --gc-sections.
//
// WHAT IS ACTUALLY LOST IS LESS THAN IT LOOKS. The pairs are
// byte-identical, so in range the table choice has no observable
// consequence at all - the mutation this vector caught would now be a
// mutation that changes nothing. What still separates the two
// ROUTINES is unaffected and checked below: the cursor at +$70 against
// +$71, the destination words 11 and 15 against 3 and 7, the shift,
// the wrap bound, and $26BEE's +$D8 gate.
//
// THE SIGNED WRAP IS STILL PINNED. The second half of that vector -
// that an index of $80 advances to $81 instead of wrapping, because
// the test is a "ble" - is about the cursor and not the table, so it
// survives and is kept.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE, now that $26BEE is substituted. The
// $26C78 half below is still Atari's code either way.
let m = open_lenient("marblemadness", "build/romset-mod");

// THE EXPECTED VALUE COMES FROM THE TABLE THE ROUTINE ACTUALLY READ, and
// since $26BEE is substituted that is OUR array: src/palette.c picks
// sis_pulsetab0 or sis_pulsetab1 by rec->index, and the linker puts them
// in the ROM3 socket. Reading Atari's $20B34 here instead asked a weaker
// question than it looked: the two agree only because the transcription
// is byte identical, so a wrong array would have passed. The ELF is
// loaded for the addresses and the symbols are resolved once.
m.load_elf("build/rom3.elf");
let pulse = [
    m.address(0, "sis_pulsetab0"),
    m.address(0, "sis_pulsetab1"),
    m.address(0, "sis_pulsetab2"),
    m.address(0, "sis_pulsetab3")
];

const REC = 0x400018;
const STRIDE = 226;
const NPLAY = 0x400396;

let vectors = 0;

// Clear one record and the player count, then set the count to n.
fn stage(m, n) {
    h::budget(m, 1);
    for j in 0..(226 * 2) {
        h::poke8(m, 0x400018 + j, 0);
    }
    h::poke16(m, 0x400396, n);
    for j in 0..0x20 {
        h::poke8(m, 0xB00000 + j, 0);
    }
    h::arm_trap(m);
}

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// ---------------- $26BEE ----------------

// $FF in the index byte means inactive: nothing is published and
// the byte is left alone.
stage(m, 1);
h::poke8(m, 0x400018 + 112, 0xFF);
h::plant(m, 0x401280, 0x26BEE, "26bee ff", 30, []);
want(m.read(0, 0x400018 + 112), 0xFF, "26bee FF leaves the index");
want(h::rd16(m, 0xB00006), 0, "26bee FF publishes nothing");
vectors += 2;

// The gate at +216 suppresses the whole arm.
stage(m, 1);
h::poke8(m, 0x400018 + 112, 4);
h::poke8(m, 0x400018 + 216, 1);
h::plant(m, 0x401280, 0x26BEE, "26bee gated", 30, []);
want(m.read(0, 0x400018 + 112), 4, "26bee gate leaves the index");
want(h::rd16(m, 0xB00006), 0, "26bee gate publishes nothing");
vectors += 2;

// Flag clear: table $20B34, cell $B00006, offset (idx >> 2) * 2.
stage(m, 1);
h::poke8(m, 0x400018 + 112, 4);
h::plant(m, 0x401280, 0x26BEE, "26bee low", 30, []);
want(h::rd16(m, 0xB00006), h::rd16(m, pulse[0] + 2),
     "26bee publishes sis_pulsetab0 at offset 2 for index 4");
want(m.read(0, 0x400018 + 112), 5, "26bee advances the index");
vectors += 2;

// Flag set: table $20B54, cell $B0000E, same offset.
stage(m, 1);
h::poke8(m, 0x400018 + 112, 4);
h::poke8(m, 0x400018 + 25, 1);
h::plant(m, 0x401280, 0x26BEE, "26bee high", 30, []);
want(h::rd16(m, 0xB0000E), h::rd16(m, pulse[1] + 2),
     "26bee flag picks sis_pulsetab1 and B0000E");
want(h::rd16(m, 0xB00006), 0, "26bee flag leaves B00006 alone");
vectors += 2;

// The shift is by 2, so indices 4 to 7 all land on offset 2.
stage(m, 1);
h::poke8(m, 0x400018 + 112, 7);
h::plant(m, 0x401280, 0x26BEE, "26bee shift", 30, []);
want(h::rd16(m, 0xB00006), h::rd16(m, pulse[0] + 2),
     "26bee index 7 still lands on offset 2");
vectors += 1;

// 63 is the last index: it publishes, then the byte wraps to 0.
stage(m, 1);
h::poke8(m, 0x400018 + 112, 63);
h::plant(m, 0x401280, 0x26BEE, "26bee wrap", 30, []);
want(m.read(0, 0x400018 + 112), 0, "26bee wraps at 63");
vectors += 1;

// 62 advances to 63 and does not wrap.
stage(m, 1);
h::poke8(m, 0x400018 + 112, 62);
h::plant(m, 0x401280, 0x26BEE, "26bee nowrap", 30, []);
want(m.read(0, 0x400018 + 112), 63, "26bee 62 goes to 63");
vectors += 1;

// Two players: the second record is 226 bytes on.
stage(m, 2);
h::poke8(m, 0x400018 + 112, 4);
h::poke8(m, 0x400018 + 226 + 112, 8);
h::plant(m, 0x401280, 0x26BEE, "26bee two", 30, []);
want(m.read(0, 0x400018 + 112), 5, "26bee player 0 advances");
want(m.read(0, 0x400018 + 226 + 112), 9, "26bee player 1 advances");
vectors += 2;

// A COUNT OF ZERO RUNS NO ITERATIONS, which is a real case and not a
// formality: $26BFA is a `bra` to the test at the BOTTOM, so the walk
// is test-first. A port written as a do-while would publish one word
// and step one cursor here, with a count that says there are no
// players to step.
stage(m, 0);
h::poke8(m, 0x400018 + 112, 4);
h::plant(m, 0x401280, 0x26BEE, "26bee none", 30, []);
want(m.read(0, 0x400018 + 112), 4, "26bee a zero count steps nothing");
want(h::rd16(m, 0xB00006), 0, "26bee a zero count publishes nothing");
vectors += 2;

// ---------------- $26C78 ----------------

stage(m, 1);
h::poke8(m, 0x400018 + 113, 0xFF);
h::plant(m, 0x401280, 0x26C78, "26c78 ff", 30, []);
want(m.read(0, 0x400018 + 113), 0xFF, "26c78 FF leaves the index");
want(h::rd16(m, 0xB00016), 0, "26c78 FF publishes nothing");
vectors += 2;

// $26C78 has NO +216 gate: the same staging that suppressed $26BEE
// must not suppress this one. This is the vector that separates the
// twins.
stage(m, 1);
h::poke8(m, 0x400018 + 113, 4);
h::poke8(m, 0x400018 + 216, 1);
h::plant(m, 0x401280, 0x26C78, "26c78 ungated", 30, []);
want(m.read(0, 0x400018 + 113), 5, "26c78 ignores the +216 gate");
vectors += 1;

// Flag clear: table $20B74, cell $B00016, offset (idx >> 1) * 2.
// Index 4 lands on offset 4 here where $26BEE lands on 2.
stage(m, 1);
h::poke8(m, 0x400018 + 113, 4);
h::plant(m, 0x401280, 0x26C78, "26c78 low", 30, []);
want(h::rd16(m, 0xB00016), h::rd16(m, pulse[2] + 4),
     "26c78 publishes sis_pulsetab2 at offset 4 for index 4");
want(m.read(0, 0x400018 + 113), 5, "26c78 advances the index");
vectors += 2;

// Flag set: table $20B94, cell $B0001E.
stage(m, 1);
h::poke8(m, 0x400018 + 113, 4);
h::poke8(m, 0x400018 + 25, 1);
h::plant(m, 0x401280, 0x26C78, "26c78 high", 30, []);
want(h::rd16(m, 0xB0001E), h::rd16(m, pulse[3] + 4),
     "26c78 flag picks sis_pulsetab3 and B0001E");
vectors += 1;

// The shift is by 1, so 4 and 5 share an offset but 4 and 6 do not.
stage(m, 1);
h::poke8(m, 0x400018 + 113, 5);
h::plant(m, 0x401280, 0x26C78, "26c78 shift5", 30, []);
want(h::rd16(m, 0xB00016), h::rd16(m, pulse[2] + 4),
     "26c78 index 5 shares offset 4");
vectors += 1;

stage(m, 1);
h::poke8(m, 0x400018 + 113, 6);
h::plant(m, 0x401280, 0x26C78, "26c78 shift6", 30, []);
want(h::rd16(m, 0xB00016), h::rd16(m, pulse[2] + 6),
     "26c78 index 6 moves to offset 6");
vectors += 1;

// 31 is the last index here, not 63.
stage(m, 1);
h::poke8(m, 0x400018 + 113, 31);
h::plant(m, 0x401280, 0x26C78, "26c78 wrap", 30, []);
want(m.read(0, 0x400018 + 113), 0, "26c78 wraps at 31");
vectors += 1;

stage(m, 1);
h::poke8(m, 0x400018 + 113, 30);
h::plant(m, 0x401280, 0x26C78, "26c78 nowrap", 30, []);
want(m.read(0, 0x400018 + 113), 31, "26c78 30 goes to 31");
vectors += 1;

// A 63 here is PAST this routine's bound, so it wraps where $26BEE
// would have kept it.
stage(m, 1);
h::poke8(m, 0x400018 + 113, 63);
h::plant(m, 0x401280, 0x26C78, "26c78 past", 30, []);
want(m.read(0, 0x400018 + 113), 0, "26c78 wraps an index of 63 too");
vectors += 1;

// Index $80 is negative once sign-extended: it reads BELOW the table
// and the "ble" wrap test never fires, so it advances to $81.
stage(m, 1);
h::poke8(m, 0x400018 + 113, 0x80);
h::plant(m, 0x401280, 0x26C78, "26c78 signed", 30, []);
// The published word is NOT compared here any more; see the header.
// Our port reads sis_pulsetab2 at -64, which is not $20B74 - 128.
want(m.read(0, 0x400018 + 113), 0x81,
     "26c78 a negative index never wraps");
vectors += 1;

// And a zero count runs no iterations here either, for the same
// reason: $26C84 is a `bra` to the test at the bottom.
stage(m, 0);
h::poke8(m, 0x400018 + 113, 4);
h::plant(m, 0x401280, 0x26C78, "26c78 none", 30, []);
want(m.read(0, 0x400018 + 113), 4, "26c78 a zero count steps nothing");
want(h::rd16(m, 0xB00016), 0, "26c78 a zero count publishes nothing");
vectors += 2;

// TWO PLAYERS, AND THE SECOND BY THE OTHER ARM. The $26BEE half walks
// two records but both with +$19 clear, so nothing there shows the
// walk carrying the per-record choice rather than making it once.
// Here slot 1 has the flag set, so one call must publish to BOTH
// $B00016 and $B0001E out of different tables.
stage(m, 2);
h::poke8(m, 0x400018 + 113, 4);
h::poke8(m, 0x400018 + 226 + 113, 6);
h::poke8(m, 0x400018 + 226 + 25, 1);
h::plant(m, 0x401280, 0x26C78, "26c78 two arms", 30, []);
want(h::rd16(m, 0xB00016), h::rd16(m, pulse[2] + 4),
     "26c78 slot 0 took the clear arm");
want(h::rd16(m, 0xB0001E), h::rd16(m, pulse[3] + 6),
     "26c78 slot 1 took the set arm in the same call");
want(m.read(0, 0x400018 + 113), 5, "26c78 slot 0 advanced");
want(m.read(0, 0x400018 + 226 + 113), 7, "26c78 slot 1 advanced");
vectors += 4;

print("diff_26bee ok: " + vectors + " vectors");
