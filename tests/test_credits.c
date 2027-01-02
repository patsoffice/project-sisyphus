/* test_credits.c - $11654's branch structure, on the host.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "credits.h"

#include "bios.h"
#include "membus.h"
#include "memmap.h"
#include "pace.h"
#include "recmap.h"
#include "textdesc.h"

/* The address space, for the descriptor table. The six registration
 * tables are typed cells and are cleared by name in reset(). */
#define IMAGE_LEN 0x402000
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* The paced delay, stubbed and counted. On the board it spins on
 * frames; here all that matters is how many times it was asked and for
 * how long, which is what the two groups' interleaving rests on. */
static int n_hold;
static int32_t hold_frames[8];

void sis_frame_hold(int32_t frames)
{
    if (n_hold < 8) {
        hold_frames[n_hold] = frames;
    }
    ++n_hold;
}

static void reset(int16_t page, int16_t timer)
{
    sis_host_image = image;
    memset(sis_blitslot, 0, sizeof sis_blitslot);
    memset(sis_blitflag, 0, sizeof sis_blitflag);
    memset(sis_blitdest, 0, sizeof sis_blitdest);
    memset(sis_blitattr, 0, sizeof sis_blitattr);
    memset(sis_blitzero, 0, sizeof sis_blitzero);
    memset(sis_blitlive, 0, sizeof sis_blitlive);
    memset(&sis_credit_blits, 0, sizeof sis_credit_blits);
    n_hold = 0;
    sis_attract_page = page;
    sis_snd_timer = timer;
    sis_snd_state = 0x5Au;
}

int main(void)
{
    /* ---- A: the two headers every path sends ----------------------- */
    {
        /* A0: page 0 has no bias, so BOTH headers go out and the second
         * one's destination is the unbiased $3000. The first group then
         * runs on a timer of -1, which is five requests in all: two
         * headers and three registrations, each of which stages a
         * request of its own. */
        reset(0, -1);
        sis_credits_page();
        assert(sis_credit_blits.n == 5u);
        assert(sis_snd_state == 2u);
        assert(n_hold == 2);
        assert(hold_frames[0] == 10);
        assert(hold_frames[1] == 10);
    }
    {
        /* A1: PAGE 2 SENDS ONE HEADER, NOT A SHIFTED ONE. $11680
         * branches past the first call entirely, so the count drops by
         * one rather than the destination moving. */
        reset(2, -1);
        sis_credits_page();
        assert(sis_credit_blits.n == 4u);
        assert(sis_snd_state == 2u);
    }

    /* ---- B: the page-3 stop ---------------------------------------- */
    {
        /* B0: page 3 returns after the headers, so two requests go out
         * and the flavor byte keeps its sentinel. A port that tested
         * the bias here instead of the page would send one header. */
        reset(3, -1);
        sis_credits_page();
        assert(sis_credit_blits.n == 2u);
        assert(sis_snd_state == 0x5Au);
        assert(n_hold == 0);
    }

    /* ---- C: the window that picks the group ------------------------ */
    {
        /* C0: -1 EXACTLY takes the first group, and it is singled out
         * before the range test. */
        reset(0, -1);
        sis_credits_page();
        assert(sis_snd_state == 2u);
    }
    {
        /* C1: -2 is not, and falls through to the second group's lower
         * bound, which drops it. Every other negative goes the same
         * way, which is why this is the pair that separates "negative"
         * from "-1". */
        reset(0, -2);
        sis_credits_page();
        assert(sis_snd_state == 0x5Au);
        assert(sis_credit_blits.n == 2u);
    }
    {
        /* C2: $18 is the first group's lower bound and $17 the second
         * group's upper, so the two are adjacent with no gap and no
         * overlap. */
        reset(0, 0x18);
        sis_credits_page();
        assert(sis_snd_state == 2u);

        reset(0, 0x17);
        sis_credits_page();
        assert(sis_snd_state == 1u);
    }
    {
        /* C3: $0C is the second group's lower bound and $0B is below
         * it, where neither group runs. */
        reset(0, 0x0C);
        sis_credits_page();
        assert(sis_snd_state == 1u);

        reset(0, 0x0B);
        sis_credits_page();
        assert(sis_snd_state == 0x5Au);
        assert(n_hold == 0);
    }
    {
        /* C4: and zero, which is what the byte holds at boot, takes
         * neither. */
        reset(0, 0);
        sis_credits_page();
        assert(sis_snd_state == 0x5Au);
    }

    /* ---- D: what the registration leaves behind -------------------- */
    {
        /* D0: THREE SLOTS ARE TAKEN, one per registration, and the
         * fourth is still free. bios_register answers 1 for each, so a
         * port that registered the same descriptor three times would
         * leave two slots free and fail here. */
        reset(0, -1);
        sis_credits_page();
        assert(sis_blitflag[0] == 2u);
        assert(sis_blitflag[1] == 2u);
        assert(sis_blitflag[2] == 2u);
        assert(sis_blitflag[3] == 0u);
        /* D1: and the three descriptors are the first group's, in
         * order. */
        assert(sis_blitslot[0] == SIS_OFF(&sis_push12start[0]));
        assert(sis_blitslot[1] == SIS_OFF(&sis_push12start[1]));
        assert(sis_blitslot[2] == SIS_OFF(&sis_push12start[2]));
        /* D2: with the unbiased destinations and the one attribute. */
        assert(sis_blitdest[0] == 0x3800u);
        assert(sis_blitdest[1] == 0x3000u);
        assert(sis_blitdest[2] == 0x3C00u);
        assert(sis_blitattr[0] == 0x1Eu);
    }
    {
        /* D3: THE BIAS MOVES THE DESTINATIONS, by $2000 each, which is
         * the one place page 2 differs from page 0 beyond the dropped
         * header. */
        reset(2, -1);
        sis_credits_page();
        assert(sis_blitdest[0] == 0x1800u);
        assert(sis_blitdest[1] == 0x1000u);
        assert(sis_blitdest[2] == 0x1C00u);
    }
    {
        /* D4: the second group's descriptors are a different three. */
        reset(0, 0x0C);
        sis_credits_page();
        assert(sis_blitslot[0] == SIS_OFF(&sis_push1start[0]));
        assert(sis_blitslot[1] == SIS_OFF(&sis_push1start[1]));
        assert(sis_blitslot[2] == SIS_OFF(&sis_push1start[2]));
    }

    printf("test_credits: ok\n");
    return 0;
}
