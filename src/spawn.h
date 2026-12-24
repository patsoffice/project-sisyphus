/* $18E6C: queue a spawn for a (type, index) pair.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_SPAWN_H
#define SISYPHUS_SPAWN_H

#include <stddef.h>
#include <stdint.h>

#include "romabi.h"

/* ONE OBJECT LIST ENTRY, 14 bytes, and the stride is what names it. The
 * map carried this cell as `uint8_t sis_olist[434]`, which is 31 times
 * 14 with the 31 and the 14 both invisible; $18EEE adds a literal $E to
 * walk it and $18EE6 bounds it at base + $1B2, and $1B2 over $E is the
 * 31. board_olist in old-ports said "31 records, stride 14" from the
 * same two numbers.
 *
 * SAID TWICE, BY DIFFERENT INSTRUCTIONS. $18E6C also stages one of
 * these on its stack: `link.w A6,#-$E` reserves fourteen bytes, fills
 * the first two, and hands the base to $1B12A to fill the rest. So the
 * size has two independent witnesses, the array's stride and the
 * frame's size, and getting it wrong is not a cosmetic matter: a
 * two-byte local there let $1B12A write through the return address.
 *
 * TWO FIELDS EARNED, the rest reserved. $18F00 and $18F02 write the
 * first two bytes and $18EE2 tests the first for zero, so a zero kind
 * is a free entry. The other twelve are what $1B12A computes from the
 * kind, which board.c in old-ports read as extents; this port does not
 * reach them, and naming them from a caller's word would be invention
 * rather than evidence. */
struct sis_obj {
    uint8_t kind;        /* +$00  the type tag; ZERO MEANS FREE */
    uint8_t index;       /* +$01  which record of that type */
    uint8_t res_02[12];  /* +$02..$0D */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_obj) == 0xE);
SIS_CT_ASSERT(offsetof(struct sis_obj, index) == 0x01);

/* TWO ARGUMENTS, both longs, which is Atari's: $18E74 and $18E78 read
 * (0xB,A6) and (0xF,A6), the LOW BYTES of the longs at +8 and +$C. The
 * type comes first. */
void sis_spawnrec(int32_t type, int32_t index);

#endif /* SISYPHUS_SPAWN_H */
