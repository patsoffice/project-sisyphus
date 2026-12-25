/* The two type $02 marble records: $15A12, the spawn on a region move,
 * and $1599A, the free record it asks for.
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

/* $1599A. No arguments. The address of a marble record not in play, or
 * $FFFFFFFF when both are: an address rather than a pointer because the
 * ROM's own answer for neither is -1, and $15A42 compares against it. */
uint32_t sis_marble_free(void);

#endif /* SISYPHUS_MARBLE_H */
