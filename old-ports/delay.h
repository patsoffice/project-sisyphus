/* Sisyphus interruptible frame delay.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Pace up to n frames through sis_frame_wait, aborting early when
 * the master state no longer matches the snapshot taken on entry.
 *
 * master points at the TWO bytes of the master-state word, big
 * endian, which is $400390 on the cartridge. $28DB8 snapshots only
 * its low byte and compares that, sign extended, against the whole
 * word - so the width is part of the contract, not an accident.
 */
#ifndef SISYPHUS_DELAY_H
#define SISYPHUS_DELAY_H

#include <stdint.h>

void sis_delay(int16_t n, volatile uint8_t *tick,
               volatile uint8_t *counter,
               const volatile uint8_t *master);

#endif
