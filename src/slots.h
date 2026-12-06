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

#include "olist.h"
#include "phys.h"

struct sis_slot_bank {
    uint8_t *base;
    unsigned int count;
    unsigned int stride;
    int marble;
};

void sis_stamp_slots(const struct sis_slot_bank *banks, size_t n);

/* Level-entry slot setup (FUN_000259b4): for every live slot,
 * derive the position from the level table, publish, ground,
 * clear the work fields, rebuild the windrose, scroll, orient,
 * gate, spawn the object record, and set the mode flags from
 * state. All addresses are offsets into mem. */
struct sis_setup {
    uint8_t *mem;
    uint32_t slot_base;
    uint32_t pos_base;
    uint32_t hi_addr;
    uint32_t lo_addr;
    uint32_t state_addr;
    uint32_t count_addr;
    struct sis_pstate *pst;
    const struct sis_wtables *wt;
    const int8_t *d4;
    const int8_t *d5;
    int16_t scroll_ref;
    struct sis_sstate *sst;
    const struct sis_sight *sight;
    const struct sis_orient *orient;
    struct sis_extent_head *slots;
    uint8_t *list;
    const struct sis_ext_tables *ext;
};

void sis_setup(struct sis_setup *t);

#endif
