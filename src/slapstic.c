/* THE SLAPSTIC WINDOW HELPERS. See src/slapstic.h for why they are not
 * in src/sysctl.c with $2BC5C, which is the fourth routine that drives
 * this window. */
#include "slapstic.h"

#include "membus.h"
#include "memmap.h"

#ifndef __m68k__
/* THE INDEX, for the host arm only: the board arm is the ROM's own
 * instruction and does this in the addressing mode.
 *
 * $2FFC4 reads the LOW WORD of the long argument. $2FFCE shifts the
 * whole long left five, so bits leaving the low word land in the high
 * one and are then dropped: what survives is `(n << 5)` truncated to
 * sixteen bits. $2FFD0's (d8,An,Xn.W) mode SIGN-EXTENDS that word, so
 * an argument from $400 to $7FF indexes BELOW sis_slap_table and $800
 * wraps to zero. Every cast below is one of those three steps. */
static uint32_t bank_index(int32_t n)
{
    const uint16_t shifted = (uint16_t)((uint32_t)(uint16_t)n << 5u);

    return (uint32_t)((int32_t)SIS_SLAP_TABLE_ADDR + (int32_t)(int16_t)shifted);
}
#endif

/* $2FFB8 (FUN_0002ffb8): touch the window, read the bank table's word
 * at 32 times the argument, and put the caller's status register back.
 *
 * ASSEMBLY, AND NOT FOR CYCLES. D0 IS AN OUTPUT even though no C
 * caller reads it, because $2FFB8 still has callers in Atari's ROM and
 * what they see has to be what Atari's code left. The ROM's `asl.l
 * #5,D0` shifts a LONG whose high word is the CALLER'S leftover -
 * $2FFC4 writes only the low word, and so does the window read before
 * it - so the word above the answer is a function of the caller's own
 * D0, which C cannot see and cannot reproduce. A C port that returns
 * the table word leaves the argument's high word there instead.
 *
 * SO THE REGISTER EFFECTS ARE PART OF THE CONTRACT, not just the two
 * accesses, and the way to hold them is the ROM's eight instructions.
 * The asm takes no C operands but the two addresses, so GCC emits
 * nothing around it: the function is byte-identical to $2FFB8. */
void sis_bank_read(int32_t n)
{
#ifdef __m68k__
    (void)n;
    __asm__ volatile(
        /* $2FFB8, $2FFBA: the caller's level, then masked. */
        "       move.w  %%sr,%%d1\n\t"
        "       move.w  #0x2700,%%sr\n\t"
        /* $2FFBE: the window. The ROM throws the value into D0 and
         * then throws it away - the access is the command. */
        "       move.w  %c0,%%d0\n\t"
        /* $2FFC4: the LOW WORD of the long argument, over the top of
         * that, which leaves the caller's high word in place. */
        "       move.w  6(%%sp),%%d0\n\t"
        "       lea     %c1,%%a0\n\t"
        /* $2FFCE: a LONG shift, so bits leave the low word. */
        "       asl.l   #5,%%d0\n\t"
        /* $2FFD0: (d8,An,Xn.W) sign-extends, so $400 up reads below
         * the table and $800 wraps. */
        "       move.w  (0,%%a0,%%d0.w),%%d0\n\t"
        "       move.w  %%d1,%%sr"
        :
        : "i"(SIS_SLAP_WINDOW_ADDR), "i"(SIS_SLAP_TABLE_ADDR)
        : "d0", "d1", "a0", "cc", "memory");
#else
    at_rd16_io(SIS_SLAP_WINDOW_ADDR);
    at_rd16_io(bank_index(n));
#endif
}

/* The shared half of the pair: read sis_slap_src and write it to
 * sis_slap_sel plus `off`. ONE INSTRUCTION IN THE ROM, `move.w
 * (A1),(A2)`, so the read happens first; here the write's value is the
 * read's result, and that dependency is what keeps the order. */
static void bank_copy(uint32_t off)
{
    at_put16(SIS_SLAP_SEL_ADDR + off, at_u16(SIS_SLAP_SRC_ADDR));
}

/* $2FF28 (FUN_0002ff28): the copy with no index. */
void sis_bank_write(int32_t n)
{
    /* $2FF2A loads the argument and $2FF28 never uses it. */
    (void)n;
    bank_copy(0u);
}

#ifdef __m68k__
/* src/slapswitch.S, placed by rom3.ld at the org they were proven at.
 * Each needs an ARMED chip and leaves its bank PENDING: the caller's
 * own next window access commits it. */
void sis_slap_sel0(void);
void sis_slap_sel1(void);
void sis_slap_sel2(void);
void sis_slap_sel3(void);
#endif

/* $2FF40 (FUN_0002ff40): the copy WITH the index, one step inside its
 * caller's transaction rather than a transaction of its own. $2FF52
 * doubles the argument's low word with `add.w` and $2FF54's `lea
 * (0,A2,D0.W)` sign-extends it.
 *
 * ON THE BOARD THIS IS PROVEN ASSEMBLY, NOT THIS C. The chip decodes
 * instruction fetches, and Atari relies on it: slapstic-trace shows
 * 2FF54@2FF5A active -> alt-valid, the prefetch of $2FF5A arming the
 * chip from inside this very routine. Relocating the code as C loses
 * that arm and adds a prefetch of its own somewhere the matchers can
 * see, which on 2026-12-29 reproduced project-sisyphus-z83d's address
 * error at $818B9 exactly. src/slapswitch.S carries the four
 * selectors with their prefetches proven clear.
 *
 * FOUR COVER IT because the index is two bits: $2BC5C passes
 * `(flags & $0C) >> 2` and sis_paint_rows passes sis_access_idx_arg,
 * whose six per-level words at $239A0 read 0, 1, 1, 1, 1, 1 and whose
 * sibling at $239AC reads 1, 2, 2, 3, 3, 0. The arithmetic path below
 * keeps the ROM's semantics total for anything else rather than
 * masking it away, and nothing reaches it. */
void sis_bank_write_at(int32_t n)
{
#ifdef __m68k__
    switch ((uint32_t)n & 0xFFFFu) {
    case 0u:
        sis_slap_sel0();
        return;
    case 1u:
        sis_slap_sel1();
        return;
    case 2u:
        sis_slap_sel2();
        return;
    case 3u:
        sis_slap_sel3();
        return;
    default:
        break;
    }
#endif
    bank_copy((uint32_t)(int32_t)(int16_t)((uint16_t)n * 2u));
}
