/* $12F44: the drive records' start and stop, and $12FD0, the tick
 * that walks them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_DRIVE_H
#define SISYPHUS_DRIVE_H

#include <stdint.h>

/* For the SIS_SPAWN*_COUNT bounds below. */
#include "memmap.h"
#include "mobrec.h"
/* struct sis_script_entry and sis_script_levels: the spawn list. */
#include "scriptdata.h"
#include "romabi.h"

/* THE SPAWN LIST'S ENTRY IS struct sis_script_entry, in scriptdata.h,
 * and the six lists are sis_script_levels: tools/scriptgen.py has
 * generated both from $1DEC0 and $1DF26 all along. A second six-byte
 * record and a second set of six arrays lived here for one commit,
 * byte-identical to those and carrying raw script addresses where
 * scriptgen carries pointers into the decoded stream. */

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

/* $12DAE. IS THIS SPAWN RECORD ALREADY LIVE? One long argument, the
 * record, and the answer is 1 or 0 in D0. Its one call site is $12E22
 * inside $12DFA, which skips a record this says yes to. */
int32_t sis_drive_holds(const struct sis_script_entry *spawn);

/* $12DFA. THE SCROLL CROSSED A BAND: plant what has come into range and
 * retire what has gone out of it. Two longs read as their low BYTES,
 * the position before the move and the position after, in units of 16
 * pixels off the camera's +$10.
 *
 * Its one call site is $14572 inside $144E4, which is still Atari's and
 * which computes both bytes as `(pos - cam->+$10) >> 4` and returns
 * early when they are equal, so this is never entered with from == to. */
void sis_drive_scroll(int32_t from, int32_t to);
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

/* $12FD0. No arguments and no answer: the level 2 plant scan, the
 * record pass, and $13068 over all 25 drive records. Two call sites. */
/* $13068. One drive record's frame: the mode dispatch, flavor 3's
 * three cursor counters, and the projection at the tail. ONE LONG, the
 * record, at (0x20,SP) past the seven longs $13068 saves. */
void sis_drive_step(struct sis_drive_rec *rec);

/* $132E0: step the frame cursor, answering 1 when the sequence just
 * ran out. See src/drive.c for the one path that answers 1. */
int32_t sis_drive_advance(struct sis_drive_rec *rec);

void sis_drive_tick(void);

#endif /* SISYPHUS_DRIVE_H */
