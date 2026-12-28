/* $1706C: the slope push, which the ground under a marble adds to its
 * velocity.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_TILT_H
#define SISYPHUS_TILT_H

struct sis_player_rec;

/* $1706C. One record, no answer: up to eight slope deltas folded into
 * the two velocity longs at +$00 and +$04. tilt.c carries the reading
 * of the eight gates and of why all four table entries are read before
 * any gate is tested. */
void sis_tilt_apply(struct sis_player_rec *rec);

#endif /* SISYPHUS_TILT_H */
