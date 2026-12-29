/* $1B9CC: where a record appears, and the last three places it was.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_SCREENPOS_H
#define SISYPHUS_SCREENPOS_H

#include <stdint.h>

#include "players.h"

struct sis_acid_rec;

/* $1B9CC: project a record to the screen and push the result.
 *
 * TWO ARGUMENTS, the second a long read as a byte. $1B9D0 takes
 * ($18,SP) as the record, past the twenty bytes `movem.l` saved and the
 * return address, and $1B9D4 takes ($1F,SP), the low byte of the second
 * long. $259B4 passes 0 at $25AB8 and the byte is what the tests use.
 *
 * RETURNS NOTHING. $1BAB0 returns with D0 holding whatever the last
 * comparison left in it, and no caller reads it. */
void sis_screen_track(struct sis_player_rec *rec, int32_t refresh);

/* $1778E: project a record to its isometric point and pack it.
 *
 * ONE ARGUMENT, the record, read at ($14,SP) past the sixteen bytes
 * `movem.l` saved and the return address. Returns nothing; all three
 * writes land in memory. */
void sis_project(struct sis_acid_rec *rec);

#endif /* SISYPHUS_SCREENPOS_H */
