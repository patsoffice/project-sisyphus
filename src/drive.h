/* $12F44: the drive records' start and stop.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_DRIVE_H
#define SISYPHUS_DRIVE_H

#include <stdint.h>

#include "mobrec.h"

/* $12F44. THREE ARGUMENTS and two sub-ops.
 *
 * `op` is a long of which only the low byte is read, sign-extended: 0
 * starts the record, 1 stops it, and everything else, negative or above
 * 1, returns without touching anything.
 *
 * `arg` is read by sub-op 0 alone, and stored whole at +$3A. $12DFA
 * takes it either from the spawn entry's own long or from one of four in
 * a randomly chosen bank, so the two sub-ops do not share a parameter so
 * much as take turns with the stack slot.
 *
 * WHY THIS IS NOT A PAIR OF FUNCTIONS. The two sub-ops share nothing but
 * the record and the dispatch, so splitting them would read better than
 * the ROM does; the 6 call sites pass a literal 0 or 1 and a compiler
 * would inline either half. The arity is Atari's, though, and a shim has
 * to match it, so the split would have to be undone at the boundary. */
void sis_drive_op(struct sis_drive_rec *rec, int32_t op, int32_t arg);
/* $12D46. ARM THE FIRST FREE DRIVE RECORD with a script, and do nothing
 * at all when none is free. Two calls and a sentinel test: $12D6E finds
 * the record, and unless it answers -1 the record is handed to
 * sis_drive_op's sub-op 0 with the caller's long.
 *
 * THE ANSWER IS DEAD. The ROM leaves $12D6E's residue in D0 on the hit
 * path and -1 on a miss, and its only caller at $13012 reads neither,
 * so this is void and the differential pins memory only. */
void sis_drive_plant(int32_t script);

/* $13334. WHERE A DRIVE RECORD LANDS ON SCREEN: the world position
 * becomes the packed isometric pair at +$4E, the column being y less x
 * and the row the height less their average.
 *
 * IT ALSO PUBLISHES sis_pub_x AND sis_pub_y, which the ROM reads back
 * for its own arithmetic, and registers the record in the single-frame
 * draw pair when draw_as says so. A draw_as of 1 returns there; only a 2
 * registers AND projects.
 *
 * Flavor 6 hands its progress count to $1D06A at the tail and flavor 3
 * turns its frame cursor into a $26B66 cue through sis_projcue. */
void sis_drive_project(struct sis_drive_rec *rec);

#endif /* SISYPHUS_DRIVE_H */
