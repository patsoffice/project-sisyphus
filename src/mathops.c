/* The arithmetic leaves Atari's compiler emitted as calls.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See mathops.h.
 */
#include "mathops.h"

#include "cpuops.h"

/* $1216A (FUN_0001216a): `move.l $4(SP),D0`, `bpl`, `neg.l`, `rts`.
 *
 * TWO CALL SITES AND NOT ONE. romcall.h said "$1CF54 is its only call
 * site in the ROM" while it declared the reverse entry; $11D92 in
 * $11B18 is the other, and it is the reason substituting this is worth
 * anything at all. Our own $1CD00 was already calling absl_l for two
 * neighboring values and this routine for the third.
 *
 * The negation goes through unsigned because `-v` on INT32_MIN is
 * undefined and GCC acts on it; absl_l carries that and the cast back
 * to signed carries the ROM's answer for $80000000.
 *
 * NO VECTOR CAN PROVE THAT LAST PART, and the teeth run said so: four
 * of five deliberate breaks failed diff_1216a and `return (v < 0) ? -v
 * : v` did not, because this build emitted the same `neg.l` for it. An
 * undefined construct that happens to compile correctly today is
 * exactly the thing a differential cannot see, so the unsigned spelling
 * rests on the standard and not on a passing test.
 *
 * 1.29x, 53 cycles against 41, and all twelve of the difference is the
 * shim: the body is the same three instructions Atari's is. That ratio
 * is what a leaf this small costs to reach through the ROM3 harness at
 * all, so it is the floor for every routine of this size rather than
 * anything about this one. */
int32_t sis_labs(int32_t v)
{
    return (int32_t)absl_l((uint32_t)v);
}
