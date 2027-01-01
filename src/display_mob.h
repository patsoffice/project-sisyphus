/* The motion object list: $18E6C, which adds one to it, and $18F46,
 * which takes one away.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * MOTION OBJECTS ARE ONE OF THE THREE THINGS THE HARDWARE DISPLAYS,
 * alongside the tilemaps and the alpha maps, which is why this file is
 * display_mob and not display: a name covering all three would claim
 * this list governs all three. The System 1 motion object RAM is at
 * $A02000, eight banks of $200, and tools/memmap.py carries it as
 * sis_mobram. THIS SAID $A03000 UNTIL THE BOARD'S REGION TABLE WAS
 * READ; that address is ALPHA RAM, the character layer, and the error
 * came from docs/decomp-inventory.md. The cartridge DOES write this
 * region: $26E14 seeds four cursors into a bank and $1A8D2 appends
 * through them. What else lives here is the game's own side of that
 * layer, the records in sis_olist and the order in sis_dlist.
 *
 * NOT `spawn`, WHICH IS WHAT THIS WAS CALLED FIRST. That name came from
 * old-ports and was never re-verified, and it is wrong twice: the
 * routine reads no level data, so it is not the level's spawn table
 * (sis_spawn_dir in level.h), and the list carries the PLAYER, so it is
 * not a list of things spawned against the player. Attract's one call
 * queues type 1 index 0, and type 1 is sis_slots.
 */
#ifndef SISYPHUS_DISPLAY_MOB_H
#define SISYPHUS_DISPLAY_MOB_H

#include <stddef.h>
#include <stdint.h>

#include "memmap.h"  /* SIS_MOBRAM_LEN, which the bank struct is checked against */
#include "membus.h"  /* sis_ptr, for the emitter's frame address */
#include "romabi.h"

/* ONE MOTION OBJECT, 14 bytes, and the stride is what names it. The
 * map carried this cell as `uint8_t sis_olist[434]`, which is 31 times
 * 14 with the 31 and the 14 both invisible; $18EEE adds a literal $E to
 * walk it and $18EE6 bounds it at base + $1B2, and $1B2 over $E is the
 * 31. board_olist in old-ports said "31 records, stride 14" from the
 * same two numbers.
 *
 * SAID TWICE, BY DIFFERENT INSTRUCTIONS. $18E6C also stages one of
 * these on its stack: `link.w A6,#-$E` reserves fourteen bytes, fills
 * the first two, and hands the base to $1B12A to fill the rest. So the
 * size has two independent witnesses, the array's stride and the
 * frame's size, and getting it wrong is not a cosmetic matter: a
 * two-byte local there let $1B12A write through the return address.
 *
 * THE OTHER TWELVE ARE A BOX, and $1A80A is what proves it. They were
 * reserved here until that routine was read, because $18E6C never
 * touches them: it writes the first two bytes and hands the rest to
 * $1B12A to fill. $1A80A then reads SIX WORDS out of them, at +$2, +$4,
 * +$6, +$8, +$A and +$C, and PAIRS THEM: every one of its comparisons
 * puts +$2 against +$8, +$4 against +$A and +$6 against +$C, in the
 * form `one->lo < other->hi`. That is the standard overlap test on
 * three axes, which only reads as a test if the first three are the low
 * corner and the second three the high one.
 *
 * SIGNED, because every read is `move.w` followed by `ext.l`.
 *
 * THE AXES ARE NOT NAMED, on purpose. Three pairs is all the evidence
 * reaches; which of them is x, y or z would have to come from whatever
 * $1B12A writes, and calling them x, y and z here on the strength of a
 * guess is how `ghost` and `foe` got into 470 places. $1A80A's tiebreak
 * order is 1, then 0, then 2, which is itself unexplained. */
struct sis_mob {
    uint8_t kind;        /* +$00  the type tag; ZERO MEANS FREE */
    uint8_t index;       /* +$01  which record of that type */
    int16_t lo[3];       /* +$02, +$04, +$06  the low corner */
    int16_t hi[3];       /* +$08, +$0A, +$0C  the high corner */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_mob) == 0xE);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mob, index) == 0x01);
/* BOTH CORNERS, because the pairing is the fact $1A80A rests on: a
 * corner that slipped by one word would still sum the same and would
 * still compile, and every comparison would then read lo against the
 * wrong hi. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_mob, lo) == 0x02);
SIS_LAYOUT_ASSERT(offsetof(struct sis_mob, hi) == 0x08);

/* TWO ARGUMENTS, both longs, which is Atari's: $18E74 and $18E78 read
 * (0xB,A6) and (0xF,A6), the LOW BYTES of the longs at +8 and +$C. The
 * type comes first. */
void sis_mob_add(int32_t type, int32_t index);

/* $18F46, the same two longs read the same way: the list's REMOVE. It
 * frees the object carrying that (type, index) pair and closes the gap
 * its list entry leaves. A pair that is not in the list is no error and
 * changes nothing. */
void sis_mob_remove(int32_t type, int32_t index);

/* $1A80A: does `cand` sort before `existing`?
 *
 * TWO ARGUMENTS AND THE ORDER IS THE ROM'S. $1A80E and $1A812 read
 * ($14,SP) into A1 and ($18,SP) into A0, past the 16 bytes `movem.l`
 * saved, so arg1 is A1 and arg2 is A0. $18EAC pushes the staged record
 * first and the list entry second, and the last push is the first
 * argument, so arg1 is the entry ALREADY IN THE LIST and arg2 is the
 * one being placed.
 *
 * THE ANSWER IS A LONG, 0 or 1: $1A8C8 and $1A8CA widen a byte through
 * `ext.w` and `ext.l`, and $18EC8 tests the long. */
int32_t sis_mob_precedes(const struct sis_mob *existing,
                         const struct sis_mob *cand);

/* $1A7A8: one gapped exchange pass over the display list.
 *
 * ONE ARGUMENT, A LONG READ AS A BYTE, like $18E6C's two: $1A7AE takes
 * ($17,SP), the low byte of the first long past the sixteen `movem.l`
 * saved and the return address. The three callers at $26FA4, $26FAE and
 * $26FB8 push `pea (1).w`, `pea (2).w` and `pea (3).w`.
 *
 * RETURNS NOTHING. $1A804 restores and returns with D0 holding whatever
 * the last comparison left there, which no caller reads. */
void sis_mob_sortpass(int32_t gap);

/* $1B12A: fill an entry's box from the record its kind and index name.
 *
 * ONE ARGUMENT AND NO ANSWER. $1B132 takes ($8,A6) as the entry, and
 * $1B5A0 returns with whatever the last arm left in D0, which no caller
 * reads. The entry is written in place. */
void sis_mob_box(struct sis_mob *e);

/* $28CA6. No arguments and no answer: it frees all 31 object slots, puts
 * the terminator in the first 31 of the display list's 32 bytes, drives
 * the display twice and asks for a latch. */
void sis_mob_reset(void);

/* $1A8D2. EMIT ONE SPRITE GROUP into the four motion-object streams,
 * appending through sis_mobcur and numbering from sis_mobseq.
 *
 * `frame` is the descriptor's ADDRESS, not a pointer, because $26F3E
 * reaches it by a double dereference - `movea.l ($5A,A5),A0` then
 * `move.l (A0),-(SP)` at $27614 - and a frame of -1 is a legal
 * argument meaning "nothing", which a typed pointer would have to
 * carry as a cast anyway.
 *
 * dx, dy and attr arrive as longs and are used as words: $1A8DA,
 * $1A8DE and $1A8E2 read the low half of each. */
/* ONE MOTION-OBJECT BANK, $200, and the hardware's own shape. The board
 * selects a bank with bits 3 to 5 of the $860000 word and then reads
 * four 64-word streams out of it at +0, +$40, +$80 and +$C0 WORDS, which
 * is these four arrays in this order. Eight of these fill sis_mobram.
 *
 * THE $200 IS WHY $26E14 ADDS $200. That routine turns bit 3 of the page
 * word into an offset with `(w & 8) << 6` and adds it to four bases
 * $80 apart, which is this struct indexed by that bit; the emitter then
 * walks the four streams forward a word per sprite part. Writing the
 * bases as four literals is how the layout stayed invisible. */
struct sis_mobbank {
    uint16_t y[64];    /* +$000, position and the flip in bit 15 */
    uint16_t attr[64]; /* +$080 */
    uint16_t x[64];    /* +$100 */
    uint16_t seq[64];  /* +$180, the self-reference terminator */
};

/* The struct against THE MAP ROW, which is the pair that can disagree:
 * eight banks are the whole region, so narrowing a stream or moving
 * sis_mobram's length fails this. The per-field offsets are deliberately
 * not asserted - they restate the array sizes three lines up and no edit
 * breaks one without breaking this. */
SIS_CT_ASSERT(8 * sizeof(struct sis_mobbank) == SIS_MOBRAM_LEN);

/* $26D8A. Advances sis_yscroll_live by half of sis_scroll_step,
 * publishes it to the scroll register, and shifts the live
 * bank's sprite y fields by the same amount. */
void sis_yscroll_pub(void);

void sis_mob_emit(const struct sis_frame *frame, int32_t dx, int32_t dy, int32_t attr);

/* $26E14: flip the staged page word, point the four write cursors at the
 * bank it names, and replay the LIVE bank's list into it with every y
 * shifted by `shift` times 32. Stops at the first entry whose sequence
 * word equals its own index, or after 60. */
void sis_mob_pageflip(int32_t shift);

#endif /* SISYPHUS_DISPLAY_MOB_H */
