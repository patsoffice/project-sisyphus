/* Sisyphus object-list manager.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * Covers the pure parts of the list routines: the 28CA6 reset
 * (zeroed slots with type-0 extents, 0xFF-filled list), the 28C7E
 * motion-object clear, the 18E6C sorted spawn, and the 1A7A8
 * single bubble pass. Frame pacing and the per-frame builder
 * calls stay with the caller: 28CA6 runs the display builder
 * twice and waits a frame around this core.
 */
#ifndef SISYPHUS_OLIST_H
#define SISYPHUS_OLIST_H

#include <stddef.h>
#include <stdint.h>

#include "extents.h"
#include "overlap.h"

#define SIS_OLIST_NSLOTS 31
#define SIS_OLIST_LISTLEN 32
#define SIS_OLIST_END 0xFF
#define SIS_OLIST_MO_WORDS 0x780

void sis_list_reset(struct sis_extent_head *slots, uint8_t *list);
void sis_mo_clear(uint16_t *mo, unsigned param);
int sis_spawn(struct sis_extent_head *slots, uint8_t *list,
              uint8_t type, uint8_t index,
              const struct sis_ext_tables *t);
void sis_sort_by(uint8_t *list, unsigned k, const int16_t **v,
                 unsigned nv);
void sis_sort_pass(uint8_t *list, unsigned k,
                   const struct sis_extent_head *slots);

#endif
