/* Sisyphus interpolated table lookup.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Table lookup with linear interpolation on the low 10 bits, used
 * for the marble normalization. The table is big-endian shorts.
 */
#ifndef SISYPHUS_INTERP_H
#define SISYPHUS_INTERP_H

#include <stdint.h>

uint16_t sis_table_lookup(uint16_t x, const uint8_t *table);

#endif
