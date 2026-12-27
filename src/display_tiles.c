/* The playfield tile layer: $12174, the clear.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdint.h>

#include "cpuops.h" /* SIS_REG, to keep the clear's counter in a register */
#include "display_tiles.h"
#include "membus.h"
#include "memmap.h"

/* $12174, tagged for tools/audit.py (FUN_00012174).
 *
 * CLEAR THE PLAYFIELD. $800 longs from $A00000, which is the whole 64
 * by 64 tile plane: 4096 cells of a word each, the extent the cell's
 * own note derives from the row table at $1EB3A rather than from this
 * loop.
 *
 * $121A6'S TWIN, down to the instruction. Atari wrote the pair twice
 * with the base and the count changed and nothing else, which is why
 * the two ports read alike: a `lea`, a `move.w` of the count, a
 * `clr.l (A0)+` and a `dbf`. The shared shape is Atari's and not a
 * helper waiting to be factored out; one of them clears color RAM on a
 * board that decodes 2048 bytes there, and the other clears tile RAM on
 * a board that decodes 8192, and the two counts answer to different
 * hardware.
 *
 * THE COUNTER IS PINNED FOR THE REASON $121A6'S IS. Left to itself GCC
 * drops the counter and tests the pointer against the end address with
 * `cmpa.l #$A02000`, which costs more per iteration than the `subq.w`
 * and `bne` a pinned D0 gets. cycles_planted carries the measurement
 * for both. */
void sis_tiles_clear(void)
{
    SIS_REG(uint32_t, a, "a0") = SIS_PLAYFIELD_ADDR;
    SIS_REG(uint16_t, n, "d0") = (uint16_t)(SIS_PLAYFIELD_LEN / 4u);

    do {
        at_put32(a, 0);
        a += 4u;
        n--;
    } while (n != 0u);
}
