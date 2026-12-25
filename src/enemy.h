/* The type $29 records: $186AC, which arms and disarms all 36.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_ENEMY_H
#define SISYPHUS_ENEMY_H

/* $186AC. No arguments, no answer. A latch on level 3: it fills the 36
 * records when a marble reaches region 4 or 5 and clears them when none
 * is there, and does nothing on the frames in between. enemy.c has the
 * detail. */
void sis_enemy_arm(void);

#endif /* SISYPHUS_ENEMY_H */
