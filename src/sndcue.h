/* The sound cue helpers above $158AC: $15884, the pair.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_SNDCUE_H
#define SISYPHUS_SNDCUE_H

/* $15884. No arguments, no answer: cue $3A, then cue $3B unless the
 * level word holds 2. NAMED FOR ITS ADDRESS because the cues name
 * themselves on the 6502 side and nothing on this one says what they
 * are; sndcue.c has what the 68010 does say. */
void sis_15884(void);

#endif /* SISYPHUS_SNDCUE_H */
