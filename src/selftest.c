/* $1ACE0, the cartridge's ROM self-test.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "selftest.h"

#include "membus.h"
#include "memmap.h"
#include "slapstic.h"
#include "sysctl.h"

/* $1ACE0, tagged for tools/audit.py (FUN_0001ace0).
 *
 * THE BIOS CALLS THIS, and src/crt0.S's .selftest_hook section is how
 * it arrives: at $3DEA the BIOS tests $10054 for a $4EF9 opcode and,
 * finding one, jsr's through it and acts on D0. The real cartridge
 * puts `jmp $1ACE0` there and reaches it at frame 27.
 *
 * FOUR PASSES OVER THE BANKED WINDOW, one byte of sum between them,
 * and the answer is 1 only when that byte comes out $FB. The outer
 * counter is also the bank number: $1ACEC pushes it to $2FFB8 before
 * each pass, so pass n sums bank n and summing one bank four times
 * would give a plausible byte too. diff_1ace0.rhai's J0 is what pins
 * the numbering.
 *
 * THE GAP IS THE POINT. The sum covers $080004-$08007B and
 * $0800E4-$081FFF and skips $08007C-$0800E3 between them, which is
 * where sis_slap_table sits: reading the bank select would move the
 * FSM and change the bank out from under the pass that is reading it.
 * Everything summed here is ordinary ROM behind the PAL, which is why
 * at_b and not at_rd16_io - the result is used, so nothing is deleted,
 * and no address in either range is a command.
 *
 * COUNTS CONFIRMED ON THE BOARD. disasm slapstic-trace over 600
 * attract frames reports 480 reads from $1AD0A and 31856 from $1AD2A,
 * which are (124 - 4) * 4 and (8192 - 228) * 4 exactly.
 */
int sis_board_selftest(void)
{
    uint8_t sum = 0;

    for (int16_t bank = 0; bank < 4; bank++) {
        sis_bank_read(bank);

        /* $1ACF8: the pet comes first, then the byte. */
        for (int16_t i = 4; i < 124; i++) {
            sis_watchdog_pet();
            sum = (uint8_t)(sum + at_b(SIS_SLAP_WINDOW_ADDR + (uint32_t)i));
        }
        for (int16_t i = 228; i < 8192; i++) {
            sis_watchdog_pet();
            sum = (uint8_t)(sum + at_b(SIS_SLAP_WINDOW_ADDR + (uint32_t)i));
        }
    }

    /* $1AD3C: zero-extended to a long before the compare. */
    return (uint32_t)sum == 0xFBu ? 1 : 0;
}
