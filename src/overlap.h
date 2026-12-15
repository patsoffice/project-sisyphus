/* Sisyphus extent overlap test.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Returns 1 unless box a is strictly before box b, comparing the
 * six shorts [x0, y0, z0, x1, y1, z1] the extent writer produces.
 */
#ifndef SISYPHUS_OVERLAP_H
#define SISYPHUS_OVERLAP_H

#include <stdint.h>

int sis_overlap(const int16_t a[6], const int16_t b[6]);

/* Box order: report 0 when record a's box is strictly before
 * record b's and 1 otherwise. Both arguments are RECORD bases
 * with the box at +2, matching $1A80A and sis_extents. The z
 * gate is one-sided by construction in the ROM
 * (FUN_0001a80a). */
int sis_boxover(uint32_t a, uint32_t b);

#endif
