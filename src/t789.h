/* Types 7, 8 and 9: level 5's creatures, their movement and their death.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_T789_H
#define SISYPHUS_T789_H

#include <stdint.h>

#include "players.h"

/* $1924E. ONE ARGUMENT, the player record: $19252 reads (0x18,SP), past
 * the 20 bytes `movem.l` saved. Nothing is returned and the record is
 * written, so it cannot be const - the clock at +$6A goes up by three
 * per squash, and the award below writes four more fields.
 *
 * The three thresholds, the two tables and what +$6A buys are in
 * docs/record-format.md under "Types 7, 8 and 9". */
void sis_t789_squash(struct sis_player_rec *rec);

/* $194BA. One t789 record, pushed bare at all five call sites. Modes 0
 * and 1 each run a pair of ROM routines, mode 2 plants a sequence by
 * kind, and every other mode returns. t789.c says why a negative mode
 * matters. */
struct sis_t789_rec;
void sis_t789_anim(struct sis_t789_rec *rec);

/* $1960E. The head of the dispatch's mode 0 arm, and its only caller is
 * that arm. It picks the byte at +$26 and runs $19692. t789.c says why
 * it could not stay Atari's once $194BA stopped being so. */
void sis_t789_mode0(struct sis_t789_rec *rec);

/* $1953E. The tail BOTH live arms run, which turns the velocity pair
 * into an animation. Two call sites, one per arm, both ours. */
void sis_t789_face(struct sis_t789_rec *rec);

/* $19692. The heading search mode 0's head runs as its own tail: step,
 * ask whether the step is clear, turn and retry. One call site. */
void sis_t789_steer(struct sis_t789_rec *rec);

/* $1973C. Mode 1's head: the chase, which points the creature at the
 * nearest live marble. One call site, in the dispatch above. */
void sis_t789_chase(struct sis_t789_rec *rec);

#endif /* SISYPHUS_T789_H */
