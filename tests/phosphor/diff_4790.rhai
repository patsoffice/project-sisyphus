// diff_4790.rhai - board differential for BIOS $4790, the operator
// audit fold the cartridge reaches through the $19C trampoline.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_4790.rhai \
//     --machine marblemadness <roms>
//
// WHAT THIS PINS, AND WHAT IT DELIBERATELY DOES NOT.
//
// $4790 is STAGED by the port, not modelled: src/bios.h records the
// request and the board's own BIOS performs it. So this script is
// not a model spec. It exists to prove the two things the staging
// decision rests on, and to pin the argument layout for whoever
// wires the two call sites:
//
//   1. the seven longs the caller pushes land at fp+$08 through
//      fp+$20 and carry the roles claimed in src/bios.h, and
//   2. nothing $4790 writes is a cell the cartridge reads back.
//
// The effect assertions below serve (1) - each one is chosen to
// separate one argument from the others - and make (2) non-vacuous
// by showing the BIOS side does move. src/bios.h's bios_stage_audit
// reproduces none of this arithmetic.
//
// THE TWO CALL SITES, which differ and both matter:
//
//   $11476 (in $11452, the setup machine) pushes SEVEN zero longs
//     and pops $1C. Vector 1 below is that call, and it is inert:
//     an all-zero request changes nothing at all.
//   $11272 (in $1101E, the master machine) pushes the live values -
//     ($4000D4), D2, ($4001B6), D3, and the sign-extended bytes
//     ($400654), ($400656), ($400658) - in that push order, so they
//     arrive at fp+$08, +$0C, +$10, +$14, +$18, +$1C, +$20.
//
// An earlier reading of only the prologue had this as four pushed
// longs with three arguments. It is seven and seven.
//
// WHAT $4790 DOES, from the disassembly ($4790-$4C28):
//
// The shape is driven by the cartridge config byte at $1006F, which
// is $E3 on Marble and is read three ways, each sign-extending the
// byte first:
//
//   rows    = cfg & 7            = 3
//   divisor = $7974[(cfg>>3)&3] * 60 = 10 * 60 = 600 seconds
//   offset  = (cfg>>5) & 7       = 7
//
// $7974 holds {10, 15, 20, 30} minutes. The $E3 case exercises an
// ASR on a sign-extended negative byte in all three, which is why
// the numbers above are spelled out rather than derived here.
//
// It calls $43D6 (modelled as bios_account) with new flags of 0,
// takes the long it answers - $401F86 - and folds the two play-time
// accumulators at $401F86 and $401F8A into a histogram at
// ($401FFC)+$50, one $14-byte row per player:
//
//   bucket = clamp(acc / divisor - offset, 0, $11)   [unsigned]
//   row    = the player argument, clamped to rows-1
//   block[row*$14 + bucket]++   and $FF on a wrap, which also
//     arms a pass that halves every byte in every row
//   block[row*$14 + $12 .. +$13] is a big-endian high-water mark,
//     raised to ((value + $80) >> 8) when that exceeds it
//
// Then it bumps BIOS audit counters through $40D8 (read) and $4442
// (write): counter count+2, where count is how many of the two
// accumulators were non-zero, so counter 3 for one and counter 4
// for both; counter 5 per whole hour ($E10 seconds) drained from
// $401F92, counter 6 likewise from $401F8E; and counters 7, 8 and
// 9 by the three tally arguments.
// $5236 marks pages dirty in the mask at $401F5E.
//
// WHY STAGING IS SOUND, which is the real claim here. The counter
// descriptor table at $795A puts the counters $4790 writes at ctl
// offsets 3, 4, 6, 7, $0E, $0F and $10, plus a low byte each at
// ctl+$14+n. The only counters the cartridge reads back are $B and
// $C, the credit state (docs/decomp-inventory.md), and those live
// at ctl+$0A through ctl+$0D. The two sets are disjoint - $4442's
// counter-6 path writes ctl+9, one byte short of them. Vector 6
// holds a write-watch on all four credit bytes across the richest
// vector and asserts no hit, so this is checked rather than argued.
//
// ONE-SIDED FACTS. The high-water store is the one place the
// decompiler misleads: it renders the stored high byte as
// (value >> $10), but $48E6-$492E shows the long is reduced to a
// word by (value + $80) >> 8 FIRST and that word's own high byte is
// what lands, so a value of $1234 stores $00/$12 and not $00/$00.
// Only the disassembly shows this; vector 2 pins it.

import "mach" as h;

// The scratch BIOS control block. ctl is the long at $401FFC that
// every $40D8/$4442 access chases, so placing it here puts the
// whole audit surface in work RAM a fixture may write.
const CTL = 0x401FFC;
const BLK = 0x401E00;
const BASE = 0x401E50; // BLK + $50, the histogram
const DIRTY = 0x401F5E;
const ACC1 = 0x401F86;
const ACC2 = 0x401F8A;
const ACC3 = 0x401F8E;
const TOTAL = 0x401F92;

let vectors = 0;

fn want(got, exp, what) {
    if got != exp {
        throw what + ": got " + got + " want " + exp;
    }
}

// One byte of the histogram, by offset within the block.
fn blk(m, off) {
    m.read(0, 0x401E50 + off)
}

// One audit counter's low byte, which is where a counter that still
// fits in eight bits keeps its whole value: $4442 writes the low
// byte to ctl+$14+n before comparing the rest against what $40D8
// read, so a 0 -> 1 bump touches ctl+$14+n and nothing else.
fn ctr(m, n) {
    m.read(0, 0x401E00 + 0x14 + n)
}

// Clear the whole control block and stage the cells $4790 and
// $43D6 read. ticks and stamp are equal so $43D6's delta is zero
// and the seeded accumulators pass through untouched; flags of 0
// means it adds that zero nowhere in particular.
//
// $A0 bytes covers ctl+0 through the end of three $14-byte rows at
// ctl+$50, which is every cell any vector here reads.
fn stage(m, acc1, acc2, acc3, total) {
    h::budget(m, 1);
    for j in 0..0xA0 {
        h::poke8(m, 0x401E00 + j, 0);
    }
    h::poke32(m, 0x401FFC, 0x401E00);
    h::poke32(m, 0x401FF8, 0x1000);
    h::poke32(m, 0x401F82, 0x1000);
    h::poke8(m, 0x401F81, 0);
    h::poke32(m, 0x401F86, acc1);
    h::poke32(m, 0x401F8A, acc2);
    h::poke32(m, 0x401F8E, acc3);
    h::poke32(m, 0x401F92, total);
    h::poke32(m, 0x401F5E, 0);
    h::arm_trap(m);
}

// Every row of the histogram is still zero.
fn want_quiet_block(m, tag) {
    for j in 0..0x3C {
        if m.read(0, 0x401E50 + j) != 0 {
            throw tag + ": histogram byte " + j + " moved";
        }
    }
}

// The four credit bytes the cartridge reads back through $40D8($B)
// and ($C). Nothing $4790 does may touch these.
fn want_credit_quiet(m, tag) {
    for j in 0x0A..0x0E {
        if m.read(0, 0x401E00 + j) != 0 {
            throw tag + ": credit byte ctl+" + j + " moved";
        }
    }
}

// ---------------- 1: the setup-machine call ----------------

// $11476's call verbatim: seven zero longs, and on an idle board
// both accumulators are zero too. Nothing may happen.
stage(m, 0, 0, 0, 0);
h::plant(m, 0x401280, 0x4790, "4790 inert", 30, [0, 0, 0, 0, 0, 0, 0]);
want_quiet_block(m, "4790 inert");
want_credit_quiet(m, "4790 inert");
want(h::rd32(m, DIRTY), 0, "4790 an all-zero request marks no page dirty");
want(h::rd32(m, TOTAL), 0, "4790 an all-zero request leaves the total");
want(ctr(m, 3), 0, "4790 an all-zero request bumps no fold counter");
want(ctr(m, 5), 0, "4790 an all-zero request bumps no hour counter");
vectors += 6;

// ---------------- 2: player one ----------------

// 6000 seconds at a divisor of 600 is bucket 10, less the offset of
// 7 is 3. Row 0, because the second argument is 0. $1234 as the
// value raises the row's high-water to ($1234 + $80) >> 8 = $12.
stage(m, 6000, 0, 0, 0);
h::plant(m, 0x401280, 0x4790, "4790 p1", 30,
         [0x1234, 0, 0, 0, 0, 0, 0]);
want(blk(m, 3), 1, "4790 folds player one into row 0 bucket 3");
want(blk(m, 0x12), 0x00, "4790 high-water high byte");
want(blk(m, 0x13), 0x12, "4790 high-water low byte is the shifted word");
want(h::rd32(m, ACC1), 0, "4790 clears the accumulator it folded");
want(ctr(m, 3), 1, "4790 one fold bumps counter count+2 = 3");
want(ctr(m, 5), 1, "4790 drains one whole hour into counter 5");
want(h::rd32(m, TOTAL), 2400, "4790 keeps the remainder of the hour");
// $5236(6) and $5236(7) subtract 2, giving bits 4 and 5; $4442's
// own $5236 call passes the byte at ctl+9, which is 0, giving bit 0.
want(h::rd32(m, DIRTY), 0x31, "4790 marks pages 4, 5 and 0 dirty");
want_credit_quiet(m, "4790 p1");
vectors += 8;

// ---------------- 3: player two ----------------

// The second accumulator at $401F8A, with the value at fp+$10 and
// the row at fp+$14. Row 1 puts the bucket at 1*$14 + 3 = $17 and
// the high-water pair at $26/$27.
stage(m, 0, 6000, 0, 0);
h::plant(m, 0x401280, 0x4790, "4790 p2", 30,
         [0, 0, 0x1234, 1, 0, 0, 0]);
want(blk(m, 0x17), 1, "4790 folds player two into row 1 bucket 3");
want(blk(m, 0x26), 0x00, "4790 row 1 high-water high byte");
want(blk(m, 0x27), 0x12, "4790 row 1 high-water low byte");
want(blk(m, 3), 0, "4790 leaves row 0 alone for a player-two fold");
want(h::rd32(m, ACC2), 0, "4790 clears the second accumulator");
want(ctr(m, 3), 1, "4790 one non-zero accumulator is still one fold");
want_credit_quiet(m, "4790 p2");
vectors += 6;

// ---------------- 4: the row clamp ----------------

// A row argument at or above rows ($1006F & 7 = 3) clamps to
// rows - 1, so 5 lands in row 2 rather than off the end of the
// block. $49C4 compares the LONG at fp+$14 and writes the clamped
// value back there, then $49D6 indexes with its low word.
stage(m, 0, 6000, 0, 0);
h::plant(m, 0x401280, 0x4790, "4790 clamp", 30,
         [0, 0, 0, 5, 0, 0, 0]);
want(blk(m, 0x2B), 1, "4790 clamps a row of 5 into row 2");
want(blk(m, 0x17), 0, "4790 the clamp does not also touch row 1");
want_credit_quiet(m, "4790 clamp");
vectors += 2;

// ---------------- 5: the three tallies ----------------

// With both accumulators zero no fold happens, so this isolates
// the last three arguments: fp+$18, +$1C and +$20 add into audit
// counters 7, 8 and 9 respectively. Distinct values prove the
// order rather than just the reach.
stage(m, 0, 0, 0, 0);
h::plant(m, 0x401280, 0x4790, "4790 tally", 30,
         [0, 0, 0, 0, 1, 2, 3]);
want(ctr(m, 7), 1, "4790 fp+$18 adds into counter 7");
want(ctr(m, 8), 2, "4790 fp+$1C adds into counter 8");
want(ctr(m, 9), 3, "4790 fp+$20 adds into counter 9");
want(ctr(m, 3), 0, "4790 tallies alone are not a fold");
want_quiet_block(m, "4790 tally");
want_credit_quiet(m, "4790 tally");
vectors += 6;

// A zero tally is skipped rather than added, so a counter standing
// at a value is left exactly there.
stage(m, 0, 0, 0, 0);
h::poke8(m, 0x401E00 + 0x14 + 8, 0x40);
h::plant(m, 0x401280, 0x4790, "4790 tally zero", 30,
         [0, 0, 0, 0, 0, 0, 0]);
want(ctr(m, 8), 0x40, "4790 a zero tally leaves its counter alone");
vectors += 1;

// ---------------- 6: the staging justification ----------------

// The richest vector, under a write-watch on all four credit bytes
// and on the three cartridge cells $1101E reads to build the
// arguments. No hit is the claim that lets the port witness this
// call instead of performing it.
stage(m, 6000, 7200, 0, 0);
m.watch(0x401E00 + 0x0A, "write");
m.watch(0x401E00 + 0x0B, "write");
m.watch(0x401E00 + 0x0C, "write");
m.watch(0x401E00 + 0x0D, "write");
m.watch(0x400654, "write");
m.watch(0x400656, "write");
m.watch(0x400658, "write");
h::plant(m, 0x401280, 0x4790, "4790 watched", 30,
         [0x1234, 0, 0x5678, 1, 1, 1, 1]);
let hits = m.hits();
if hits.len() != 0 {
    throw "4790 wrote a cell the cartridge reads: " + hits.len() +
          " hit(s), first at " + hits[0].addr + " from pc " +
          hits[0].pc;
}
// Non-vacuous: the BIOS side of the same call did move. 7200
// seconds is bucket 12, less the offset of 7 is 5, so player two
// lands at 1*$14 + 5 = $19 rather than beside player one.
want(blk(m, 3), 1, "4790 watched vector still folded player one");
want(blk(m, 0x19), 1, "4790 watched vector still folded player two");
want(blk(m, 0x26), 0x00, "4790 row 1 high-water from fp+$10 high byte");
want(blk(m, 0x27), 0x56, "4790 row 1 high-water from fp+$10 low byte");
// Both accumulators non-zero makes count 2, so the fold counter is
// 4 and counter 3 is left alone.
want(ctr(m, 4), 1, "4790 two folds bump counter count+2 = 4");
want(ctr(m, 3), 0, "4790 two folds leave the one-fold counter alone");
// 6000 + 7200 is 13200 seconds, three whole hours and 2400 over.
want(ctr(m, 5), 3, "4790 drains three whole hours into counter 5");
want(h::rd32(m, TOTAL), 2400, "4790 keeps the remainder past the hours");
vectors += 9;

print("diff_4790 ok: " + vectors + " vectors");
