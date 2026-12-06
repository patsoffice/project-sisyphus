/* Sisyphus slot index stamper.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Writes the slot index byte and zeroes the status byte across the
 * six object tables. Banks carry base, count, stride, and whether
 * the table has the marble records' extra long and flag fields.
 */
#ifndef SISYPHUS_SLOTS_H
#define SISYPHUS_SLOTS_H

#include <stddef.h>
#include <stdint.h>

struct sis_slot_bank {
    uint8_t *base;
    unsigned int count;
    unsigned int stride;
    int marble;
};

void sis_stamp_slots(const struct sis_slot_bank *banks, size_t n);

#endif
