/* Sisyphus extent writer.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Fills a record's six extent shorts from the type-indexed tables.
 * Tables are arrays of record blobs; the cartridge passes ROM
 * addresses, the host test passes fixtures. Multi-byte record
 * fields read big-endian so one source is exact on both targets.
 */
#ifndef SISYPHUS_EXTENTS_H
#define SISYPHUS_EXTENTS_H

#include <stddef.h>
#include <stdint.h>

struct sis_extent_head {
    uint8_t type;
    uint8_t index;
    int16_t v[6];
};

struct sis_ext_tables {
    const uint8_t *const *eff6;
    const uint8_t *const *effe;
    const uint8_t *const *f006;
    const uint8_t *const *f07a;
    const uint8_t *const *f096;
    const uint8_t *const *f0ba;
    const uint8_t *const *f016;
    const uint8_t *w1658;
    const uint8_t *w098c;
};

void sis_extents(struct sis_extent_head *rec,
                 const struct sis_ext_tables *t);

#endif
