/* The speed limit on a rolling record, and the odometer that scores it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_SPEED_H
#define SISYPHUS_SPEED_H

#include <stdint.h>

#include "romabi.h"

struct sis_player_rec;

/* $261BC. Clamp a record's velocity pair to `cap`, and for a player slot
 * add the distance it just covered to the score accumulator. */
void sis_speed_limit(struct sis_player_rec *rec, uint32_t cap);

/* $26196. Pick the cap from the record's mode and apply it: mode 0 gets
 * the lower of the two literal limits, every other mode the higher. */
void sis_speed_step(struct sis_player_rec *rec);

/* One waypoint of the attract chase script, which sis_chasecur points
 * at. The map names the four bytes; what this adds is that all four are
 * SIGNED, which $1816E, $18184, $1819C and $181DA each read with an
 * `ext.w` or a `blt`. */
struct sis_chase_step {
    int8_t tile_x;  /* +$0  a zero here ends the script */
    int8_t tile_y;  /* +$1 */
    int8_t speed;   /* +$2  scaled up by 256 before it is used */
    int8_t sound;   /* +$3  an index, or negative for no sound */
};

SIS_LAYOUT_ASSERT(sizeof(struct sis_chase_step) == 4);

/* Steer one marble along that script, which is what drives attract.
 * Reaching a waypoint asks for its sound and advances the cursor; the
 * last one sets sis_chasetimer. Ends in sis_speed_step. */
void sis_roll_chase(struct sis_player_rec *rec);

/* Advance one marble's velocity for this frame: the attract chaser, the
 * trackball, or the pull that takes over when neither is steering it.
 * Ends in sis_speed_step unless the marble is in a state that returns
 * before anything happens at all. */
void sis_roll_accel(struct sis_player_rec *rec);

/* $182BA. One record long, and the only call site is $15984 in
 * $158F6's tail, which passes a marble record. */
struct sis_marble_rec;
/* $15DB6: has the marble reached its path stop, and dispatch on the
 * mode the match may have rewritten. See src/speed.c for why the mode
 * is read twice. */
void sis_path_arrive(struct sis_marble_rec *rec);

void sis_roll_steer(struct sis_marble_rec *rec);

/* $15E24. The marble and a flag, of which only the low byte is read:
 * $15E2C takes it as a byte from the long $15DB6 pushes. */
void sis_chase_mode(struct sis_marble_rec *rec, int32_t force);

/* $160AE: step a marble's waypoint cursor to the link at `idx`. See
 * speed.c for why a negative link byte steps forward. */
/* $1605C. Dispatches on the record's mode: $20 steps the path at
 * index zero, $22 steps it at the waypoint $15C46 picks, and every
 * other value returns. */
/* $180BE. Publishes the harder-working slot's ball_dy and ball_dx
 * into sis_effortpair, keeping slot 0 on a tie. */
void sis_effort_pick(void);

/* $15C46. Answers which of the marble's current node's four exits
 * lies closest to the record it steers toward, by the ROM's
 * octagonal score and not a distance. */
int32_t sis_waypick(const struct sis_marble_rec *rec);

void sis_mode_dispatch(struct sis_marble_rec *rec);

void sis_path_step(struct sis_marble_rec *rec, int16_t idx);

/* $15D10. Picks the nearest node of the record's path list and parks its
 * address in the record's cursor at +$6E. Reached from sis_path_arrive
 * when a mode of $23 found no match, and from Atari's $160D4. */
void sis_nearest(struct sis_marble_rec *rec);

/* $160D4. Sets the record's mode to $23, re-picks its path node through
 * sis_nearest, and stamps the steering speed at $70000. Reached from
 * $1BC88, $158F6 and sis_chase_mode, five call sites in all. */
void sis_retarget(struct sis_marble_rec *rec);

#endif /* SISYPHUS_SPEED_H */
