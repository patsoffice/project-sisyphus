/* $1924E: the marble squashing level 5's creatures.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_SQUASH_H
#define SISYPHUS_SQUASH_H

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

#endif /* SISYPHUS_SQUASH_H */
