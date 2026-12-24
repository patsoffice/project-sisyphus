/* $1C61E: the square root a marble's orientation needs.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE BECAUSE $1C014 FOLLOWS IT. This routine has exactly two
 * callers, $1C125 and $1C3AF, and both are inside $1C014: it is that
 * routine's private helper, not a general service, and Atari's source
 * would have had the two together. The file is named for the caller
 * rather than for the helper, so the next routine lands here without
 * renaming anything.
 */
#include <stdint.h>

#include "orient.h"

#include "memmap.h"
#include "romdata.h"

/* $1C61E, tagged for tools/audit.py (FUN_0001c61e).
 *
 * WHAT THE TABLE MAKES IT. The code here is a plain piecewise-linear
 * interpolation and knows nothing about roots: the top six bits of the
 * argument pick an entry and the low ten blend toward the next one. It
 * is sis_sqrttab that makes the answer a square root, and the table
 * address is a long immediate at $1C626 rather than an argument, so the
 * routine is not a general interpolator even though its body is. That is
 * why this takes a value and nothing else.
 *
 * THREE THINGS HERE ARE EASY TO GET WRONG, and each is spelled out
 * rather than left to read naturally:
 *
 *   - THE SHIFT IS LOGICAL. $1C630 is `lsr.w`, so the argument is an
 *     UNSIGNED word: $8000 picks entry 20, near the top of the table,
 *     where an arithmetic shift would send it far below the bottom.
 *
 *   - THE INDEX IS THEN SIGNED. $1C63E sign-extends it before scaling,
 *     so an argument below $3000 indexes BACKWARD off the table. The
 *     subtraction of twelve is what can make it negative.
 *
 *   - THE DELTA AND THE BIAS ARE WORD ARITHMETIC. $1C652 is `sub.w` and
 *     $1C668 is `add.w`, so both wrap at sixteen bits. The blend in
 *     between is a signed long: `muls.w` into a full D0 at $1C658 and
 *     `asr.l` at $1C65E, so the product does not wrap and the shift
 *     keeps its sign.
 *
 * WHAT IT DOES OUTSIDE ITS DOMAIN IS NOT REPRODUCED, and that is said
 * plainly rather than left as an absence. MEASURED ON THE BOARD: an
 * argument of $2000 puts the index at -4 and returns $0288, which is
 * the word at $1EE66, eight bytes before the table. The ROM reads
 * there. C has no way to index off the front of an array, and a port
 * that clamped instead would be inventing an answer the ROM does not
 * give, so this does neither and says so here.
 *
 * THE TOP OF THE DOMAIN IS $8FFF AND NOT $9000, which cost a UBSan
 * failure to get right and is worth the three lines. Twenty-five
 * entries make TWENTY-FOUR intervals: entry 24 is the last one's upper
 * ENDPOINT, reached as the `idx + 1` read from index 23, and it is
 * never itself an index. An argument of exactly $9000 indexes it, and
 * the `idx + 1` read then goes past the table. The ROM does that and
 * gets away with it, because at $9000 the fraction is zero and the word
 * it reads is multiplied by nothing; this port cannot, so $9000 is
 * outside what it accepts rather than silently inside.
 *
 * NOTHING REACHES EITHER END ANYWAY, which is why both are acceptable
 * rather than gaps. Both call sites feed 1 + (min/max)^2 against the
 * LARGER magnitude, which cannot leave [1, 2] - that is [$4000, $8000],
 * indices 4 through 20, which is also what the map records the game's
 * own calls doing. Four entries of margin at the bottom and four at the
 * top are what an interpolation at either end has to spare.
 */
int32_t sis_sqrt(int32_t x)
{
    uint16_t v = (uint16_t)x;
    int16_t idx = (int16_t)((uint16_t)(v >> 10) - 12u);
    int16_t frac = (int16_t)(v & 0x3FFu);
    int16_t delta;
    int16_t blend;

    delta = (int16_t)(sis_sqrttab[idx + 1] - sis_sqrttab[idx]);
    blend = (int16_t)(((int32_t)frac * (int32_t)delta) >> 10);

    return (int16_t)(blend + sis_sqrttab[idx]);
}

/* THE MAP STILL PUTS THE TABLE WHERE THE GENERATOR CHECKED IT. The
 * formula's own linkage assert lives in build/romdata_sqrttab.h; this
 * one says the routine reading the array is reading the cell this file
 * claims it is. Change either address and the build stops. */
SIS_CT_ASSERT(SIS_INTERPTAB_ADDR == 0x1EE6Eu);
