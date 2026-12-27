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
    /* THE TWO ARMS HAVE TO AGREE ON OVERFLOW, and a plain `/` does
     * not. `divu.w` sets V and leaves the DESTINATION UNCHANGED when
     * the quotient will not fit in a word, so the arm above returns
     * the low word of the DIVIDEND while a truncating divide returns
     * the quotient's. That is the same divergence $14966's chase had
     * against $14B32 - see sis_foetick's chase_divs and
     * diff_14966's j14 - and here it would show up as a host test
     * passing where the board does something else.
     *
     * AND IT IS LIVE NOW. That note read "not a live bug today, which
     * is why this is a guard rather than a fix" while the one caller
     * divided thresh << 6 by u2 >> 8 under a `thresh < u2` test that
     * bounded the quotient at 16384. $25E7C's drag is the second
     * caller and carries no such test: its mode 4 arm ADDS to the
     * magnitude rather than taking something off, and a velocity of
     * $1010000 overflows the quotient outright. diff_25e7c.rhai's g3
     * is that call, and it answers from the dividend. */
    uint32_t q = num / den;

    if (q > 0xFFFFu)
        return (uint16_t)num;
    return (uint16_t)q;
#endif
}

/* ASL.L by a REGISTER count, which C cannot spell. The 68010 shifts
 * by the low six bits of the count and yields ZERO at 32 and above;
 * C makes a shift of 32 or more undefined, so the port had to guard
 * it with `b < 32 ? 1u << b : 0u` - a compare and a branch on every
 * iteration where the instruction has neither.
 *
 * $28638 is the one that matters: the score upload builds its bit
 * mask this way, and slots.h records the zero-at-32 rule as one of
 * the three ROM details that routine keeps. The asm arm gets it for
 * free; the portable arm has to say it. */
static inline uint32_t asl_l(uint32_t v, uint8_t count)
{
#ifdef __m68k__
    uint32_t r = v;

    __asm__("asl.l %1,%0" : "+d"(r) : "d"(count));
    return r;
#else
    return count < 32u ? v << count : 0u;
#endif
}

/* `divs.w`, the signed twin, and it exists for CORRECTNESS as much as
 * for the cycles. $14966's chase divides a 32-bit delta by a 16-bit
 * score at $14B32, and the two things a C `/` gets wrong there are
 * the libcall - `make audit` fails on __divsi3 - and the OVERFLOW:
 * the 68010 sets V and leaves the DESTINATION UNCHANGED when the
 * quotient will not fit in sixteen bits, so the caller reads the low
 * word of the DIVIDEND where a truncating divide hands it the
 * quotient's. The asm arm gets that for free; the portable arm has to
 * say it. diff_14966's J11 to J18 pin both halves on the board, and
 * J14 is the overflow itself. */
static inline int16_t divs_w(int32_t num, int16_t den)
{
#ifdef __m68k__
    int32_t q = num;

    /* Quotient in the low word, remainder in the high one, which is
     * why the operand is read-write - and why an overflow leaves the
     * dividend's low word sitting there to be read. */
    __asm__("divs.w %1,%0" : "+d"(q) : "dmi"(den));
    return (int16_t)q;
#else
    int32_t q;

    /* A DIVISOR OF -1 IS ITS OWN ARM, and only because C cannot spell
     * the answer: num / -1 is -num, which has no value for the one
     * dividend whose negation does not fit. The instruction overflows
     * there, which is a value rather than a fault. */
    if (den == -1) {
        if (num == -2147483647 - 1)
            return (int16_t)(uint16_t)((uint32_t)num & 0xFFFFu);
        q = -num;
    } else {
        q = num / den;
    }
    if (q > 32767 || q < -32768)
        return (int16_t)(uint16_t)((uint32_t)num & 0xFFFFu);
    return (int16_t)q;
#endif
}

/* Pin a local to a named register where the target has one to pin.
 *
 * WHY A HINT IS NOT ENOUGH. Plain `register` has meant nothing to GCC's
 * allocator for decades - it only forbids taking the address. This is
 * the other thing, an EXPLICIT REGISTER VARIABLE.
 *
 * IT IS STILL NOT A GUARANTEE, AND THAT IS MEASURED. GCC only promises
 * the binding where the variable is an operand of an extended asm;
 * anywhere else the allocator may take the suggestion or ignore it. It
 * took it in sis_decode_tile, worth 1.12x to 1.06x. It REFUSED in
 * sis_177f8 - pinning the lane to D2 and the direction to D3, which is
 * where $177F8 itself keeps them, produced byte-identical code and the
 * same 775 cycles. So always diff the disassembly after adding one,
 * and drop it again when nothing moves rather than leaving a pin that
 * reads like it is doing something.
 *
 * Use it where the measurement says the allocator is
 * the problem rather than the instruction selection: $1A668's decoder
 * was parking a 16-bit value in an ADDRESS register and testing it
 * with movea/clr/cmp, and copying its destination pointer to a scratch
 * for each run loop and recomputing the original afterwards.
 *
 * THE CAVEAT THAT MATTERS: a local bound this way is not preserved
 * across a call, so only pin inside a routine that makes none - which
 * a ported leaf, with every helper inlined, is. Pinning a routine that
 * calls out would be a silent miscompile rather than an error.
 *
 * ON EVERY OTHER TARGET IT VANISHES, which is the point: one body, and
 * the host build that the unit tests compile sees plain locals. The
 * register names are the ROM's own, so our prologue and Atari's agree
 * on who holds what - worth having when the two are read side by side.
 *
 * CPPCHECK CANNOT READ THE DECLARATION BELOW, which is why the lint
 * rule passes -U__m68k__ - see the note on lint-cppcheck in the
 * Makefile. A register variable's declaration syntax is not C it
 * parses, and the resulting syntaxError aborts the whole file. The
 * __asm__ STATEMENTS further down are fine; it is only this form it
 * cannot take. */
/* `ror.l #n` AND `swap`, WHICH ARE HOW THE ROM MOVES A FIELD ACROSS A
 * LONG'S HALVES. $1A9CC packs 10-bit values and never shifts by more
 * than eight: a rotate on a zero-extended word lifts the low bits to the
 * long's top, and one `swap` then brings the whole arrangement down, in
 * place of a mask and a 12-bit or 14-bit shift. That matters on a 68010,
 * where an immediate shift reaches only eight and a wider one costs a
 * `moveq` into a register plus a variable shift. Writing the packing
 * with these took that routine from 1.49x to 1.31x, and reading the
 * byte $1A9F0 reads as a byte and the last word where $1AA26 reads it
 * took it to 1.24x. What is left is the prologue: GCC saves four
 * registers where the ROM saves one, having turned the round counter
 * into an end-pointer compare that wants one of them.
 *
 * GCC RECOGNIZES BOTH PATTERNS. These compile to the single
 * instructions they name rather than to the shifts and ors they are
 * written as, which is why they are expressions here and not asm. */
static inline uint32_t ror_l(uint32_t v, unsigned int n)
{
    return (v >> n) | (v << (32u - n));
}

static inline uint32_t swap_w(uint32_t v)
{
    return (v >> 16) | (v << 16);
}

#ifdef __m68k__
#define SIS_REG(type, name, reg) register type name __asm__(reg)
#else
#define SIS_REG(type, name, reg) type name
#endif

/* The bit-window read at the head of $1A668's loop: the low word of
 * `w` shifted down by `0x12 - b`, with b in 0..15.
 *
 * WHY THIS IS HERE rather than spelled in the C. A 68010 variable
 * shift takes its count from the LOW SIX BITS of a data register, so
 * the width of the subtract that produces the count does not matter -
 * $1A694 is `moveq #18,D1` then `sub.b D4b,D1b`. C cannot say "only
 * the low byte matters": `0x12u - b` is an int subtract, so GCC widens
 * b into a scratch register first (moveq #0, then move.w) and
 * subtracts long. That is ten cycles a code in the hottest routine the
 * game has, which paints 32 tiles a playfield.
 *
 * The borrow cannot escape the byte, which is what makes the narrow
 * subtract safe: b is at most 15 and the minuend is 18, so the
 * difference is 3..18 and the upper bits of the count stay the zeros
 * moveq put there. */
static inline uint16_t bitwin16(uint32_t w, uint16_t b)
{
#ifdef __m68k__
    uint32_t s = 0x12u;
    uint32_t v = w;

    __asm__("sub.b %2,%1\n\tlsr.l %1,%0"
            : "+d"(v), "+d"(s)
            : "d"(b)
            : "cc");
    return (uint16_t)v;
#else
    return (uint16_t)(w >> (0x12u - b));
#endif
}

/* LSR.L by a register count, with no mask on the count.
 *
 * The 68010 takes a variable shift count from the LOW SIX BITS of the
 * register, so a count that arrives as a byte needs no widening at all:
 * `move.b` it in and shift. C has to promote the operand to int before
 * the shift, and GCC cannot know the upper bits are irrelevant, so it
 * clears them - `andi.l #$FF,Dn`, three words - every time the count
 * comes out of a byte table.
 *
 * $1CABA is the caller that matters: its shift count is one byte of the
 * $1ED0A extract table, read once per corner, four corners per call,
 * and the ROM spends `move.b (0x2c,A0,D0w),D0b` then `lsr.l D0,D1`
 * with nothing between them. Trying it in plain C first is in the
 * history: loading the byte into a fresh `unsigned` changed neither the
 * mask nor the cycle count.
 *
 * Same shape as bitwin16 above, without the complement its caller
 * folds in - reach for that one when the count is `$12 - b`, this one
 * when the table holds the count outright. */
static inline uint32_t lsr_l(uint32_t v, uint8_t count)
{
#ifdef __m68k__
    uint32_t r = v;

    __asm__("lsr.l %1,%0" : "+d"(r) : "d"(count));
    return r;
#else
    /* The instruction yields zero at 32 and above, where C makes the
     * shift undefined. No caller comes near it - $1CABA's counts are
     * table bytes between 0 and 21 - but the arms have to agree
     * wherever the ROM is defined, and saying so costs the host build
     * a compare it can fold. */
    return count < 32u ? v >> count : 0u;
#endif
}

/* muls.w: two words to a long. GCC emits it from
 * `(int32_t)(int16_t)a * (int32_t)(int16_t)b` MOST of the time, and the
 * asm arm is here because most is not all.
 *
 * WHERE IT STOPPED. sis_orient's renormalize multiplies a freshly
 * returned square root by three rose components that were computed
 * before the call, so they sit in callee-saved registers across it. GCC
 * loses track that their high halves are sign extensions and calls
 * __mulsi3 - three times, about 200 cycles each, on a routine that costs
 * 5,600. ATARI'S COMPILER HIT THE SAME WALL AND SAID SO: $1C3B2 reads
 * `movea.w d0,a0` and then `move.w a0,d0` before each of the three
 * `muls.w`, which is a word parked in an address register for no reason
 * other than to make the narrowing explicit again.
 *
 * Twenty-four multiplies across the image compiled to muls.w without
 * this, so the arm is a floor rather than a fix: it makes the helper
 * deliver the instruction its name promises in every context, which is
 * the whole of why cpuops.h exists. */
static inline int32_t muls_w(int16_t a, int16_t b)
{
#ifdef __m68k__
    /* The destination is read-write and the instruction takes its low
     * word, so sign-extending `a` into the long first is what makes the
     * product the full 32 bits. */
    int32_t p = a;

    __asm__("muls.w %1,%0" : "+d"(p) : "dmi"(b));
    return p;
#else
    return (int32_t)a * (int32_t)b;
#endif
}

/* mulu.w, the same thing unsigned, and it needs to be a function for the
 * reason the one above did not. Written INLINE as
 * `(uint32_t)t * (uint32_t)t` from two uint16_t locals, GCC emits
 * __mulsi3: the casts widen before the multiply and nothing tells it the
 * operands still fit in words. Passing them through a uint16_t parameter
 * does, and sis_orient's five of these then compile to mulu.w.
 *
 * $1C014 is where that showed up. Its ratio, its hypotenuse and its
 * speed are all `mulu.w` in the ROM - $1C108, $1C13E, $1C15C, $1C18E and
 * $1C1A0 - and one software multiply per call is 200-odd cycles on a
 * routine that costs 5,600. */
static inline uint32_t mulu_w(uint16_t a, uint16_t b)
{
    return (uint32_t)a * (uint32_t)b;
}

/* `neg.l` AND THEN THE SIGN TEST, which is how the ROM takes a magnitude
 * and is not what C's negation does. At $80000000 the instruction yields
 * $80000000 again; writing `-v` on a signed int is undefined there and
 * GCC acts on it, so the negation goes through unsigned.
 *
 * TWO ROUTINES INLINE THIS, $25E7C at $25E8C and $261BC at $261CA, and
 * both are ports here. It was drag_absl in actor.c until the second one
 * landed; keeping two copies would have been the ROM's own shape, but
 * this header is where a 68010 operation goes, and the object actor.c
 * compiles to is byte for byte the same either way. */
static inline uint32_t absl_l(uint32_t v)
{
    return ((int32_t)v < 0) ? (uint32_t)(0u - v) : v;
}

#endif /* SISYPHUS_CPUOPS_H */
