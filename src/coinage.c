/* The attract mode's coinage line.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "coinage.h"

#include <stdint.h>

#include "bios.h"
#include "biosabi.h"
#include "cpuops.h"
#include "membus.h"
#include "memmap.h"
#include "recmap.h"
#include "textdesc.h"
#include "score.h"

#ifndef __m68k__ /* host witness only: see bios.h */
struct bios_blit sis_coin_blit;
#endif

/* The glyphs of one fraction, or three spaces. The ROM writes these
 * three bytes at a time through six arms of an if-chain, and the arms
 * differ only in what they write: $28328, $2833E, $28352, $28366 and
 * $2837A for the five fractions, $28388 for the blank. A table reads as
 * what is on screen; the chain reads as six copies of a `move.b`. */
static const char *fraction_for(int16_t twelfths)
{
    switch (twelfths) {
    case 3:
        return "1/4";
    case 4:
        return "1/3";
    case 6:
        return "1/2";
    case 8:
        return "2/3";
    case 9:
        return "3/4";
    default:
        return "   ";
    }
}

/* $28232, tagged for tools/audit.py (FUN_00028232).
 *
 * ONE CALL PER FRAME OF ATTRACT STATE 1, from $11170. $1101E calls it
 * unconditionally in that state, after the page timer's own housekeeping
 * and before the step that cycles sis_attract_page, so the line is
 * redrawn on every page and every frame one is showing.
 *
 * THE DIM IS A SUBTRACTION, not a mode. $2824A compares sis_attract_page
 * with 2 and carries $2000 or 0 through the whole routine in D2: every
 * blit priority is $3400 minus it, and the two rules at $1800 are
 * skipped entirely rather than dimmed. Page 2 therefore draws the text
 * at $1400 with no underscores under it.
 *
 * THE DIVIDE READS ITS WORD TWICE in the ROM, at $282CE and $282DC, and
 * divides it twice as well: once for the quotient and once for the
 * remainder, which $282E8 takes out of the high half. One read and one
 * divide here. Nothing writes sis_snd_timer from an interrupt - its
 * three writers are $1474C, $14880 and $1101E's own state 2 - so the
 * second read could not answer differently, and the remainder follows
 * from the quotient because divs.w truncates toward zero. */
void sis_coin_line(void)
{
    const int16_t dim = (sis_attract_page == 2) ? 0x2000 : 0;
    const uint16_t front = (uint16_t)(0x3400 - dim);
    /* $28268 adds one to the setting before scaling it, which is what
     * gives free play's -1 an entry of its own at the foot of both
     * tables. The ROM's multiply by four was the long index; an array
     * subscript is that same arithmetic, so only the add survives. */
    const int16_t slot = (int16_t)(sis_coinmode + 1);
    int16_t whole;
    int16_t twelfths;
    uint32_t buf;
    const char *frac;

    if (dim == 0) {
        bios_stage_blit(&sis_coin_blit, BIOS_BLIT_WORDS,
                        SIS_OFF(sis_coinrule[slot]), 0x1800u);
    }
    bios_stage_blit(&sis_coin_blit, BIOS_BLIT_WORDS,
                    SIS_OFF(sis_cointext[slot]), front);

    /* $2829E: free play has no bonus to announce, and the whole second
     * line goes with it. */
    if (sis_coinmode == -1) {
        return;
    }

    if (dim == 0) {
        bios_stage_blit(&sis_coin_blit, BIOS_BLIT_WORDS,
                        SIS_OFF(&sis_creditsrule[0]), 0x1800u);
    }
    bios_stage_blit(&sis_coin_blit, BIOS_BLIT_WORDS,
                    SIS_OFF(sis_creditsline), front);

    whole = divs_w(sis_snd_timer, 12);
    twelfths = (int16_t)(sis_snd_timer - (int16_t)(whole * 12));

    sis_num_print((int32_t)whole, 0, 0x21, 0x1C, 2, (int32_t)front);

    /* $28316 reads the pointer the descriptor carries and writes five
     * bytes through it: a leading space, the fraction, a terminator. */
    buf = sis_coindesc.text;
    frac = fraction_for(twelfths);
    *SIS_AT(buf) = ' ';
    *SIS_AT(buf + 1u) = (uint8_t)frac[0];
    *SIS_AT(buf + 2u) = (uint8_t)frac[1];
    *SIS_AT(buf + 3u) = (uint8_t)frac[2];
    *SIS_AT(buf + 4u) = 0;

    bios_desc(SIS_COINDESC_ADDR, 0x23, 0x1C);
    bios_stage_blit(&sis_coin_blit, BIOS_BLIT_WORDS, SIS_COINDESC_ADDR,
                    front);
}
