/* The type $0F records, level 5's birds: $19A40, which spawns them,
 * and $19E42, which projects one.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_BIRDS_H
#define SISYPHUS_BIRDS_H

/* $19A40. No arguments, no answer. Two passes over five candidate
 * tiles, placing at most one record a pass, with a crowding rule per
 * tile column that the pass number relaxes. birds.c has the detail. */
void sis_bird_spawn(void);

struct sis_bird_rec;

/* $19E42. One bird record: it publishes the record's axes, writes the
 * projected screen pair those give, and then either runs the sight
 * walk over the three triples or clears them. birds.c has the detail. */
void sis_bird_project(struct sis_bird_rec *rec);

/* $19BAA. No arguments and no answer: it walks all ten records out of
 * the map and reads the level word, the spawn gate and the frame
 * counter out of cells, which is why its one call site is a bare
 * `jsr`. */
void sis_bird_tick(void);

struct sis_player_rec;

/* $19D94. Has a bird caught the marble? Level 4 only, and the position
 * it tests is the PUBLISHED pair rather than the player record's. */
void sis_bird_catch(struct sis_player_rec *rec);

#endif /* SISYPHUS_BIRDS_H */
