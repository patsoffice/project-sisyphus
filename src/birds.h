/* The type $0F records, level 5's birds: $19A40, which spawns them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_BIRDS_H
#define SISYPHUS_BIRDS_H

/* $19A40. No arguments, no answer. Two passes over five candidate
 * tiles, placing at most one record a pass, with a crowding rule per
 * tile column that the pass number relaxes. birds.c has the detail. */
void sis_bird_spawn(void);

#endif /* SISYPHUS_BIRDS_H */
