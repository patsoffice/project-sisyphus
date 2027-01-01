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

#if defined(__m68k__) && defined(SIS_ROM3)
/* src/slapswitch.S, placed by rom3.ld at the org they were proven at.
 * ROM3 CANNOT USE ATARI'S OWN ROUTINE and the reason is structural, not
 * a preference: see the note on sis_bank_write_at below. Each fragment
 * needs an ARMED chip and leaves its bank PENDING, the same contract
 * $2FF40 has. */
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
 * THE ROUTINE AND ITS ADDRESS ARE ONE ARTIFACT, which is the whole of
 * why this looks the way it does. Selecting a bank takes the chip
 * through three states, and Atari's thirty bytes supply them like this:
 *
 *   fetch of $2FF5A   active    -> alt-valid    its OWN penultimate
 *                                               instruction, prefetched
 *   read  of $87A28   alt-valid -> alt-select   through A1
 *   write of $87A48+n alt-select-> alt-commit   through A2
 *
 * THE FIRST STEP IS A PREFETCH OF THE ROUTINE ITSELF. $2FF5A is the only
 * address in a 30-frame window that takes the chip to alt-valid, and
 * nothing reaches it but the fetch of `movea.l A0,A2`. Move the thirty
 * bytes anywhere else and the other two steps still run, against a chip
 * that never entered the chain: measured 2027-01-01 with this routine at
 * $2ECD4, where slapstic-trace found ZERO alt-valid, alt-select and
 * alt-commit moves against stock's 24 of each, and 41 bank changes
 * against stock's 27. So there is no better location. There is one
 * location, and sys1.ld pins it.
 *
 * ASSEMBLY, AND FOR THE SAME REASON sis_bank_read IS. The chip decodes
 * instruction fetches as well as data accesses, so what this routine
 * does is a function of its nine instructions AND of where they sit. A C
 * port is free to reorder the two `lea`s or to reach the window from a
 * different instruction boundary, and on 2026-12-29 one did: it
 * reproduced project-sisyphus-z83d's address error at $818B9 exactly.
 * The nine instructions below are Atari's, in Atari's order, and
 * assemble to the same 30 bytes $2FF40 holds in the genuine image.
 *
 * A2 IS SAVED IN A0 AND PUT BACK, which is Atari's own first and last
 * instruction and not an artifact of this being C. It is why a2 is NOT
 * in the clobber list: the asm leaves it as it found it, and naming it
 * would buy a redundant save and restore in GCC's prologue. a0 and a1
 * are call-clobbered under the m68k ABI, so those are free.
 *
 * THE ARGUMENT COMES OFF THE STACK, not through a constraint. $2FF42
 * reads the LOW WORD of the caller's long at 6(SP) and the high word is
 * never looked at, so a caller leaving rubbish above it still selects
 * the same bank. Taking `n` as an operand would let GCC widen or move
 * the load and cost the byte-identity the placement depends on: the
 * prefetch only lands on $2FF5A if every instruction before it is the
 * length Atari made it.
 *
 * ROM3 KEEPS THE FOUR GENERATED FRAGMENTS, because tools/substitute.py
 * writes a six-byte entry JMP over $2FF40 itself and ROM3's code lives
 * in the $48000 socket. It cannot put anything at $2FF40, so it cannot
 * use the prefetch, so it needs the relocatable form: four constant-bank
 * copies that perform all three steps with explicit data accesses, at an
 * org whose NOP padding keeps their own prefetches off the matchers.
 * That is what 796 bytes buys and what the cartridge no longer pays.
 *
 * WHAT IT IS NOT IS A TRANSACTION. It needs the chip ALREADY ARMED and
 * leaves its bank PENDING: the caller owns the arm and the commit, as
 * $2BC5C does. From an unarmed chip it does nothing, which is what
 * Atari's copy does there too: sis_paint_rows reaches it once a round
 * with the chip idle.
 *
 * THE C AT THE FOOT IS THE HOST ARM AND THE REFERENCE READING. It says
 * what the nine instructions mean in terms of the two cells, which is
 * what a host test can check and what a reader should compare the asm
 * against. It is NOT reachable on the board and must not be made so. */
#if defined(__m68k__) && !defined(SIS_ROM3)
__attribute__((section(".slapstic_at")))
#endif
void sis_bank_write_at(int32_t n)
{
#if defined(__m68k__) && !defined(SIS_ROM3)
    (void)n;
    __asm__ volatile(
        /* $2FF40: A2 is callee-saved, so Atari parks it in A0. */
        "       movea.l %%a2,%%a0\n\t"
        /* $2FF42: the LOW WORD of the long argument. */
        "       move.w  6(%%sp),%%d0\n\t"
        /* $2FF46, $2FF4C: the source and the selector base. */
        "       lea     %c0,%%a1\n\t"
        "       lea     %c1,%%a2\n\t"
        /* $2FF52: twice the index, a WORD add, so $8000 up wraps. */
        "       add.w   %%d0,%%d0\n\t"
        /* $2FF54: (d8,An,Xn.W) SIGN-EXTENDS the doubled index, so an
         * argument above $3FFF indexes below the selector base. THE
         * PREFETCH OF THIS FOUR-BYTE INSTRUCTION REACHES $2FF5A, which
         * is the step that arms the chip. */
        "       lea     (0,%%a2,%%d0.w),%%a2\n\t"
        /* $2FF58: one instruction, so the read is ordered before the
         * write by the chip as well as by the C. */
        "       move.w  (%%a1),(%%a2)\n\t"
        /* $2FF5A: A2 back, and the address the prefetch above had to
         * land on. Deleting this instruction would not just leak A2, it
         * would stop the routine selecting anything. */
        "       movea.l %%a0,%%a2"
        :
        : "i"(SIS_SLAP_SRC_ADDR), "i"(SIS_SLAP_SEL_ADDR)
        : "d0", "a0", "a1", "cc", "memory");
#elif defined(__m68k__)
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
    bank_copy((uint32_t)(int32_t)(int16_t)((uint16_t)n * 2u));
#else
    bank_copy((uint32_t)(int32_t)(int16_t)((uint16_t)n * 2u));
#endif
}
