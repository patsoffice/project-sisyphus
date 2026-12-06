/* Sisyphus interruptible frame delay.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Pace up to n frames through sis_frame_wait, aborting early when
 * the master state no longer matches the snapshot taken on entry.
 */
#ifndef SISYPHUS_DELAY_H
#define SISYPHUS_DELAY_H

#include <stdint.h>

void sis_delay(unsigned int n, volatile uint8_t *tick,
               volatile uint8_t *counter,
               const volatile uint8_t *master, uint8_t snapshot);

#endif
