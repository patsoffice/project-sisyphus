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

#include <stdint.h>

#include "level.h"   /* struct sis_strip_rec, the painter's argument */

/* $12174. No arguments and no answer: zero all $800 longs of the
 * playfield. Three call sites, all of them level or attract entry, and
 * $121A6's clear of color RAM is its twin down to the instruction. */
void sis_tiles_clear(void);

/* $12186. Clears cells 3 through 38 of all 64 tile rows, leaving 56
 * of every 128 bytes alone. */
void sis_tiles_clear_cols(void);

/* $17044. Stamps the title logo's six rows of twenty tile codes into
 * the playfield at $A00116, for the HIGH ROLLERS screen. */
void sis_title_stamp(void);

/* $28D02. Stash four words of each of sixteen seam rows aside and stamp
 * the row index in their place, or put the stash back: non-zero saves,
 * zero restores. Held open by sis_service_poll for as long as the
 * service switch is. */
void sis_seam_stash(int32_t save);

/* $1A9CC. Two longs, a playfield row address and a cell-buffer address,
 * and no answer: pack 44 values into 54 bytes as 10-bit fields, six
 * rounds with the last cut short. display_tiles.c has the seams. */
void sis_paint_row(uint32_t dst, uint32_t src);

/* $1A444. No arguments: build the whole level's terrain into the
 * playfield, a band of 24 rows at a time, and leave the record block
 * zeroed behind it. */
void sis_terrain_build(void);

/* $1AD54. PAINT ONE STRIP of the height field into the group block and
 * then ask sis_bank_select for the bank the next one reads from.
 *
 * rec:      the 8-byte strip record, from the level header's +$1C
 * diag0:    subtracted from `row + col` to give the screen diagonal
 * rowbase:  the column is subtracted from THIS to give the screen row
 * diags:    the diagonal bound, exclusive
 * visible:  its LOW WORD only. Zero paints nothing and still asks for
 *           the bank, which is the whole of what a strip whose bit in
 *           the band's mask word is clear does.
 *
 * The four after `rec` are longs because Atari's are: each is read as
 * the low word of a pushed long, at (0xe,A6) through (0x1a,A6). */
void sis_strip_paint(const struct sis_strip_rec *rec, int32_t diag0,
                     int32_t rowbase, int32_t diags, int32_t visible);

#endif /* SISYPHUS_DISPLAY_TILES_H */
