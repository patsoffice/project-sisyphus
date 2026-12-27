/* The alpha layer: $28C7E, which clears it a row at a time through the
 * BIOS.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdint.h>

#include "display_alpha.h"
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
