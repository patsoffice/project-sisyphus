/* The frame pacing: $28DEA, which waits for the next vblank.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "pace.h"

#include "membus.h"
#include "memmap.h"
#include "recmap.h"

/* $28DEA, tagged for tools/audit.py (FUN_00028dea).
 *
 * THE GAME'S FRAME PACING, four instructions long: clear the vblank
 * tick, spin until the interrupt puts it back, then bump the
 * heartbeat. Everything that draws a screen without playing the game -
 * the bonus countdown, the high score entry, the attract text - paces
 * itself by calling this.
 *
 * THE SPIN'S READ IS VOLATILE OR THE GAME HANGS. sis_tick is written
 * by the vblank handler and by nothing this function can see, so a
 * compiler is entitled to read it once and branch on that for ever;
 * at_b_live is at_b with the one qualifier that forbids it. The map's
 * own row for the cell says the same thing, which is where this was
 * written down before anything read it.
 *
 * THE BUMP IS NOT A PRIVATE COUNTER. $28788 compares sis_heartbeat's
 * first two bytes and reboots the board through the deadman after 21
 * frames with no change, so a pacer that counted anywhere else would
 * pass every test here and reset the machine in about a third of a
 * second.
 *
 * WHAT CHECKS IT: check-sub, whose $28DEA row pairs 60 live calls and
 * catches a dropped spin, and check-phosphor, which replays a
 * recording through the substituted image. There is no host group, and
 * the reason is the routine rather than an omission - a spin that only
 * an interrupt ends cannot terminate on a host, so a group could only
 * call it after staging something the port does not read. One failure
 * mode here is a hang rather than a red line, which is worth knowing
 * when a gate stops reporting: look here first.
 */
void sis_frame_wait(void)
{
    at_putb(SIS_TICK_ADDR, 0);

    while (at_b_live(SIS_TICK_ADDR) == 0u) {
        /* $28DF0 and $28DF6, which is the whole loop. */
    }

    sis_heartbeat[0]++;
}
