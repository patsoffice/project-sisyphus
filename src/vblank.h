/* Sisyphus VBLANK publish chain.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The routines $28788 runs every frame, reached from the VBLANK
 * slot at $10006 through $10116. tests/phosphor/probe_boot.rhai
 * measured them into the frame-245 burst; see
 * project-sisyphus-s2n.
 *
 * Every address is a field, as everywhere else in this port, so a
 * host fixture can place them in its own image.
 */
#ifndef SISYPHUS_VBLANK_H
#define SISYPHUS_VBLANK_H

#include <stdint.h>

/* The per-player record walk both animation publishers share. On
 * the board the records start at $400018 on a 226-byte stride and
 * the count is the word at $400396.
 *
 * Each publisher has its own pair of ROM tables and its own pair of
 * hardware cells; the record's flag byte at +25 picks the second of
 * each pair when it is non-zero. */
#define SIS_ANIM_STRIDE 226u

struct sis_anim {
    uint32_t rec;
    uint32_t nplay;
    uint32_t tab_lo;
    uint32_t tab_hi;
    uint32_t out_lo;
    uint32_t out_hi;
};

/* $26BEE and $26C78, the two per-player animation publishers.
 *
 * They are near-twins, and the five differences are the reason they
 * live side by side here rather than behind one parameterised
 * helper - each one is a place a port can silently agree with the
 * wrong routine:
 *
 *                   $26BEE              $26C78
 *   index byte      record +112         record +113
 *   extra gate      +216 must be 0      none
 *   index shift     asr.l #2 then x2    asr.l #1 then x2
 *   tables          $20B34 / $20B54     $20B74 / $20B94
 *   publishes to    $B00006 / $B0000E   $B00016 / $B0001E
 *   wrap bound      63                  31
 *
 * An index byte of $FF means the slot is inactive and is left
 * alone. Otherwise one word is copied from the table to the cell
 * and the index advances.
 *
 * Two signed reads, both pinned by diff_26bee.rhai:
 *
 * - the index is sign-extended before the shift ($26C26 and
 *   $26CA8 are ext.w then ext.l), so an index with bit 7 set
 *   reads BELOW the table rather than far above it.
 * - the wrap test is a "ble", which is SIGNED, so a negative index
 *   never wraps: $26C78 with index $80 advances to $81 and stays
 *   there.
 *
 * Neither is reachable while the routine's own wrap keeps the index
 * in range, but the port reads them the way the ROM does.
 *
 * The player loop compares for INEQUALITY against the count word,
 * so a count the byte index can never equal does not terminate.
 * That is the ROM's own shape; the count is a small positive
 * number in every state the game reaches. */
void sis_26bee(uint8_t *mem, const struct sis_anim *a);
void sis_26c78(uint8_t *mem, const struct sis_anim *a);

#endif /* SISYPHUS_VBLANK_H */
