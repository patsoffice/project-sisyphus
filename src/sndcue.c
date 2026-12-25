/* The sound cue helpers above $158AC: $15884, the pair.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "sndcue.h"

#include "memmap.h"
#include "recmap.h"
#include "romcall.h"

/* $15884, tagged for tools/audit.py (FUN_00015884).
 *
 * TWO CUES, THE SECOND ONE CONDITIONAL. $3A always, then $3B unless the
 * level word at $400394 holds 2. Eighteen call sites reach it, from the
 * marble worker's destroy path to the attract and high-score screens,
 * and what the cues MEAN is not visible from this side of the board:
 * $158AC hands the number to the BIOS at $23C and the 6502 decides.
 * The port says what the 68010 says and no more.
 *
 * THE COMPARISON IS A WORD, and the register is the constant: $15892 is
 * `cmp.w ($400394).l,D0` with 2 in D0, so it is the LEVEL that is
 * tested against 2 rather than the other way round. The difference does
 * not show in the branch, both being equality, but it does show in what
 * the port reads: a byte test here would pass on level $102.
 */
void sis_15884(void)
{
    sis_rom_158ac(0x3A);
    if (sis_level != 2u) {
        sis_rom_158ac(0x3B);
    }
}
