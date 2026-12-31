/* The type $29 records: $186AC, which arms and disarms all 36.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_ENEMY_H
#define SISYPHUS_ENEMY_H

#include <stdint.h>

#include "players.h"

/* $186AC. No arguments, no answer. A latch on level 3: it fills the 36
 * records when a marble reaches region 4 or 5 and clears them when none
 * is there, and does nothing on the frames in between. enemy.c has the
 * detail. */
struct sis_enemy_rec;

void sis_enemy_arm(void);

/* $18972. Publish a record's tile position as the heightfield's query
 * cells and write its projected screen position. */
void sis_enemy_project(struct sis_enemy_rec *rec);

/* $1844A. Run all thirty-six records one frame: count each down, detach
 * the ones that expire, advance the ones already detaching, and cue at
 * most three sounds. */
void sis_enemy_tick(void);

/* $1881C. ONE ARGUMENT, the player record, and an answer of 0 or 1: did
 * the marble land on a detached tile? Both the level and the latch
 * $186AC owns gate it, so on any other level it answers 0 without
 * reading a record.
 *
 * THE ANSWER IS A LONG, sign-extended twice at $18968 and $1896A from a
 * byte that only ever holds 0 or 1. It says a tile was UNDER the
 * marble, not that anything happened to it: a record can match and leave
 * the marble untouched. */
int32_t sis_enemy_land(struct sis_player_rec *rec);

/* $24406, $2442A and $2444E, carried by tools/romdata.py. $186AC
 * fills 36 records from these, and the 36 are twelve positions of a
 * sprite three tiles wide: the column runs in threes and the row holds
 * for three.
 *
 * THE DELAYS ARE NOT HERE. The first 24 come from sis_enemy_delay[0]
 * in romdata.h, which is the same $242C6 the tick reloads [1] from;
 * the rest come through the table sis_lvl3_sel0 picks. */
/* WHICH HALF OF THE PICKED PAIR THE IDS AT OR OVER 24 READ. $18732
 * plants the start half here for the fill and $187BE plants the reload
 * half over it at the end, which is what the tick then reloads
 * through. Atari's linker put it at $400764; it is a variable, not a
 * cell, so the address was never part of the structure. */
extern const uint16_t *sis_enemy_delaycur;

extern const int8_t sis_lvl3_byte4[36];
extern const int8_t sis_lvl3_byte5[36];
extern const int16_t sis_lvl3_word6[36];

#endif /* SISYPHUS_ENEMY_H */
