/* The 68010 arithmetic a C expression will not compile to.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHY THIS EXISTS. Some of the ROM's arithmetic is one instruction on
 * the 68010 and a function call in portable C, because the
 * instruction has a narrower contract than the C operator. divu.w
 * divides a LONG by a WORD and answers a WORD; the C `/` on those
 * operands is a 32-by-32 divide, and GCC cannot narrow it because the
 * instruction OVERFLOWS when the quotient needs more than 16 bits and
 * nothing in the types rules that out. So it emits __udivsi3, a
 * software divide worth hundreds of cycles, and $261BC measured 1.50x
 * against the ROM with most of the gap there.
 *
 * WHAT EACH ARM MEANS. The 68010 arm is the ROM's own instruction,
 * overflow behavior included. Every other host - and this port is
 * built for arm64 and x86-64 as well - has no 32-over-16 divide and
 * does not want one: a 32-bit divide truncated to a word gives the
 * same answer in every case where the quotient fits, which is the
 * only case the ROM's own data reaches. The two arms agree wherever
 * the ROM is defined and differ only where it would have trapped.
 *
 * THE RULE FOR ADDING TO THIS FILE: the portable arm is the
 * specification and the asm arm is an optimization of it. Write the C
 * first, check a differential passes on it, and only then narrow -
 * then the asm is a performance change with a test behind it rather
 * than a second implementation nobody compares.
 */
#ifndef SISYPHUS_CPUOPS_H
#define SISYPHUS_CPUOPS_H

#include <stdint.h>

/* divu.w: `num` over `den`, answering the low word of the quotient.
 *
 * A zero divisor traps on the 68010 and is undefined here, exactly as
 * it is in the ROM - no routine ported so far reaches one, and
 * inventing a guard would be inventing behavior. */
static inline uint16_t divu_w(uint32_t num, uint16_t den)
{
#ifdef __m68k__
    uint32_t q = num;

    /* The quotient lands in the low word and the remainder in the
     * high one, which is why the operand is read-write and the result
     * is taken from the bottom half. */
    __asm__("divu.w %1,%0" : "+d"(q) : "dmi"(den));
    return (uint16_t)q;
#else
    return (uint16_t)(num / den);
#endif
}

/* muls.w: two words to a long, which GCC does emit from
 * `(int32_t)(int16_t)a * (int32_t)(int16_t)b` - sis_rescale's two
 * velocity scalings compile to mulsw already. It is spelled here so
 * the intent is written down where divu_w's is, and so a future
 * routine does not reach for a 32-bit multiply by habit. */
static inline int32_t muls_w(int16_t a, int16_t b)
{
    return (int32_t)a * (int32_t)b;
}

#endif /* SISYPHUS_CPUOPS_H */
