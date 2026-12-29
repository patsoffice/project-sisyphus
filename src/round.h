/* $10504: the round driver.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ONE ROUTINE AND NOT FIVE. old-ports/round.c split this into
 * sis_round_prep, sis_round_continue, sis_round_tail and sis_round_text,
 * each taking a context struct that carried the ROM addresses the split
 * had made unreachable. The ROM is one function with one stack frame and
 * no arguments, which is what this is.
 */
#ifndef SISYPHUS_ROUND_H
#define SISYPHUS_ROUND_H

#include "bios.h"

/* $10504. No arguments and no answer: the level word, the slot count and
 * the player records are all cells.
 *
 * IT SPANS SEVERAL SECONDS OF WALL CLOCK, which is unlike anything else
 * in this tree and is the first thing to know about calling it. Five
 * sis_frame_wait calls, a scroll-in loop of up to 68 more, two bonus
 * countdowns paced by sis_frame_hold and a continue offer that waits on
 * a fifteen-second clock all run INSIDE it. The three call sites are
 * each the last thing their state does before play resumes.
 *
 * WHAT IT DOES, in order: clear the round's twenty-odd cells and the
 * draw queue; seed the level's links on level 2 and scroll the course in
 * from one side or the other; bring the display and the slots up; put
 * the per-player labels and scores on screen; pay the level bonus out at
 * five seconds a step while the banner is up; offer the losing player a
 * continue and take the credits if the offer is accepted; then reset
 * every live slot's mode and velocity, restart its clock and arm the
 * level's own cues.
 *
 * THE BONUS PAYOUT AND THE CONTINUE OFFER ARE BOTH GATED ON TWO
 * PLAYERS, so a single-player game runs the two ends and neither
 * middle. */
void sis_round_start(void);

/* The blit witness, exported for src/boot.c's reason: on the cartridge
 * $2572 does the work and nothing reads the record back, so without it a
 * host vector has no way to say a registration was asked for at all.
 * ONE RECORD AND NOT A RING, because the host test supplies
 * bios_stage_blit itself and logs the sequence there; this keeps the
 * count, which is the part a cartridge build can still carry. */
#ifndef __m68k__ /* host witness only: see bios.h */
extern struct bios_blit sis_round_blits;
#endif

#endif /* SISYPHUS_ROUND_H */
