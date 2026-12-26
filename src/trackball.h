/* The trackball: $1AC18.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_TRACKBALL_H
#define SISYPHUS_TRACKBALL_H

#include <stdint.h>

/* $1AC18. SAMPLE BOTH TRACKBALLS and leave each axis's delta in the
 * player record. Called from $28788, the VBLANK chain, so once a frame.
 *
 * TWO PLAYERS, AND THE COUNT IS FIXED. $1ACD2 compares against a
 * literal 2, not the slot count at $400396, so both balls are read
 * whatever the game is doing and a one-player game still samples the
 * second port. That is the one thing about this routine a reader would
 * guess wrongly. */
void sis_trackball_sample(void);

#ifndef __m68k__
/* THE PORTS, ON A HOST. $F20000 is board I/O and SIS_AT would index
 * fifteen megabytes into the fixture image, so the host answers from
 * these four bytes instead - indexed the way the ROM addresses them,
 * player*4 plus 1 or 3, with the even two left as the board leaves
 * them. sis_ball_reads counts the loads, which is how a test shows the
 * routine reads each port exactly once a call. */
extern uint8_t sis_ball_in[8];
extern unsigned sis_ball_reads;
#endif

#endif /* SISYPHUS_TRACKBALL_H */
