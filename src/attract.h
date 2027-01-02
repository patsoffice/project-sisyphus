/* The attract screens' drifting marbles: $18CD2, which spawns them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_ATTRACT_H
#define SISYPHUS_ATTRACT_H

#include <stddef.h>
#include <stdint.h>

#include "membus.h"
#include "memmap.h"  /* SIS_PALETTE_ADDR, where $26CFA paints */
#include "mobrec.h"
#include "recmap.h"  /* sis_driverec, whose storage this shares */
#include "romabi.h"
#include "romdata.h" /* sis_scenepal, the colors it paints with */

/* WHAT THESE ARE, since the name went through two wrong ones before
 * somebody looked at the screen: the marbles that drift across the
 * attract mode's text screens and bounce off the edges. $18DCA is what
 * bounces them. They are not creatures and not playfield objects, and
 * "bouncing background objects", which this file was called first, was
 * a description of the arithmetic rather than of anything on screen.
 *
 * THREE CALLERS AND ONLY ONE OF THEM IS ATTRACT, which corrects what
 * this comment said when the file was renamed:
 *
 *   - $115B8, in the attract state machine's STATE 2, asks for 3 with
 *     a kind of $FE. That state resets the positions, calls $11FF8 and
 *     $17044 and sets a 300 frame timer. It is NOT the credits screen,
 *     which is state 3 at $11604 and spawns nothing.
 *   - $11B60, in $11B18, asks for 6 with the player's own index as the
 *     kind. That routine is the HIGH SCORE ENTRY: it takes the rank
 *     from $4686, prints "#N NAME" and reads three initials off the
 *     trackball. A player who places sees these marbles.
 *   - $18AA2, in $18A88, asks for 28 and a fresh scene, on the
 *     "CONGRATULATIONS! YOU HAVE COMPLETED THE ULTIMATE RACE!" screen
 *     whose text is at $2308E.
 *
 * So the name follows the state machine the first caller sits in, and
 * two of the three screens are reached only by playing well.
 *
 * ONE MARBLE, TEN BYTES. $18CD2 writes five words on a stride
 * of ten ($18DB0's `moveq #$A`) and $18DCA, which advances them, reads
 * the same five back.
 *
 * THE FOUR 16.4 FIELDS ARE WHY THE SPAWN MULTIPLIES BY SIXTEEN: $18D0E
 * and $18D1C both finish with `asl.l #4`, which puts a whole-numbered
 * random into the whole part and leaves the fraction zero. The two
 * velocities are NOT shifted, so they are fractions of a cell per
 * frame, which is what makes the objects drift rather than jump. */
struct sis_attract_marble {
    int16_t x SIS_BE;       /* +$0, 16.4 */
    int16_t y SIS_BE;       /* +$2, 16.4 */
    int16_t dx SIS_BE;      /* +$4, 16.4 */
    int16_t dy SIS_BE;      /* +$6, 16.4 */
    /* +$8. THE KIND, ALREADY SHIFTED. $18D92 reads the word back and
     * writes it again left by 11, so what is stored is not the kind
     * but the kind in the top bits of a word: bit 11 upward is where
     * the display expects a palette select to sit. */
    int16_t kind SIS_BE;
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_attract_marble) == 10);
SIS_LAYOUT_ASSERT(offsetof(struct sis_attract_marble, kind) == 8);

/* THE SAME BYTES AS THE DRIVE RECORDS, WHICH IS ATARI'S DOING AND NOT
 * A MISTAKE HERE. $18CF0 points at $400A9C, and so do the 25 records on
 * a $56 stride and the terrain grid on a stride of $B0: the region is
 * reused between scenes, and $1A452 and $1A5E4 were read off the ROM to
 * confirm the third view. Reaching it through sis_driverec's storage
 * rather than through the address keeps the sharing visible at the one
 * place it matters.
 *
 * EIGHT FIT IN THE FIRST DRIVE RECORD and the ninth crosses into the
 * second, so no record here is bounded by a record there.
 *
 * AND THE ARRAY HAS NO LENGTH OF ITS OWN. A count derived from the
 * region, sizeof sis_driverec over ten, stood here and was deleted: 214
 * is a number this port would have invented. The ROM bounds the walk by
 * sis_attract_count, which $18CD2 writes and $18DCA reads, and the region
 * does not even divide by the stride. */
/* $18DCA. Advances every drifting marble by its velocity, turning it
 * at the window's edges and leaving a turning marble where it was. */
void sis_attract_advance(void);

static inline struct sis_attract_marble *sis_attract_all(void)
{
    return (struct sis_attract_marble *)(void *)sis_driverec;
}

/* $18CD2. Two longs, each read as its low byte: how many to spawn, and
 * what kind each is. A kind of $FF asks for a fresh scene and a random
 * kind per object; any other negative asks for a random one of two. */
void sis_attract_spawn(int32_t count, int32_t kind);

/* WHERE $26CFA PAINTS, as three facts from its instructions rather
 * than three numbers in the C: $26CFE's `movea.l #$00B00202` is the
 * first color, $26D3C's `moveq #$16` plus the ten bytes written is the
 * stride, and $26D2E and $26D32 are the two fixed words. */
/* IN COLORS, because sis_palette is an array of them: $26D28's first
 * color is word $101 and $26D3C's `moveq #$16` plus the ten bytes
 * written is $10 words. */
#define SIS_SCENEPAL_AT 0x101u
#define SIS_SCENEPAL_STRIDE 0x10u
#define SIS_SCENEPAL_FIXED0 0xAFFFu
#define SIS_SCENEPAL_FIXED1 0xCFC0u

/* THE EIGHT BANKS HAVE TO FIT THE COLOR RAM, which is the one check
 * available on an address this file spells out: the last word written
 * is at $202 + 7 * $20 + 8, and SIS_PALETTE_LEN is the hardware's. */
SIS_CT_ASSERT(SIS_SCENEPAL_AT + (SIS_SCENEPAL_BANKS - 1) * SIS_SCENEPAL_STRIDE
                  + 2 + SIS_SCENEPAL_WORDS
              <= SIS_PALETTE_LEN / 2);

/* $26CFA. No arguments and no answer: it reaches the color RAM and the
 * table by address, and the random by call. */
void sis_attract_palettes(void);

/* $117B2, in three pieces because the routine never returns. The entry
 * patch reaches sis_main_loop, which runs the prologue once and then
 * the body forever; the other two are callable on their own so that a
 * fixture can enter either. No arguments and no answer. One call site,
 * in $1101E's own caller chain at $10044. */
void sis_main_boot(void);
void sis_main_frame(void);
void sis_main_loop(void);

#endif /* SISYPHUS_ATTRACT_H */
