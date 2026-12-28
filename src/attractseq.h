/* $11452, the setup state machine at sis_attract_page.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_ATTRACTSEQ_H
#define SISYPHUS_ATTRACTSEQ_H

/* $11452: one pass of the setup state machine. No arguments and no
 * answer; everything it does is calls and cell writes. See the source
 * for why one call can run two states. */
void sis_attract_step(void);

#endif /* SISYPHUS_ATTRACTSEQ_H */
