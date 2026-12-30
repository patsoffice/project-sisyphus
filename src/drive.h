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
#include "romabi.h"

/* THE PER-LEVEL SPAWN LIST'S RECORD, six bytes of cartridge ROM. The
 * list for a level is reached through the six-long directory at
 * $1DEC0, walked with `addq.l #6,A2` at $12EE0 and ended by a $FF in
 * its first byte, which $12E18 tests before anything else.
 *
 * THE FIRST TWO BYTES ARE A BAND, compared against the scroll's old and
 * new position with `cmp.b` and copied into the drive record's +$52 and
 * +$54 when the spawn happens, which is where the retire sweep reads
 * them back. SIGNED, because $12E3E is a `blt` and $12E46 a `ble`.
 *
 * THE LONG AT +$2 IS A SCRIPT, AND A NULL MEANS SOMETHING. $12E4E tests
 * it and a zero takes the arm that picks four scripts out of the table
 * at $1DED8 instead of planting this one, so the field is not a
 * pointer-or-nothing but a pointer-or-"roll for it". */
struct sis_spawn_rec {
    int8_t band_lo;        /* +$0 */
    int8_t band_hi;        /* +$1 */
    sis_ptr script SIS_BE; /* +$2 */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_spawn_rec) == 6);
SIS_CT_ASSERT(offsetof(struct sis_spawn_rec, script) == 2);

/* THE SIX LISTS AND THE DIRECTORY THAT NAMES THEM, declared here rather
 * than in memmap.h: C cannot declare an array of an incomplete element
 * type, so the map emits a note pointing at this header instead. The
 * bounds are still the map's own counts.
 *
 * A BAND IS A POSITION ALONG THE COURSE, a row of the scrolling height
 * field: $12DFA is handed the scroll position before and after a move,
 * plants the record whose row the course has just come into, and
 * retires it at the other end. So these are the levels' spawn points,
 * and sis_respawntab's lists are the respawn ones. */
extern const struct sis_spawn_rec sis_spawn1[SIS_SPAWN1_COUNT];
extern const struct sis_spawn_rec sis_spawn2[SIS_SPAWN2_COUNT];
extern const struct sis_spawn_rec sis_spawn3[SIS_SPAWN3_COUNT];
extern const struct sis_spawn_rec sis_spawn4[SIS_SPAWN4_COUNT];
extern const struct sis_spawn_rec sis_spawn5[SIS_SPAWN5_COUNT];
extern const struct sis_spawn_rec sis_spawn6[SIS_SPAWN6_COUNT];
extern const struct sis_spawn_rec *const sis_spawndir[SIS_SPAWNDIR_COUNT];

/* THE FOUR GROUPS OF FOUR SCRIPTS a null script rolls for, shaped by
 * the group because that is what $12E5E picks between: it computes A3
 * once and $12E90 reads through it with a post-increment, so the four
 * records take four CONSECUTIVE scripts out of one group. */
extern const sis_ptr sis_spawnroll[SIS_SPAWNROLL_COUNT][4];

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
int32_t sis_drive_holds(const struct sis_spawn_rec *spawn);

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
