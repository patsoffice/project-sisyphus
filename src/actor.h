/* The type $04 actors: $14966, the chase, and $1493C, the walk over
 * all four of them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_ACTOR_H
#define SISYPHUS_ACTOR_H

struct sis_actor_rec;

/* $14966. One record, no answer: one frame of one actor. It paces the
 * animation sequence, steers toward the record it chases, and publishes
 * the result. actor.c has the detail, and diff_14966.rhai asked the
 * board for the arithmetic. */
void sis_actor_tick(struct sis_actor_rec *rec);

/* $1493C. No arguments, no answer: the tick over all four records, in
 * index order. The ROM's one call site is the per-frame dispatch. */
void sis_actor_tick_all(void);

/* $15148. The state machine the tick above runs from three places:
 * seven modes, each with its own arm, and a mode outside 0 to 6 doing
 * nothing. One record, no answer. */
void sis_actor_state(struct sis_actor_rec *rec);

#endif /* SISYPHUS_ACTOR_H */
