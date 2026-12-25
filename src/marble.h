/* The two type $02 marble records: $15A12, the spawn on a region move.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_MARBLE_H
#define SISYPHUS_MARBLE_H

#include <stdint.h>

/* $15A12. The region moved from and the region moved to, each a long
 * read as a byte. It spawns the marbles the move brings into play and
 * tells the live ones that their own bound was crossed. marble.c has
 * the detail. */
void sis_marble_spawn(int32_t from, int32_t to);

#endif /* SISYPHUS_MARBLE_H */
