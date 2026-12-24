/* $1281C: the shadow gate, and what it hands the sight builder.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_SIGHT_H
#define SISYPHUS_SIGHT_H

struct sis_player_rec;

/* ONE ARGUMENT, which is Atari's: $1281C reads the record off its frame
 * at $4(SP) and pushes nothing before doing so. The old port took three,
 * the extra two being a `primary` selector and a table pointer, and the
 * ROM passes neither. */
void sis_gate(struct sis_player_rec *rec);

#endif /* SISYPHUS_SIGHT_H */
