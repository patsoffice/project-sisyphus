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

/* $1B5A6 (FUN_0001b5a6): `move.l $4(SP),D0`, `tst.l`, `bge`, `neg.l`,
 * `nop`, `rts`. The same operation as $1216A above, reached by a
 * different test, with a `nop` where the compiler padded the branch.
 *
 * TWO C FUNCTIONS FOR ONE OPERATION, because each ROM address needs its
 * own port: `make audit` wants one port per routine and an exported
 * function whose subject is nowhere written is a finding. Atari emitted
 * the sequence twice and we carry it twice; the names come from where
 * each was first read, sis_labs from the disassembly and sis_abs32 from
 * our own earlier transcription, which diff_1b5a6 still names.
 *
 * ITS SIX CALL SITES ARE ALL $1B5C2's, which is ours, so no ROM caller
 * reaches the patched entry: substituting it is what lets our C call C
 * here. Leaving it unported and switching the call sites to cpuops.h's
 * inline is the thing that does NOT work - the frontier check reads the
 * ROM's call graph, where $1B5C2 still calls $1B5A6, and reports the
 * missing wrapper.
 *
 * AND IT IS NOT FOR SPEED. $1B5C2 costs 821 cycles planted against the
 * ROM's 857 both before and after this change, to the cycle: a local
 * `jsr` into our leaf is the same shape as Atari's `jsr` into theirs.
 * Planted on its own the leaf is 1.08x, 53 cycles against 49. */
int32_t sis_abs32(int32_t v)
{
    return (int32_t)absl_l((uint32_t)v);
}

/* $1B5B4 (FUN_0001b5b4): the twin of $1B5A6, `ble` where that has `bge`,
 * so it forces a sign NEGATIVE rather than positive. $80000000 stays
 * itself here too, by the other route: it is already negative, so the
 * branch skips the `neg.l` rather than wrapping through it.
 *
 * ALL SIX OF ITS CALL SITES ARE COMPUTED, `jsr` through a register
 * inside $1B5C2, which is why `make candidates` never listed it: that
 * filter wants one direct site. It ports anyway, the same way $1A8D2
 * did, because an operand rewrite is not what reaches it. In this case
 * nothing reaches the patched entry at all, Atari's $1B5C2 being
 * replaced by ours.
 *
 * 1.16x planted, 57 cycles against 49, where the positive twin is
 * 1.08x: the extra is the `0u -` that the negative form needs and the
 * `bge` arm does not. Both leave $1B5C2 itself at 821 cycles against
 * the ROM's 857, unchanged by either port. */
int32_t sis_negabs32(int32_t v)
{
    return (int32_t)(0u - absl_l((uint32_t)v));
}
