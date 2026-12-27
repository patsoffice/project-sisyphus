/* The speed limit on a rolling record, and the odometer that scores it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_SPEED_H
#define SISYPHUS_SPEED_H

#include <stdint.h>

struct sis_player_rec;

/* $261BC. Clamp a record's velocity pair to `cap`, and for a player slot
 * add the distance it just covered to the score accumulator. */
void sis_speed_limit(struct sis_player_rec *rec, uint32_t cap);

/* $26196. Pick the cap from the record's mode and apply it: mode 0 gets
 * the lower of the two literal limits, every other mode the higher. */
void sis_speed_step(struct sis_player_rec *rec);

/* Advance one marble's velocity for this frame: the attract chaser, the
 * trackball, or the pull that takes over when neither is steering it.
 * Ends in sis_speed_step unless the marble is in a state that returns
 * before anything happens at all. */
void sis_roll_accel(struct sis_player_rec *rec);

#endif /* SISYPHUS_SPEED_H */
