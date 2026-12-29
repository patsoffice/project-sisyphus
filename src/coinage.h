/* The attract mode's coinage line: $28232, which draws it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_COINAGE_H
#define SISYPHUS_COINAGE_H

#include "bios.h"

/* WHAT IS ON SCREEN, since the routine reads as four blits and a
 * divide until you see it: the price of a game, at the bottom of every
 * attract page. "FREE PLAY" or "1 COIN PER PLAY" on one row with a rule
 * of underscores above it, and below that a bonus line with a count in
 * twelfths rendered as a whole number and a fraction glyph.
 *
 * THE FRACTIONS ARE WHY THE COUNT IS IN TWELFTHS. $28232 divides
 * sis_snd_timer by 12 and renders the remainder as "1/4", "1/3", "1/2",
 * "2/3" or "3/4" for 3, 4, 6, 8 and 9, which are the twelfths those
 * fractions land on exactly. Every other remainder prints three spaces,
 * so a twelve-based count buys five fractions and no rounding.
 *
 * sis_coinmode's cell carries the settings and the tables; both halves
 * of each line are a pair of descriptors a row apart, the rule above
 * the text, and the rule is dropped on the attract page that dims. */
void sis_coin_line(void);

/* The blit requests the line stages, for a host vector to count. The
 * ROM asks the word blitter four or five times a frame through one
 * `movea.l #$142,A2`, which this records in call order. */
#ifndef __m68k__ /* host witness only: see bios.h */
extern struct bios_blit sis_coin_blit;
#endif

#endif /* SISYPHUS_COINAGE_H */
