/* $11654, the credits page's blitter requests.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A FILE OF ITS OWN, for the reason src/attractseq.c states about
 * $11452: that routine is this one's sibling, page 2's setup against
 * this page's, and putting the two together would make any host test of
 * either link the other's eight callees and the stubs they want.
 */

#include "credits.h"

#include <stdint.h>

#include "bios.h"
#include "biosabi.h"
#include "memmap.h"
#include "membus.h"
#include "pace.h"
#include "recmap.h"
#include "textdesc.h"

#ifndef __m68k__ /* host witness only: see bios.h */
struct bios_blit sis_credit_blits;
#endif

/* THE SIX TABLES $2A24 REGISTERS INTO, named from the map rather than
 * from the comment in bios.h that used to be their only record. Only
 * the host arm of bios_register reads them: on the cartridge the BIOS
 * does both halves itself and this struct goes unread, which is why it
 * costs nothing to name them properly. */
static const struct bios_reg sis_credit_reg = {
    SIS_BLITSLOT_ADDR,
    SIS_BLITFLAG_ADDR,
    SIS_BLITDEST_ADDR,
    SIS_BLITATTR_ADDR,
    SIS_BLITZERO_ADDR,
    SIS_BLITLIVE_ADDR
};

/* $11654, tagged for tools/audit.py (FUN_00011654).
 *
 * TWO HEADERS AND THEN ONE GROUP OF THREE, OR NEITHER. The page's own
 * two lines go out first, then the sis_snd_timer word picks between two
 * groups of three descriptors, or shuts the routine before either.
 *
 * THE BIAS IS A WORD AND IT IS SUBTRACTED AS A LONG. $1166C compares
 * sis_attract_page against 2 and $11674 loads $2000 when it matches;
 * every destination below is then a long constant less that bias, sign
 * extended through $1169C's `ext.l`. With the bias at zero the first
 * header is skipped outright, which is the one place the two readings
 * of "bias" and "page 2" are not interchangeable: $11680 branches on
 * the BIAS, not on the page.
 *
 * SIS_SND_TIMER IS READ AS A WORD, four times, and the port reads it
 * four times too. $116BE, $116C6, $11738 and $11740 each load it from
 * memory rather than keeping it in a register, and a vblank between two
 * of those loads would see a different value: caching it in a local
 * would be a change of behavior and not a tidying.
 *
 * THE SECOND WINDOW TEST CANNOT FIRE. $11736 reaches only when $116C8's
 * `bgt` found $18 greater than the timer, so the timer is already $17 or
 * below, and $11740's `ble` against $18 then tests whether $18 is at or
 * below a value known to be under it. It is written out anyway because
 * it is what the ROM does and because the four reads above are the
 * reason: between those two loads the word can change, and then the test
 * that cannot fire does. A port that dropped it would differ from the
 * ROM exactly when an interrupt lands in that window.
 *
 * ONE BYTE IS WRITTEN, sis_snd_state, and it is the only state this
 * routine leaves behind: 2 for the first group, 1 for the second, and
 * untouched when neither runs.
 *
 * THE BIAS CANNOT BE SEEN ON THE FIRST HEADER, which is worth saying
 * because it looks like an omission. $11682 pushes a bare $1800 while
 * every other destination has the bias taken off it, and writing
 * `0x1800 - bias` there instead passes diff_11654's seventy-seven
 * vectors on both images: the guard above only lets that call happen
 * when the bias is zero, so the two spellings cannot differ. The ROM's
 * is kept.
 *
 * 1.21x, 5485 cycles against 4529, planted with sis_snd_timer armed to
 * $0B so neither group's frame waits are in the measurement. THE GAP IS
 * THE BIOS SHIM AND NOT THIS CODE. Two calls go out through
 * bios_perform, which biosabi.h measures at about 440 cycles each for
 * the ten registers it saves and restores on a C caller's behalf, and
 * 880 of the 956 extra cycles are those two. The inline bios_perform0
 * cannot take them: it stops at zero arguments, for the reason that
 * header gives. A page's setup runs once, so this is a cost in the
 * right place. */
void sis_credits_page(void)
{
    int32_t bias;

    /* $1166A-$1167E. */
    bias = sis_attract_page == 2 ? 0x2000 : 0;

    /* $11680-$11692: skipped when the bias is set, not when the page
     * is. */
    if (bias == 0) {
        bios_stage_blit(&sis_credit_blits, BIOS_BLIT_WORDS,
                        SIS_OFF(&sis_copyline[0]), 0x1800u);
    }

    /* $11694-$116AE. */
    bios_stage_blit(&sis_credit_blits, BIOS_BLIT_WORDS,
                    SIS_OFF(&sis_copyline[1]),
                    (uint16_t)(0x3000 - bias));

    /* $116B0-$116B8. */
    if (sis_attract_page == 3) {
        return;
    }

    /* $116BC-$116C8: the first group runs when the timer is -1 or at
     * $18 and above. */
    if (sis_snd_timer == -1 || sis_snd_timer >= 0x18) {
        (void)bios_register(&sis_credit_reg, &sis_credit_blits,
                            SIS_OFF(&sis_push12start[0]),
                            (uint16_t)(0x3800 - bias), 0x1Eu);
        sis_frame_hold(10);
        (void)bios_register(&sis_credit_reg, &sis_credit_blits,
                            SIS_OFF(&sis_push12start[1]),
                            (uint16_t)(0x3000 - bias), 0x1Eu);
        sis_frame_hold(10);
        (void)bios_register(&sis_credit_reg, &sis_credit_blits,
                            SIS_OFF(&sis_push12start[2]),
                            (uint16_t)(0x3C00 - bias), 0x1Eu);
        sis_snd_state = 2u;
        return;
    }

    /* $11736-$11742, the window the paragraph above describes. */
    if (sis_snd_timer < 0x0C) {
        return;
    }
    if (sis_snd_timer >= 0x18) {
        return;
    }

    /* $11746 onward, the second group. */
    (void)bios_register(&sis_credit_reg, &sis_credit_blits,
                        SIS_OFF(&sis_push1start[0]),
                        (uint16_t)(0x3800 - bias), 0x1Eu);
    sis_frame_hold(10);
    (void)bios_register(&sis_credit_reg, &sis_credit_blits,
                        SIS_OFF(&sis_push1start[1]),
                        (uint16_t)(0x3000 - bias), 0x1Eu);
    sis_frame_hold(10);
    (void)bios_register(&sis_credit_reg, &sis_credit_blits,
                        SIS_OFF(&sis_push1start[2]),
                        (uint16_t)(0x3C00 - bias), 0x1Eu);
    sis_snd_state = 1u;
}
