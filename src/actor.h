/* The type $04 actor tick: $14966, the chase.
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

#endif /* SISYPHUS_ACTOR_H */
