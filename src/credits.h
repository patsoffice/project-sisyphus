/* $11654, the credits page's blitter requests.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_CREDITS_H
#define SISYPHUS_CREDITS_H

#include <stdint.h>

#include "bios.h"

/* THE WITNESS, and the only reason it is exported. $11654 writes one
 * RAM byte and otherwise only asks the BIOS for blits, so a host vector
 * has nothing to assert without a record of what was asked. The board's
 * own answer is in tests/phosphor/diff_11654.rhai, which reads the
 * registration tables the BIOS fills. */
#ifndef __m68k__ /* host witness only: see bios.h */
extern struct bios_blit sis_credit_blits;
#endif

/* $11654. No arguments and no answer: two page headers, then one of two
 * groups of three lines, or neither. credits.c carries the reading of
 * the page bias and of the sis_snd_timer window that picks the group. */
void sis_credits_page(void);

#endif /* SISYPHUS_CREDITS_H */
