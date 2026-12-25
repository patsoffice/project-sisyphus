/* The animation script stepper: $25FC2.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_ANIM_H
#define SISYPHUS_ANIM_H

struct sis_player_rec;

/* $25FC2. One record, no answer: one tick of its animation. It steps the
 * script when the frame's hold is up and dispatches on the mode when the
 * script ends. anim.c has the detail. */
void sis_anim_step(struct sis_player_rec *rec);

#endif /* SISYPHUS_ANIM_H */
