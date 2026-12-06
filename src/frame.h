/* Sisyphus frame pacer: clean-room port of the wait-for-VBLANK helper.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The VBLANK handler sets the tick byte; this clears it, spins until
 * the next VBLANK sets it again, and bumps the frame counter.
 */
#ifndef SISYPHUS_FRAME_H
#define SISYPHUS_FRAME_H

#include <stdint.h>

void sis_frame_wait(volatile uint8_t *tick, volatile uint8_t *counter);

#endif
