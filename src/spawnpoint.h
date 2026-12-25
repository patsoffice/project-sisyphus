/* $17934: choose where a slot comes back.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_SPAWNPOINT_H
#define SISYPHUS_SPAWNPOINT_H

struct sis_player_rec;

/* ONE ARGUMENT AND NO ANSWER. The point it settles on goes into
 * sis_respawn_x, sis_respawn_y and sis_respawn_attr, and $251DE reads
 * all three back; the record is passed so the proximity scan can skip
 * the slot being placed. */
void sis_respawn_pick(const struct sis_player_rec *rec);

#endif /* SISYPHUS_SPAWNPOINT_H */
