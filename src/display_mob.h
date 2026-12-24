/* The motion object list: $18E6C, which adds one to it.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * MOTION OBJECTS ARE ONE OF THE THREE THINGS THE HARDWARE DISPLAYS,
 * alongside the tilemaps and the alpha maps, which is why this file is
 * display_mob and not display: a name covering all three would claim
 * this list governs all three. The System 1 motion object RAM is at
 * $A03000, and tools/memmap.py carries it; the cartridge does not write
 * it directly, so what lives here is the game's own side of that layer,
 * the records in sis_olist and the order in sis_dlist.
 *
 * NOT `spawn`, WHICH IS WHAT THIS WAS CALLED FIRST. That name came from
 * old-ports and was never re-verified, and it is wrong twice: the
 * routine reads no level data, so it is not the level's spawn table
 * (sis_spawn_dir in level.h), and the list carries the PLAYER, so it is
 * not a list of things spawned against the player. Attract's one call
 * queues type 1 index 0, and type 1 is sis_slots.
 */
#ifndef SISYPHUS_DISPLAY_MOB_H
#define SISYPHUS_DISPLAY_MOB_H

#include <stddef.h>
#include <stdint.h>

#include "romabi.h"

/* ONE MOTION OBJECT, 14 bytes, and the stride is what names it. The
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
struct sis_mob {
    uint8_t kind;        /* +$00  the type tag; ZERO MEANS FREE */
    uint8_t index;       /* +$01  which record of that type */
    uint8_t res_02[12];  /* +$02..$0D */
} SIS_BE_STRUCT;

SIS_CT_ASSERT(sizeof(struct sis_mob) == 0xE);
SIS_CT_ASSERT(offsetof(struct sis_mob, index) == 0x01);

/* TWO ARGUMENTS, both longs, which is Atari's: $18E74 and $18E78 read
 * (0xB,A6) and (0xF,A6), the LOW BYTES of the longs at +8 and +$C. The
 * type comes first. */
void sis_mob_add(int32_t type, int32_t index);

#endif /* SISYPHUS_DISPLAY_MOB_H */
