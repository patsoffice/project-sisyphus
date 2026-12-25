/* $13A98: the bounded random, and the LFSR behind it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_RNG_H
#define SISYPHUS_RNG_H

#include <stdint.h>

/* $13A98. One long, the EXCLUSIVE bound, and a word answer below it.
 *
 * A bound of 0 answers the raw seed, which is the only way to see all
 * sixteen bits; anything else gets the seed masked to the bound's bit
 * width and then reduced by subtraction. rng.c has the shift and why
 * the comparison is signed. */
int16_t sis_rand(int32_t bound);

#endif /* SISYPHUS_RNG_H */
