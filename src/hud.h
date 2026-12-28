/* The HUD records: $18A1E's projection and $189E2's walk over them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_HUD_H
#define SISYPHUS_HUD_H

#include <stdint.h>

struct sis_hud_rec;

/* $18A1E. One record, no answer: the world triple published and packed
 * into the record's own screen long, or nothing at all when the style
 * byte reads $FF. */
void sis_hud_project(struct sis_hud_rec *rec);

/* $189E2. No arguments and no answer: the first level's HUD records
 * handed to sis_hud_project in turn. */
void sis_hud_project_all(void);

#endif /* SISYPHUS_HUD_H */
