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

/* $285B0. The slot and the award number, which the ROM pushes as a
 * long and reads as a byte. Eight call sites, every one a bare
 * `jsr`. */
void sis_award(struct sis_player_rec *rec, int32_t award);

#endif /* SISYPHUS_SCORE_H */
