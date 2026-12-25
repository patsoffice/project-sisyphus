/* The acid pools: $175C8, the overlap test against them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_ACID_H
#define SISYPHUS_ACID_H

#include <stdint.h>

struct sis_player_rec;

/* $175C8. One argument, the marble's record. The answer is a long the
 * caller tests with `tst.l`, so only zero against nonzero matters to
 * it, and acid.c has the note on what nonzero is made of. */
int32_t sis_acid_touch(struct sis_player_rec *rec);

#endif /* SISYPHUS_ACID_H */
