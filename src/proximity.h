/* $17CB8: is any other live record near a point?
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_PROXIMITY_H
#define SISYPHUS_PROXIMITY_H

#include <stdint.h>

struct sis_player_rec;

/* FOUR LONGS, AND TWO OF THEM ARE READ AS WORDS. $17CBC takes the record
 * pointer whole from $20(SP), but $17CC0 and $17CC4 are `move.w` off
 * $26(SP) and $2A(SP), the LOW halves of the next two longs, and $17D86
 * reads the radius the same way. So the arguments are longs here and the
 * routine narrows three of them, as $25BAE does with its sub-op.
 *
 * THE ANSWER SAYS WHICH ARRAY, not how near: 1 for a player slot, 2 for
 * a marble, 4 for a type 4 actor, 0 for nothing within the radius. WHICH
 * RECORD is left in sis_prox_idx, and that cell is the only way to learn
 * it - the memmap's note on it reads the three writes and no read in the
 * cartridge as a witness the caller is meant to look at.
 *
 * `self` IS SKIPPED BY POINTER, not by index: $17CDA is `cmpa.l D4,A1`
 * against the record address, so a caller passing a record from another
 * array skips nothing. Only the first sweep tests it. */
/* THE OCTAGONAL DISTANCE, SHARED BECAUSE THE ROM COMPUTES IT TWICE. Both
 * $17D4A and $26400 reach it the same way: `lsl.w #4` on each absolute
 * axis, `cmp.w`/`bls` to pick the larger, then `lsr.l #3` and `mulu.w #3`
 * on the smaller and `add.l` the larger. Sixteen times the longer axis
 * plus six times the shorter, which is a straight-edged octagon and not
 * a circle, and which is why a marble can be inside the radius diagonally
 * at a distance a circle would exclude.
 *
 * IT TAKES THE AXES ALREADY ABSOLUTE. Both callers negate for themselves,
 * and $17CB8 needs its absolute values before the metric anyway: its
 * window test sits between the two.
 *
 * The arithmetic is 16-bit, which is what caps the answer: each axis is
 * shifted left four in a WORD, so an axis past $FFF wraps rather than
 * growing, exactly as the ROM does.
 *
 * INLINE BECAUSE THE ROM INLINES IT. Neither call site is a `jsr`: both
 * $17CB8 and $2637A compute it in registers where they stand, so a
 * function to call would be a call the ROM does not make and a cost the
 * cycle gate would charge us for. It also lets tests/test_setup.c reach
 * the real arithmetic without linking proximity.c, which would bring the
 * scan it stubs. */
static inline uint32_t sis_prox_metric(uint16_t adx, uint16_t ady)
{
    uint16_t a = (uint16_t)(adx << 4);
    uint16_t b = (uint16_t)(ady << 4);
    uint32_t big;
    uint32_t small;

    /* THE ARM PICKS THE OPERANDS AND THE SUM IS WRITTEN ONCE. Spelling it
     * as two returns instead let GCC shift in 16 bits and then widen with
     * `andi.l #$FFFF`, six bytes the ROM does not spend: $26418 widens
     * FIRST, with `moveq #0` and a word move, and then shifts the long.
     * Assigning to a uint32_t here is how that order is asked for. */
    if (a > b) {
        big = a;
        small = b;
    } else {
        big = b;
        small = a;
    }

    return big + (small >> 3) * 3u;
}

int32_t sis_prox(const struct sis_player_rec *self, int32_t x, int32_t y,
                 int32_t radius);

#endif /* SISYPHUS_PROXIMITY_H */
