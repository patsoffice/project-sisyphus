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
int32_t sis_prox(const struct sis_player_rec *self, int32_t x, int32_t y,
                 int32_t radius);

#endif /* SISYPHUS_PROXIMITY_H */
