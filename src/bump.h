/* bump.h - $1BC88, marble against marble.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_BUMP_H
#define SISYPHUS_BUMP_H

#include <stdint.h>

#include "players.h"

/* $1BC88. One record, and a word saying whether anything happened: test
 * the record against the other three, and on a hit swap their
 * velocities, shove them apart and cue. The caller republishes when the
 * answer is nonzero. */
int32_t sis_marble_bump(struct sis_player_rec *rec);

#endif /* SISYPHUS_BUMP_H */
