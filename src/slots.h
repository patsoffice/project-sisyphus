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

/* Mover work context: work-RAM slot base and count, the live
 * count seed, the waypoint table, the rescale table, the
 * accum flag byte, and the player-slot gate. All addresses
 * are mem offsets (FUN_00015e24, FUN_00015db6, FUN_000182ba). */
struct sis_mover {
    uint8_t *mem;
    uint32_t wbase;
    uint16_t nslots;
    uint8_t cslots;
    uint32_t eff6;
    uint32_t eef8;
    uint32_t flag;
    int primary;
};

/* Player-slot chase: scan work RAM for a live same-class
 * slot, pick the nearest by the weighted gap, update +0x7A,
 * and fold the mode through 0x21/0x22/0x20 with the s5 slot
 * write and mode dispatch on a changed mode
 * (FUN_00015e24). */
void sis_chase(uint8_t *slot, int flag, const struct sis_mover *t);

/* Match dispatcher: on a position match clear a 0x23 mode to
 * 0x20, then run the nearest search or the chase
 * (FUN_00015db6). */
void sis_match(uint8_t *slot, const struct sis_mover *t);

/* Velocity mover: match, fall clamp or record/offset
 * steering, then dampen (FUN_000182ba). The +0x24 mode
 * branch is unreachable through match and stays for
 * fidelity. */
void sis_mover(uint8_t *slot, const struct sis_mover *t);

struct sis_slot_bank {
    uint8_t *base;
    unsigned int count;
    unsigned int stride;
    int marble;
};

void sis_stamp_slots(const struct sis_slot_bank *banks, size_t n);

/* Snapshot position-derived work fields when +0x36 is clear:
 * tile coords from the position longs, ground from +0x14,
 * mode from +0x1B (FUN_000253bc). */
void sis_syncpos(uint8_t *slot);

/* Nearest-record search over the +0x72 table (6-byte stride,
 * ends when either of the first two bytes is -1): weighted
 * distance picks the record whose address lands in +0x6E
 * (FUN_00015d10). The table address is a mem offset. */
void sis_nearest(uint8_t *slot, const uint8_t *mem);

/* Re-target a slot: mode 0x23, nearest-record refresh, and
 * the +0x68 long set to 0x70000 (FUN_000160d4). */
void sis_retarget(uint8_t *slot, const uint8_t *mem);

/* Slot-pair comparison for target selection: both live with
 * matching +0x1B and a smaller tile sum on the second, or a
 * smaller +0x1B outright (FUN_00015fe6). */
int sis_paircmp(const uint8_t *a, const uint8_t *b);

/* Accumulate into the +0xBC long and set the flag byte bit
 * selected by slot+0x19 (FUN_00028608). */
void sis_accum(uint8_t *slot, uint8_t *mem, uint32_t flag,
               int32_t delta);

/* Velocity rescale: weighted speed through the 1EEF8 two-word
 * window onto +0xC4 (primary slots only, minus 0xA0 past it
 * with an accum(10)), then clamp toward thresh
 * (FUN_000261bc). Table address and flag are mem offsets. */
void sis_rescale(uint8_t *slot, uint8_t *mem, uint32_t eef8,
                 int primary, uint32_t thresh, uint32_t flag);

/* Threshold damp: 0x40000 in mode 0, 0x50000 otherwise, then
 * rescale (FUN_00026196). */
void sis_dampen(uint8_t *slot, uint8_t *mem, uint32_t eef8,
                int primary, uint32_t flag);

/* Waypoint pick: best of four byte-indexed records against
 * the 1EFF6 pointer-table position (FUN_00015c46). */
int sis_waypick(const uint8_t *slot, const uint8_t *mem,
                uint32_t eff6);

/* Advance the +0x6E record pointer by the indexed byte times
 * six (FUN_000160ae). */
void sis_recadv(uint8_t *slot, const uint8_t *mem, uint16_t idx);

/* Mode dispatcher: space steps the record, quote picks the
 * best waypoint first (FUN_0001605c). */
void sis_modeset(uint8_t *slot, const uint8_t *mem, uint32_t eff6);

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
