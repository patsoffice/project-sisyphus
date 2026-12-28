/* test_hud.c - $18A1E's projection and $189E2's walk over the HUD
 * records, on the host.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "hud.h"

#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"

/* WHAT THE PROJECTION SHOULD ANSWER, written out from the ROM's
 * instructions rather than from the port: the column is the published
 * pair's difference plus $88, the row is the third word plus the camera
 * total's low half plus $54, less the pair's arithmetic mean. Keeping
 * it here in whole-number C and not as a call into the port is the
 * whole point of the group below. */
static uint32_t want_pack(int16_t x, int16_t y, int16_t z, int16_t bias)
{
    int16_t col = (int16_t)(y - x + 0x88);
    int16_t mean = (int16_t)(((int32_t)x + (int32_t)y) >> 1);
    int16_t row = (int16_t)((int16_t)(z + bias + 0x54) - mean);

    return ((uint32_t)(uint16_t)col << 16) | (uint32_t)(uint16_t)row;
}

static void reset(void)
{
    memset(sis_hudrec, 0, sizeof sis_hudrec);
    sis_level = 0;
    sis_nslots = 2;
    sis_camtotal = 0;
    sis_pub_x = 0;
    sis_pub_y = 0;
}

int main(void)
{
    /* ---- A: the style byte ----------------------------------------- */
    {
        /* A0: $FF IS IDLE AND NOTHING ELSE IS. $18A32 compares the byte
         * against -1 for equality, so $80 and $7F both act: a port that
         * read it as a sign test would skip $80 and pass A1 while
         * failing here. */
        reset();
        sis_hudrec[0].style = 0xFF;
        sis_hudrec[0].screen.all = 0x5A5A5A5Au;
        sis_hud_project(&sis_hudrec[0]);
        assert(sis_hudrec[0].screen.all == 0x5A5A5A5Au);
        assert(sis_pub_x == 0 && sis_pub_y == 0);

        /* A1: $80 acts. */
        reset();
        sis_hudrec[0].style = 0x80;
        sis_hudrec[0].x = 0x40;
        sis_hudrec[0].y = 0x60;
        sis_hud_project(&sis_hudrec[0]);
        assert(sis_hudrec[0].screen.all == want_pack(0x40, 0x60, 0, 0));

        /* A2: and so does $7F, which brackets $80 from the other side. */
        reset();
        sis_hudrec[0].style = 0x7F;
        sis_hudrec[0].x = 0x40;
        sis_hudrec[0].y = 0x60;
        sis_hud_project(&sis_hudrec[0]);
        assert(sis_hudrec[0].screen.all == want_pack(0x40, 0x60, 0, 0));
    }

    /* ---- B: what the projection publishes --------------------------- */
    {
        /* B0: THE RECORD'S FIRST TWO WORDS REACH THE PUBLISHED CELLS,
         * and in that order. Every read below the two stores comes back
         * out of the cells rather than the record, so swapping them
         * swaps the whole projection. */
        reset();
        sis_hudrec[0].x = 0x111;
        sis_hudrec[0].y = 0x222;
        sis_hud_project(&sis_hudrec[0]);
        assert(sis_pub_x == 0x111);
        assert(sis_pub_y == 0x222);
    }

    /* ---- C: the arithmetic ------------------------------------------ */
    {
        static const int16_t xs[] = {0, 0x40, -0x40, 0x7F, -1, 0x200};
        static const int16_t ys[] = {0, 0x60, -0x20, -0x7F, 0, 0x100};
        static const int16_t zs[] = {0, 0x10, 0, 0x33, -3, 0x80};
        static const int16_t bs[] = {0, 0x40, 0, -0x10, 0, 0x100};
        unsigned k;

        /* C0: SIX TRIPLES, EACH AGAINST THE SHAPE SPELLED OUT ABOVE.
         * The negative rows are what matter: the mean is an ARITHMETIC
         * shift, so an odd negative sum rounds towards minus infinity
         * and a logical shift answers something about 32768 away. */
        for (k = 0; k < sizeof xs / sizeof xs[0]; k++) {
            reset();
            sis_camtotal = bs[k];
            sis_hudrec[0].x = xs[k];
            sis_hudrec[0].y = ys[k];
            sis_hudrec[0].z = zs[k];
            sis_hud_project(&sis_hudrec[0]);
            assert(sis_hudrec[0].screen.all
                   == want_pack(xs[k], ys[k], zs[k], bs[k]));
        }

        /* C1: ONLY THE CAMERA TOTAL'S LOW HALF IS READ. $18A4C is a
         * `move.w` at $40097E, two bytes into the long, so a high half
         * of anything at all leaves the answer alone. */
        reset();
        sis_camtotal = (int32_t)0x12340040;
        sis_hudrec[0].x = 0x40;
        sis_hudrec[0].y = 0x60;
        sis_hud_project(&sis_hudrec[0]);
        assert(sis_hudrec[0].screen.all == want_pack(0x40, 0x60, 0, 0x40));
    }

    /* ---- D: the walk ------------------------------------------------ */
    {
        /* D0: THE LEVEL GATE IS A WORD TEST. A level of zero walks; a
         * level of $0100, whose low byte is zero, must not. */
        reset();
        sis_hudrec[0].screen.all = 0x5A5A5A5Au;
        sis_hudrec[1].screen.all = 0x5A5A5A5Au;
        sis_level = 0x0100;
        sis_hud_project_all();
        assert(sis_hudrec[0].screen.all == 0x5A5A5A5Au);
        assert(sis_hudrec[1].screen.all == 0x5A5A5A5Au);

        /* D1: AND EVERY OTHER LEVEL IS SHUT. */
        {
            unsigned k;

            for (k = 1; k < 8; k++) {
                reset();
                sis_level = (uint16_t)k;
                sis_hudrec[0].screen.all = 0x5A5A5A5Au;
                sis_hud_project_all();
                assert(sis_hudrec[0].screen.all == 0x5A5A5A5Au);
            }
        }

        /* D2: A COUNT OF ZERO VISITS NOTHING, which is the difference
         * between $189E2's `bra` to its test and the do-while
         * sis_marble_walk takes: a do-while would project record 0
         * here. */
        reset();
        sis_nslots = 0;
        sis_hudrec[0].screen.all = 0x5A5A5A5Au;
        sis_hud_project_all();
        assert(sis_hudrec[0].screen.all == 0x5A5A5A5Au);

        /* D3: A COUNT OF ONE VISITS THE FIRST RECORD ONLY. */
        reset();
        sis_nslots = 1;
        sis_hudrec[0].x = 0x40;
        sis_hudrec[0].y = 0x60;
        sis_hudrec[1].screen.all = 0x5A5A5A5Au;
        sis_hud_project_all();
        assert(sis_hudrec[0].screen.all == want_pack(0x40, 0x60, 0, 0));
        assert(sis_hudrec[1].screen.all == 0x5A5A5A5Au);

        /* D4: AND A COUNT OF TWO VISITS BOTH, on the struct's stride.
         * The two records carry different triples, so a doubled or
         * halved stride lands one of them on the other's answer. */
        reset();
        sis_hudrec[0].x = 0x40;
        sis_hudrec[0].y = 0x60;
        sis_hudrec[1].x = 0x100;
        sis_hudrec[1].y = 0x180;
        sis_hudrec[1].z = 0x20;
        sis_hud_project_all();
        assert(sis_hudrec[0].screen.all == want_pack(0x40, 0x60, 0, 0));
        assert(sis_hudrec[1].screen.all == want_pack(0x100, 0x180, 0x20, 0));

        /* D5: THE LAST RECORD WALKED IS WHAT THE PUBLISHED CELLS HOLD
         * AFTERWARDS, because each call overwrites them. That is what
         * diff_189e2 reads to tell the stride from the count, and it is
         * pinned here so the differential's reading is not the only
         * statement of it. */
        assert(sis_pub_x == 0x100);
        assert(sis_pub_y == 0x180);
    }

    printf("test_hud: ok\n");
    return 0;
}
