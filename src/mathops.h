/* The arithmetic leaves Atari's compiler emitted as calls.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Four instructions each and reached by a `jsr`, because the 68000 has
 * no absolute-value instruction and the compiler would not inline one.
 * src/cpuops.h holds the same arithmetic as inlines for code that does
 * NOT have to be reachable at a ROM address; these are the exported
 * routines the ROM's own call sites land on.
 */
#ifndef SISYPHUS_MATHOPS_H
#define SISYPHUS_MATHOPS_H

#include <stdint.h>

/* $1216A: the magnitude of a long.
 *
 * SIGNED IN AND SIGNED OUT, which is not pedantry. `neg.l $80000000` is
 * $80000000 again, so the one input with no positive answer comes back
 * NEGATIVE, and $1CF54 compares the result against $100000 with a
 * signed branch: a fall of exactly that much leaves the marble alive.
 * Returning cpuops.h's uint32_t here would make that comparison
 * unsigned and kill it.
 *
 * NOT WITNESSED EITHER, and for a duller reason: the two readings
 * differ only for a fall of 2^31 or more in fixed point, which no
 * recorded session comes near. The type follows the branch at $1CF54,
 * which is a `ble`, rather than any vector. */
int32_t sis_labs(int32_t v);

/* $1B5A6: the same magnitude, at Atari's second copy of it. See
 * mathops.c for why one operation is two exported functions. */
int32_t sis_abs32(int32_t v);

/* $1B5B4: minus the magnitude, Atari's sign force in the other
 * direction. */
int32_t sis_negabs32(int32_t v);

#endif /* SISYPHUS_MATHOPS_H */
