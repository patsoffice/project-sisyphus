/* The alpha layer: $28C7E, which clears it a cell at a time through the
 * BIOS, and $16E8E, which clears a 36-word band of each row.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdint.h>

#include "bios.h"     /* bios_vaddr, which models the BIOS $224 thunk */
#include "display_alpha.h"
#include "membus.h"   /* SIS_AT and wr_be16 */
#include "romcall.h"

/* $28C7E, tagged for tools/audit.py (FUN_00028C7E).
 *
 * ONE BIOS CALL PER CELL, 1920 of them for the usual argument. $28C84
 * shifts the row left six into a cell index, 64 cells to a row, and the
 * loop runs that index up to $780 with a `clr.l` and the index pushed at
 * each step. $21E lands at $383A, which is four instructions and a
 * single `move.w` into $A03000 plus twice the index.
 *
 * ITS ARGUMENT IS ALWAYS ZERO. All five call sites are `clr.l -(SP)`
 * followed by the `jsr`: $18ACA, $1A268, $1A29A, $11442 and $113A8. So
 * the ROM only ever asks for the whole layer, and $113A8 and $11442 ask
 * for it immediately after $28580, which has just had the BIOS clear it
 * at $31D0. A differential has to plant the other rows itself; an A/B
 * row cannot see them at all, which is in the note on this routine in
 * tests/phosphor/routines.rhai.
 *
 * $28C9C COMPARES FOR INEQUALITY AND NOT FOR ORDER, so a row above 30
 * does not clear nothing: the index starts past $780, misses it going
 * up, and writes 64K words through the BIOS before the counter wraps
 * back to it. The routine trusts its caller, and the port keeps the
 * `!=` rather than tidying it into a `<`: the difference is reachable
 * from any caller that computes a row, which is why it is written down
 * rather than fixed. */
/* THE SIGN EXTENSION IS NOT COVERED AND CANNOT BE. $28C8E's `ext.l`
 * only differs from a zero extension when the index is negative, which
 * needs a row of 512 or more: the shift puts that at $8000. Every such
 * row is in the runaway range above, so the only vector that could tell
 * the two apart is one no test will run. The teeth list carries it as
 * passing, which is the honest entry - it is the extension the ROM
 * writes, kept because it is what the ROM writes. */
void sis_alpha_clear(int32_t row)
{
    int16_t i = (int16_t)((uint16_t)(uint32_t)row << 6);

    while (i != 0x780) {
        /* $28C8E sign-extends the word index before pushing it. */
        sis_rom_21e((int32_t)i, 0);
        i = (int16_t)(i + 1);
    }
}

/* $16E8E, tagged for tools/audit.py (FUN_00016e8e).
 *
 * THE MESSAGE BAND: 36 words from column 3 of every row from the
 * argument up to but not including 30. Where sis_alpha_clear above
 * spends one BIOS call per CELL, this one spends one per ROW and then
 * walks the words itself, which is the whole difference between them.
 *
 * $224 IS NOT CALLED. The thunk lands at $37E4 and bios_vaddr models
 * it, the same way every other caller of that helper in this tree does
 * - so the port computes the address where the ROM fetches it. The
 * words written are identical; the `jsr` is not, which is why
 * check-cycles reads this one faster than Atari's rather than level.
 *
 * THE ROW IS A BYTE AND THE LOOP EXITS ON EQUALITY, like $28C9C's.
 * $16E90 reads the argument's low WORD and $16E94 keeps only its low
 * BYTE, and $16EBC compares that byte. So a start of 30 clears nothing
 * at all, and a start of 31 does not clear nothing either: it misses 30
 * going up, wraps through $FF to 0, and clears 255 rows. The `!=` is
 * kept rather than tidied into a `<` for the reason $28C7E's note gives
 * - the difference is reachable from any caller that computes a row.
 *
 * SIGNED WHERE IT REACHES THE HELPER. $16E98 through $16E9C are
 * `move.b`, `ext.w`, `ext.l`, so the byte is SIGN-extended before being
 * pushed, which is what (int8_t) spells here. It matters only for rows
 * above $7F, every one of which is inside the runaway range above. */
void sis_alpha_clear_rows(int32_t from)
{
    uint8_t row = (uint8_t)(uint32_t)from;

    while (row != 0x1Eu) {
        /* $16EA0 pushes the column as a long through `pea (3).w`. */
        uint8_t *at = SIS_AT(bios_vaddr(3, (int8_t)row));
        uint32_t k = 0x24u;

        /* $16EB0: clear first, then count, so the test at $16EB4 runs
         * after the write and the row gets all 36 words.
         *
         * ASSEMBLY, FOR `clr.w (A0)+` AND NOTHING ELSE. bios_vaddr
         * answers in D0 and GCC will not spend one `movea.l` a row to
         * walk from an address register: every C spelling of this loop
         * came out as `clr.w (0,A0,D0.l)`, the address recomputed every
         * word, which is the indexed-mode cost membus.h's own note
         * names. At this argument that is 936 words, and
         * check-cycles-planted read the C at 1.32x - ROM 37831, ours
         * 50023 - against 0.87x and 33279 for the three instructions
         * below.
         *
         * FIVE SPELLINGS DID NOT MOVE IT: the ROM's own byte counter to
         * $24, a uint32_t address with at_put16, SIS_REG pinning the
         * cursor to a0, a pointer bound making the cursor the induction
         * variable, and an empty `asm("" : "+a"(at))` - which did get
         * the base into A0 and then indexed off D0 anyway.
         *
         * THE COUNTER IS A LONG DOWN-COUNT where $16EB2 counts a byte
         * up and $16EB4 compares it, which is one instruction fewer an
         * iteration. 36 either way, and the ROM's byte cannot wrap at
         * 36, so the only difference is the cycle count, and it is in
         * our favor. The host arm below is the same loop in C, where
         * none of this matters. */
#ifdef __m68k__
        __asm__ volatile(
            "1:     clr.w   (%0)+\n\t"
            "       subq.l  #1,%1\n\t"
            "       bne     1b"
            : "+a"(at), "+d"(k)
            :
            : "cc", "memory");
#else
        do {
            wr_be16(at, 0u);
            at += 2;
            k--;
        } while (k != 0u);
#endif

        row = (uint8_t)(row + 1u);
    }
}
