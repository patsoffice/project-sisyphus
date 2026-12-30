/* initials.h - $11B18, the high score initials entry.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE because it is the only interactive screen in the port:
 * everything else draws and returns, and this one runs a loop that
 * reads the trackball until the player is done or the clock runs out.
 * src/score.c owns the high score TABLE and this owns getting into it.
 */
#ifndef SIS_INITIALS_H
#define SIS_INITIALS_H

#include <stdint.h>

struct sis_player_rec;

/* Answers 1 when the player placed and entered a name, 0 when the score
 * did not place at all - which is the whole of what the caller branches
 * on. */
int32_t sis_initials_enter(struct sis_player_rec *rec);

#endif /* SIS_INITIALS_H */
