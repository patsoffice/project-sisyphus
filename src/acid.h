/* The acid pools: $175C8, the overlap test against them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_ACID_H
#define SISYPHUS_ACID_H

#include <stdint.h>

struct sis_player_rec;
struct sis_acid_rec;

/* $175C8. One argument, the marble's record. The answer is a long the
 * caller tests with `tst.l`, so only zero against nonzero matters to
 * it, and acid.c has the note on what nonzero is made of. */
int32_t sis_acid_touch(struct sis_player_rec *rec);

/* $176D2. Step the marble one tile toward the center of the pool whose
 * index sis_acid_touch left in its cls. State 9's own callee. */
void sis_acid_pull(struct sis_player_rec *rec);

/* $1D1EC. Advances one pool's cursor along its chain when the pool has
 * reached the node under it, then steps either way. */
void sis_acid_walk(struct sis_acid_rec *rec);

/* $1D242. Picks the pool's one-axis step toward the node under its
 * cursor, stamps the matching animation, and sets the tick limit. */
void sis_acid_move(struct sis_acid_rec *rec);

/* $1730C. Answers 1 when a live acid pool already holds the path the
 * given spawn entry names, and 0 otherwise. */
struct sis_spawn_entry;

int32_t sis_acidheld(const struct sis_spawn_entry *ent);

/* $17346. Spawns the acid pools a band crossing has scrolled into and
 * retires the ones it has scrolled out of, given the band the scroll
 * was in and the one it is in now. */
void sis_acid_cross(int32_t from, int32_t to);

/* $172C2. Answers the address of the LAST acid record whose status
 * is zero, or -1 when every one of the seven is live. */
int32_t sis_acidfree(void);

/* $1725A. Ticks one pool's animation: advances the cursor when the
 * counter reaches the limit, and on the terminator reloads it and folds
 * the velocity pair into the position. */
void sis_acid_step(struct sis_acid_rec *rec);

/* $17230. No arguments and no answer: the seven records handed to
 * sis_acid_step in order, which is all a frame's acid work is. */
void sis_acid_step_all(void);

#endif /* SISYPHUS_ACID_H */
