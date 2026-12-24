/* $1C014 and its square root: how a marble's surface is turned.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_ORIENT_H
#define SISYPHUS_ORIENT_H

#include <stdint.h>

/* $1C61E: the square root of a 14-bit fixed-point value.
 *
 * ONE ARGUMENT, A PUSHED LONG WHOSE LOW WORD IS READ. $1C122 is
 * `move.l D0,-(SP)` and $1C622 is `move.w ($E,SP),D1w`, which after the
 * entry's eight saved bytes and the return address is that long's low
 * half. The high half is never looked at.
 *
 * RETURNS A LONG BECAUSE THE ROM DEFINES ONE. $1C66E is `ext.l D0`, so
 * all thirty-two bits of D0 are the routine's answer, and the
 * differential compares all thirty-two. The point is not the sign: in
 * the game's domain the table is positive throughout, so the extension
 * is a zero-extension. It is that an int16_t return leaves the high
 * half to the compiler, which would make the comparison turn on
 * something the ROM decides and we did not.
 *
 * THE DOMAIN IS [$3000, $8FFF], and the top end is not a typo: the
 * table's twenty-five entries make twenty-four intervals, so the last
 * entry is an endpoint and never an index. MEASURED BELOW THE BOTTOM:
 * $2000 returns $0288, which is the word at $1EE66, eight bytes BEFORE
 * the table - the index went to -4 and the ROM read there. orient.c
 * says why no port can follow it at either end. The game's own calls
 * sit in [$4000, $8000], four entries clear of both. */
int32_t sis_sqrt(int32_t x);

#endif /* SISYPHUS_ORIENT_H */
