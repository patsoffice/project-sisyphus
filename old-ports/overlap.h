/* Sisyphus extent overlap test.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Returns 1 unless box a is strictly before box b, comparing the
 * six shorts [x0, y0, z0, x1, y1, z1] the extent writer produces.
 */
#ifndef SISYPHUS_OVERLAP_H
#define SISYPHUS_OVERLAP_H

#include <stdint.h>

int sis_overlap(const int16_t a[6], const int16_t b[6]);

/* Box order: report 0 when record a's box is strictly before
 * record b's and 1 otherwise. Both arguments are RECORD bases
 * with the box at +2, matching $1A80A and sis_extents. The z
 * gate is one-sided by construction in the ROM
 * (FUN_0001a80a).
 *
 * POINTERS AND NOT ADDRESSES, so a caller can pass a LOCAL. It
 * took addresses and converted them through SIS_AT on entry,
 * which forced sis_spawnrec's scratch box to live at a fixed
 * address - and the one we invented for it, $400A00, landed
 * inside Atari's marble records at $4009A4. $18E6C keeps that
 * box on the STACK (`link.w A6,-0xe`, exactly the fourteen
 * bytes of a sis_extent_head), so taking a pointer is both the
 * ROM's shape and the end of that collision. The two callers
 * holding real record addresses wrap them in SIS_AT, which is
 * what this did internally anyway. */
int sis_boxover(const uint8_t *a, const uint8_t *b);

#endif
