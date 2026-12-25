/* The frame pacing: $28DEA, which waits for the next vblank.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_PACE_H
#define SISYPHUS_PACE_H

/* $28DEA. No arguments and no answer: it reaches both of its cells by
 * address. Seventeen call sites, every one of them a bare `jsr`.
 *
 * IT DOES NOT RETURN UNTIL AN INTERRUPT HAS RUN, which is a fact about
 * this entry and not about its C: a caller with interrupts masked
 * never leaves it. That is why no planted-call row exists for it in
 * tests/phosphor, and why one must not be written: check-effects and
 * check-cycles-planted both call with interrupts off, so a row here
 * would hang the gate rather than fail it. */
void sis_frame_wait(void);

#endif /* SISYPHUS_PACE_H */
