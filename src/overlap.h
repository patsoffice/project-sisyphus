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

#endif
