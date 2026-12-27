/* $144E4: the band the course scroll has just crossed, announced.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE BECAUSE ITS SUBJECT IS THE CROSSING, not any of the five
 * things it tells. It calls into marbles, actors, drives, minis and the
 * palette, so putting it with any one of them would make that file a
 * bucket; region.c is the neighboring subject and is the MARBLE's
 * region, driven per player, not the course's.
 */
#ifndef SIS_SCROLL_H
#define SIS_SCROLL_H

#include <stdint.h>

/* Announce a scroll from one position to another. Both are positions in
 * the level's own units, read as WORDS: the band index each falls in is
 * what the arms below compare, and two positions sixteen units apart
 * can share one. */
void sis_scroll_cross(int32_t from, int32_t to);

#endif /* SIS_SCROLL_H */
