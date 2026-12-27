/* blank.h - $11428, which takes every layer of the screen down at once.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHY IT HAS A FILE OF ITS OWN. The six clears it runs live in six
 * files: pace.c, palette.c, display_tiles.c, text.c, display_alpha.c
 * and display_mob.c. No one of those owns the sequence, and putting
 * it in any of them would say that layer comes first.
 */
#ifndef SISYPHUS_BLANK_H
#define SISYPHUS_BLANK_H

/* $11428. No arguments and no answer: nine instructions, six calls,
 * no arithmetic of its own. Four call sites, in $1101E and $11452. */
void sis_screen_blank(void);

#endif /* SISYPHUS_BLANK_H */
