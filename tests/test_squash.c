/* $1924E, on the host: the two gates, the thresholds and the payout.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT A BOARD ROW CANNOT STAGE HERE. The routine fires on level 5 in
 * one band, and whether a window holds a creature three units away or
 * five is the recording's business: a row sees the distances the
 * playthrough happened to produce. The boundary is where a port goes
 * wrong, so the pairs at 3 against 4 and 4 against 5 are staged
 * deliberately, in both axes, for both thresholds.
 *
 * THE TWO SCORE ROUTINES ARE REAL HERE AND $194BA IS NOT. The first two
 * are ours and cheap; $194BA is still Atari's, so it counts its calls
 * and records the record it was handed, which is also how a case tells a
 * squash from a near miss without reading five fields.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "squash.h"

#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "score.h"
#include "sndcue.h"

static int n_194ba;
static struct sis_t789_rec *saw_194ba;
static int n_cue;
static int32_t cue[8];

void sis_rom_194ba(struct sis_t789_rec *rec)
{
    saw_194ba = rec;
    n_194ba++;
}

/* $28E3C comes with score.c, not with the squash: $28624 prints through
 * it and nothing here reaches that. Counted rather than left out, so a
 * case that somehow did print would say so. */
static int n_28e3c;

void sis_rom_28e3c(int32_t value, int32_t flags, int32_t col, int32_t row,
                   int32_t width, int32_t mode)
{
    (void)value;
    (void)flags;
    (void)col;
    (void)row;
    (void)width;
    (void)mode;
    n_28e3c++;
}

void sis_sound_request(int32_t id)
{
    if (n_cue < (int)(sizeof cue / sizeof cue[0]))
        cue[n_cue] = id;
    n_cue++;
}

/* Level 5, the right band, one live creature of the given kind at the
 * published point plus the offsets. Every other record is left dead, so
 * a squash that walked past its own index would show as a second call.
 */
static struct sis_player_rec *stage(uint8_t kind, int16_t dx, int16_t dy)
{
    struct sis_player_rec *p = &sis_slots[0];
    struct sis_t789_rec *t = &sis_t789rec[4];

    memset(sis_slots, 0, sizeof(sis_slots));
    memset(sis_t789rec, 0, sizeof(sis_t789rec));
    n_194ba = 0;
    saw_194ba = NULL;
    n_cue = 0;
    memset(cue, 0, sizeof cue);

    sis_level = 4;
    sis_snd_disable = 0;
    sis_pub_x = 0x40;
    sis_pub_y = 0x60;

    p->region = 1;
    p->bonus_units = 57;
    p->index = 0;
    p->score = 1000;

    t->status = 1;
    t->mode = 0;
    t->kind = kind;
    t->pos_x.w.whole = (int16_t)(sis_pub_x - dx);
    t->pos_y.w.whole = (int16_t)(sis_pub_y - dy);
    t->anim = 0xABCD;
    return p;
}

int main(void)
{
    /* ---- O: the two gates ------------------------------------------ */
    {
        uint16_t lv;

        /* O1: EVERY OTHER LEVEL DOES NOTHING. The word is zero based, so
         * the one level that squashes is 4 here and 5 on the screen. */
        for (lv = 0; lv < 6u; lv++) {
            struct sis_player_rec *p = stage(8, 0, 0);

            if (lv == 4u)
                continue;
            sis_level = lv;
            sis_t789_squash(p);
            assert(n_194ba == 0);
            assert(n_cue == 0);
            assert(sis_t789rec[4].mode == 0);
        }

        /* O2: AND SO DOES ANY REGION BUT 1. $19262 is an equality test
         * against 1: a port reading it as nonzero fires here. */
        {
            struct sis_player_rec *p = stage(8, 0, 0);

            p->region = 2;
            sis_t789_squash(p);
            assert(n_194ba == 0);

            p = stage(8, 0, 0);
            p->region = 0;
            sis_t789_squash(p);
            assert(n_194ba == 0);
        }
    }

    /* ---- P: the thresholds, from both sides ------------------------ */
    {
        /* P1: A TYPE 8 SQUASHES AT 3 AND NOT AT 4, in each axis and in
         * both directions. The ROM's `bls` makes the threshold strict,
         * so a port spelling it `<=` squashes a creature a full unit
         * further away and passes every other case in this file. */
        static const struct {
            int16_t dx;
            int16_t dy;
            int want;
        } near8[] = {
            { 0, 0, 1 },   { 3, 0, 1 },   { -3, 0, 1 },
            { 0, 3, 1 },   { 0, -3, 1 },  { 3, 3, 1 },
            { 4, 0, 0 },   { -4, 0, 0 },  { 0, 4, 0 },
            { 0, -4, 0 },  { 3, 4, 0 },   { 4, 3, 0 },
        };
        unsigned k;

        for (k = 0; k != sizeof near8 / sizeof near8[0]; k++) {
            struct sis_player_rec *p = stage(8, near8[k].dx, near8[k].dy);

            sis_t789_squash(p);
            assert(n_194ba == near8[k].want);
        }

        /* P2: A TYPE 7 GETS ONE UNIT MORE, which is the only thing its
         * kind changes about the test: 4 squashes where a type 8's 4
         * does not, and 5 does not. */
        {
            struct sis_player_rec *p = stage(7, 4, 4);

            sis_t789_squash(p);
            assert(n_194ba == 1);

            p = stage(7, 5, 0);
            sis_t789_squash(p);
            assert(n_194ba == 0);

            p = stage(7, 0, 5);
            sis_t789_squash(p);
            assert(n_194ba == 0);
        }

        /* P3: AND A TYPE 9 IS A TYPE 8 FOR THE THRESHOLD. Only 7 widens
         * it; reading the test as "not 8" would widen this one too. */
        {
            struct sis_player_rec *p = stage(9, 4, 0);

            sis_t789_squash(p);
            assert(n_194ba == 0);

            p = stage(9, 3, 0);
            sis_t789_squash(p);
            assert(n_194ba == 1);
        }
    }

    /* ---- Q: which creatures are even looked at --------------------- */
    {
        struct sis_player_rec *p = stage(8, 0, 0);

        /* Q1: A DEAD ONE IS SKIPPED. $19274 tests +$18 first, before any
         * distance is taken, so a creature at the marble's own point is
         * still passed over. */
        sis_t789rec[4].status = 0;
        sis_t789_squash(p);
        assert(n_194ba == 0);

        /* Q2: AND SO IS ONE ALREADY SQUASHED. Mode 2 is the flattened
         * state: without that test a squashed creature would be squashed
         * again every frame the marble sat on it, paying 500 points and
         * three seconds each time. */
        p = stage(8, 0, 0);
        sis_t789rec[4].mode = 2;
        sis_t789_squash(p);
        assert(n_194ba == 0);
        assert(p->bonus_units == 57);

        /* Q3: ALL NINE ARE WALKED. One live creature in the last slot is
         * found, which a loop bounded at eight would miss. */
        p = stage(8, 0, 0);
        memset(sis_t789rec, 0, sizeof(sis_t789rec));
        sis_t789rec[8].status = 1;
        sis_t789rec[8].kind = 8;
        sis_t789rec[8].pos_x.w.whole = sis_pub_x;
        sis_t789rec[8].pos_y.w.whole = sis_pub_y;
        sis_t789_squash(p);
        assert(n_194ba == 1);
        assert(saw_194ba == &sis_t789rec[8]);

        /* Q4: AND MORE THAN ONE CAN GO IN A CALL. The ROM has no break:
         * two creatures on the same point are both squashed, and both
         * are paid for. */
        p = stage(8, 0, 0);
        sis_t789rec[5] = sis_t789rec[4];
        sis_t789_squash(p);
        assert(n_194ba == 2);
        assert(p->bonus_units == 57 + 6);
        assert(p->score == 1000 + 1000);
    }

    /* ---- R: what a squash pays ------------------------------------- */
    {
        struct sis_player_rec *p = stage(9, 1, 1);

        sis_t789_squash(p);

        /* R1: THE CREATURE STOPS. Mode 2, both velocity longs cleared,
         * and the fold called with this very record. */
        assert(sis_t789rec[4].mode == 2);
        assert(rd_be32(&sis_t789rec[4].res_00[0]) == 0);
        assert(rd_be32(&sis_t789rec[4].res_00[4]) == 0);
        assert(saw_194ba == &sis_t789rec[4]);

        /* R2: THE KIND PICKS THE SPLAT AND THE CUE. A 9 gets $21EFE and
         * cue $5C. */
        assert(sis_t789rec[4].anim == 0x21EFEu);
        assert(n_cue == 1 && cue[0] == 0x5C);

        /* R3: THE PLAYER GETS THREE SECONDS AND 500 POINTS, through the
         * two score routines rather than by writing the fields: the
         * award also sets the banner, which is why $285B0 is linked in
         * and not stubbed. */
        assert(p->bonus_units == 60);
        assert(p->score == 1500);
        assert(p->flag_d8 == 1);

        /* R4: A 7 GETS THE OTHER PAIR. */
        p = stage(7, 1, 1);
        sis_t789_squash(p);
        assert(sis_t789rec[4].anim == 0x21F7Au);
        assert(n_cue == 1 && cue[0] == 0x5B);

        /* R5: AND AN 8 GETS A CUE AND KEEPS ITS FRAME. There is no
         * third arm: $1933A falls through to the cue with no store, so
         * the frame staged above survives. A port that gave 8 a splat
         * of its own would fail here and nowhere else. */
        p = stage(8, 1, 1);
        sis_t789_squash(p);
        assert(sis_t789rec[4].anim == 0xABCDu);
        assert(n_cue == 1 && cue[0] == 0x5A);
    }

    /* NOTHING PRINTED. The squash asks for score through $28608, which
     * only sets the request bit; the print is $28624's, and no case
     * above calls it. */
    assert(n_28e3c == 0);

    printf("test_squash: ok\n");
    return 0;
}
