/* The score: $28608, which adds to it and asks for it to be drawn.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_SCORE_H
#define SISYPHUS_SCORE_H

#include <stdint.h>

struct sis_player_rec;

/* $28608. The slot to credit and the amount, which Atari's callers
 * push as a long. Five call sites, every one a bare `jsr`. */
void sis_score_add(struct sis_player_rec *rec, int32_t delta);

#endif /* SISYPHUS_SCORE_H */
