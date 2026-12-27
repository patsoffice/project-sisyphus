/* The playfield tile layer: $12174, the clear.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ONE ROUTINE SO FAR, and the file exists for the layer rather than for
 * it. display_mob.c holds the motion objects and display_list.c the
 * list that feeds them; the 64 by 64 tile plane at $A00000 had nothing
 * of its own until this.
 */
#ifndef SISYPHUS_DISPLAY_TILES_H
#define SISYPHUS_DISPLAY_TILES_H

/* $12174. No arguments and no answer: zero all $800 longs of the
 * playfield. Three call sites, all of them level or attract entry, and
 * $121A6's clear of color RAM is its twin down to the instruction. */
void sis_tiles_clear(void);

#endif /* SISYPHUS_DISPLAY_TILES_H */
