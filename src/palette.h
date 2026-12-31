/* The palette: $26B66 pushes a set number, $26D4E cycles sets into the
 * queue, $26B88 drains it into color RAM, and $26BEE writes a per-slot
 * color pulse straight there.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ONE CELL, TWO ROUTINES. sis_dispq at $400408 is a cursor LONG and the
 * four bytes above it; the push writes at the cursor and advances, and
 * the drain walks back down to the floor and writes the palette set each
 * byte names. build/memmap.h carries the cell and its note.
 */
#ifndef SISYPHUS_PALETTE_H
#define SISYPHUS_PALETTE_H

#include <stdint.h>

/* $26B66. PUSH ONE PALETTE SET NUMBER onto the queue. The argument is a
 * word in the ROM and only its low byte is stored. */
void sis_palette_push(int16_t set);

/* $121A6. No arguments and no answer: zero all $200 longs of color RAM.
 * Five call sites, all of them level or attract entry. */
void sis_palette_clear(void);

/* $26D4E. STEP THE PALETTE CYCLE, which is a prescaler and a phase: six
 * calls out of every seven do nothing, and the seventh advances the
 * phase through the six sets 12 to 17 and pushes it. A negative
 * prescaler switches the whole thing off. */
void sis_palette_cycle(void);

/* $26B88. DRAIN THE QUEUE, applying one record per queued set number:
 * each record names a word count, a stretch of the destination table,
 * and the words to scatter through it. A zero cursor returns at once,
 * which is the lock the push takes. */
void sis_palette_drain(void);

/* $26BEE. STEP EVERY SLOT'S MARBLE COLOR PULSE, one word per slot per
 * call, written into the palette directly rather than queued. A cursor
 * of $FF is off, and a set +$D8 suppresses the slot while a score
 * award animates. */
void sis_pulse_slow_step(void);

/* $26C78. THE SECOND PULSE: the same walk over the same slots, reading
 * the +$71 cursor instead of +$70, at twice the rate, into palette
 * words 11 and 15. IT HAS NO +$D8 GATE, which is the one asymmetry
 * between the two and the reason they are two functions. */
void sis_pulse_fast_step(void);

/* $26B10: Atari's 32-word table into the base of color RAM. Runs just
 * after sis_palette_clear, which is what makes the copy observable. */
void sis_paltab_load(void);

/* $1A41E. Scatter 192 fixed words into the palette through a table of
 * 192 destination pointers, then run sis_paltab_load. The palette step
 * of sis_round_open's setup sequence. */
void sis_palette_scatter(void);

/* $1FC10 and $20534, carried by tools/romdata.py. Six slices of $C3
 * color words, one per level, and the $C3 color RAM addresses they go
 * to - shared by all six levels. The destinations are a scatter and not
 * a range, which is why they are a table: emit_lvlpal() has the shape.
 *
 * A PLAIN uint32_t AND NOT membus.h's sis_ptr, for the reason
 * romdata.h gives about sis_actor_spawn's path: a generated array needs
 * no bus type, and the value goes straight to at_put16. */
extern const uint16_t sis_lvlslice[6][195];
extern const uint32_t sis_lvltab[195];

/* $24514 and $24694, the same pair of shapes for $1A41E: $C0 color
 * words and the $C0 addresses in sis_palette they scatter to. The two
 * abut in Atari's image, which is how their lengths check each other,
 * and emit_palscatter() carries the rest of the evidence. */
extern const uint16_t sis_palscatter_src[192];
extern const uint32_t sis_palscatter_dst[192];

/* $1FBD0, the 32 words $26B10 copies into the base of sis_palette.
 * Nothing about them is checked by the generator and emit_paltab()
 * says why; diff_26b10 is what gates them. */
extern const uint16_t sis_paltab[32];

/* $20840, the 67 color RAM addresses $26B88's records write through.
 * A record's byte 1 picks where its own list starts in here, so the
 * lists are runs of this one table. */
extern const uint32_t sis_dsttab[67];

/* $26B88's patch records, the run just below the table below.
 *
 * COUNT AND SLOT ARE SIGNED BECAUSE THE ROM SIGN-EXTENDS BOTH. $26BC0
 * extends the slot to a long before shifting it, and $26BCA compares
 * the count with `bge`, so a count with bit 7 set copies nothing and a
 * negative slot points before sis_dsttab. No record in the data
 * reaches either, and nothing clamps them, so they are spelled the
 * ROM's way rather than the way the live values would allow.
 *
 * THE WORDS ARE A POINTER AND NOT A TAIL. In the cartridge they follow
 * the two bytes, and a record's length is two plus twice the count,
 * which is what tools/romdata.py walks to prove the count byte is a
 * count. C89 cannot initialize a trailing array, so each record's
 * words are their own static array and this points at it. */
struct sis_palpatch {
    int8_t count;          /* +$00 words to write */
    int8_t slot;           /* +$01 first destination in sis_dsttab */
    const uint16_t *word;  /* +$02 in the cartridge, count of them */
};

/* $20AE4, the 20 records $26B88 dispatches to on the byte it pops.
 * The records are the run just below the table and ENTRIES REPEAT,
 * so it is a dispatch table with a default. Its length rests on the
 * same two-ends-meeting evidence as sis_dsttab's. */
extern const struct sis_palpatch *const sis_rectab[20];

/* $26B2A. One argument, the level, read as a word. Copies that level's
 * $C3 color words through sis_lvltab's scatter table and then calls
 * sis_paltab_load for the base block. */
void sis_lvlpal_load(int16_t level);

#endif /* SISYPHUS_PALETTE_H */
