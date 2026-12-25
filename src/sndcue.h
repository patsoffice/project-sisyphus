/* The sound requests: $158AC, the gate, and $15884, the pair above it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_SNDCUE_H
#define SISYPHUS_SNDCUE_H

#include <stdint.h>

/* $15884. No arguments, no answer: cue $3A, then cue $3B unless the
 * level word holds 2. NAMED FOR ITS ADDRESS because the cues name
 * themselves on the 6502 side and nothing on this one says what they
 * are; sndcue.c has what the 68010 does say. */
void sis_15884(void);

/* $158AC. One cue, no answer: dropped when the suppression word at
 * $4003B8 is set, and otherwise handed to the driver through $23C. The
 * argument is a long because every call site pushes one, and only its
 * LOW BYTE is read, sign-extended on the way out. */
void sis_sound_request(int32_t cue);

#endif /* SISYPHUS_SNDCUE_H */
