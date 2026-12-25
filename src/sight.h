/* The sight builder and the gate in front of it: $264AA in sight.c and
 * $1281C in shadow.c.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_SIGHT_H
#define SISYPHUS_SIGHT_H

#include <stdint.h>

#include "mobrec.h"  /* sis_mob_head and sis_actor_rec, both arguments */

struct sis_player_rec;
struct sis_mob_head;

/* ONE ARGUMENT, which is Atari's: $1281C reads the record off its frame
 * at $4(SP) and pushes nothing before doing so. The old port took three,
 * the extra two being a `primary` selector and a table pointer, and the
 * ROM passes neither. */
void sis_gate(struct sis_player_rec *rec);

/* $264AA, THE SIGHT BUILDER. It walks up to five columns across the
 * marble's path and appends, for each one it can report, a three-word
 * triple saying what is there: a shape, the column, and a height. What
 * it finds comes from two sources in order, the level's per-column
 * terrain list and then the column's row bitmap, and only the player
 * modes consult the first.
 *
 * TWO ARGUMENTS. $264B2 takes the record off $8(A6) and the mode off
 * $E(A6), and nothing else is pushed. For modes above 2 the cursor comes
 * from `lea ($26,A1),A0` with A1 never set by this routine, which reads
 * like a third argument in a register and is not one: $19E42, the only
 * caller that passes such a mode, does `move.l A1,-(SP)` immediately
 * before the jsr, so A1 and the pushed record are the same pointer. Mode
 * 2 overwrites A1 itself and modes 0 and 1 never read it.
 *
 * THE RECORD IS A DIFFERENT TYPE PER MODE, which is why the parameter is
 * the prefix all of them share and each arm casts:
 *   modes 0,1  sis_player_rec, from $1281C, which passes a slot and a
 *              boolean that is therefore only ever 0 or 1
 *   mode 2     sis_actor_rec, from $150D0, whose caller $1493C walks the
 *              four Marble Munchers at $401302 on a $60 stride
 *   mode 3     sis_bird_rec, from $19E42, whose caller $19A40 loads
 *              $4019F8, the ten type-$0F records
 *
 * THE MODE IS A WORD read off a pushed long, so int32_t at the boundary
 * and int16_t here; $264CC and the rest compare it as a word. */
void sis_sight(struct sis_mob_head *rec, int16_t mode);

/* $150D0. One argument, the actor record. It projects the actor to a
 * screen position, publishes its two axes to sis_pub_x and sis_pub_y,
 * and calls the builder with mode 2. */
void sis_actor_sight(struct sis_actor_rec *rec);

#endif /* SISYPHUS_SIGHT_H */
