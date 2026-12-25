/* Host groups for $19A40, the type $0F spawn.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "birds.h"
#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"
#include "romcall.h"
#include "romdata.h"

/* THE EXTENT TABLE, WHICH ON A HOST CANNOT POINT AT THE REAL RECORDS.
 * $19AB2 reads a long out of $1F0BA and dereferences it, so the table
 * has to be inside the image; on the board its entries are $4019F8 and
 * up, which is sis_birdrec itself, but on a host sis_birdrec is an
 * ordinary global and SIS_OFF of it is a number no image contains.
 *
 * SO EACH RECORD IS STAGED TWICE, once as sis_birdrec[i] for the column
 * scan and once in the image for the rule to reach, and `live` below
 * writes both. That is not a weakness of the fixture: it is what lets
 * group E stage the two DIFFERENTLY and see which one the rule used.
 *
 * The image has to span $1F0BA, so it is the whole program's worth. */
#define IMAGE_LEN 0x20000
#define IMGREC_AT 0x100
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

static struct sis_bird_rec *imgrec(int i)
{
    return (struct sis_bird_rec *)(void *)
           &image[IMGREC_AT + (unsigned)i * SIS_BIRDREC_STRIDE];
}

static int n_19e42;
static const struct sis_bird_rec *last_19e42;
static int n_add;
static int32_t last_type;
static int32_t last_index;
static int n_sound;
static int32_t last_sound;

/* cppcheck-suppress constParameterPointer */
void sis_rom_19e42(struct sis_bird_rec *rec)
{
    n_19e42++;
    last_19e42 = rec;
}

void sis_mob_add(int32_t type, int32_t index)
{
    n_add++;
    last_type = type;
    last_index = index;
}

void sis_rom_158ac(int32_t sound)
{
    n_sound++;
    last_sound = sound;
}

static void wr32(uint32_t at, uint32_t v)
{
    image[at] = (uint8_t)(v >> 24);
    image[at + 1] = (uint8_t)(v >> 16);
    image[at + 2] = (uint8_t)(v >> 8);
    image[at + 3] = (uint8_t)v;
}

/* The table, pointing at the image's ten copies. */
static void stage_extab(void)
{
    int i;

    for (i = 0; i < SIS_BIRDREC_COUNT; i++)
        wr32(SIS_EXTAB_T0F_ADDR + (uint32_t)i * 4u,
             (uint32_t)(IMGREC_AT + (unsigned)i * SIS_BIRDREC_STRIDE));
}

static void reset(void)
{
    int i;

    memset(image, 0, sizeof image);
    memset(sis_birdrec, 0, sizeof sis_birdrec);
    sis_host_image = image;
    for (i = 0; i < SIS_BIRDREC_COUNT; i++)
        sis_birdrec[i].index = (uint8_t)(0xB0 + i);
    stage_extab();
    n_19e42 = 0;
    n_add = 0;
    n_sound = 0;
    last_type = -1;
    last_index = -1;
    last_sound = -1;
    last_19e42 = NULL;
}

/* A live record at a tile column and row, in both copies. */
static void live(int i, int8_t tx, int8_t ty)
{
    sis_birdrec[i].status = 1;
    sis_birdrec[i].pos_x.w.whole = (int16_t)(tx * 8);
    sis_birdrec[i].pos_y.w.whole = (int16_t)(ty * 8);
    imgrec(i)->status = 1;
    imgrec(i)->pos_x.w.whole = (int16_t)(tx * 8);
    imgrec(i)->pos_y.w.whole = (int16_t)(ty * 8);
}

static int live_count(void)
{
    int i;
    int n = 0;

    for (i = 0; i < SIS_BIRDREC_COUNT; i++)
        if (sis_birdrec[i].status == 1)
            n++;
    return n;
}

int main(void)
{
    const int8_t x0 = (int8_t)sis_birdspawn[0][0];
    const int8_t y0 = (int8_t)sis_birdspawn[0][1];

    /* ---- A: an empty board gets two records ------------------------ */
    {
        reset();
        sis_bird_spawn();

        /* A1: ONE PER PASS, so two in all. A port that placed one per
         * candidate would place ten. */
        assert(live_count() == 2);
        assert(n_19e42 == 2);
        assert(n_add == 2);
        assert(n_sound == 2);

        /* A2: THE FIRST IS AT THE FIRST CANDIDATE, tile center. Pass 0
         * consults nothing but the column scan, so this half is as
         * faithful here as on the board. */
        assert(sis_birdrec[0].pos_x.w.whole == (int16_t)(x0 * 8 + 4));
        assert(sis_birdrec[0].pos_y.w.whole == (int16_t)(y0 * 8 + 4));

        /* WHERE THE SECOND LANDS IS NOT ASSERTED, AND THE REASON IS
         * THE FIXTURE'S. Pass 1 finds pass 0's record in the column
         * and applies the distance rule, which reads the record
         * THROUGH THE EXTENT TABLE, and on a host that is the image
         * copy rather than the record the spawn just wrote. Nothing
         * can keep the copy in step from outside the call, so the
         * y the rule sees here is not the y the board's rule would
         * see, and an assertion on the second position would be
         * pinning this file's staging rather than Atari's choice.
         *
         * WHAT COVERS IT: group D stages the occupant in both copies
         * and pins the rule's boundary at 4 and its sign, which is the
         * decision that would place the second record. */

        /* A3: the fields a spawn sets. */
        assert(sis_birdrec[0].status == 1);
        assert(sis_birdrec[0].mode == 1);
        assert(sis_birdrec[0].ground.all == 0x3FD80000u);
        assert(sis_birdrec[0].vel_y.all == 0xFFFC0000u);
        assert(sis_birdrec[0].anim == SIS_BIRDANIM_ADDR);
        assert(sis_birdrec[0].unk_25 == 8);
        assert(sis_birdrec[0].unk_1b == 0);
        assert(sis_birdrec[0].unk_24 == 0);

        /* A4: THE DISPLAY LIST IS TOLD THE RECORD'S OWN INDEX, read
         * back out of the record and sign-extended from a byte: the
         * fixture seeds them from $B0 up, so record 1's reads as a
         * negative long. A port that passed the loop counter would
         * send 1. The sound goes with the candidate, which group D
         * pins where the candidate is known. */
        assert(last_type == 0x0F);
        assert(last_index == (int32_t)(int16_t)(int8_t)sis_birdrec[1].index);
        assert(last_index < 0);
    }

    /* ---- B: pass 0 will not use an occupied column ------------------ */
    {
        /* Every candidate column occupied: pass 0 can place nothing, so
         * only pass 1's single record appears. The occupants are put
         * far enough BELOW each candidate that pass 1's rule passes. */
        int c;

        reset();
        for (c = 0; c < SIS_BIRDSPAWN_COUNT; c++)
            live(c, (int8_t)sis_birdspawn[c][0],
                 (int8_t)(sis_birdspawn[c][1] - 10));

        sis_bird_spawn();
        assert(live_count() == SIS_BIRDSPAWN_COUNT + 1);
        assert(n_add == 1);
    }

    /* ---- C: two in a column shuts both passes out ------------------- */
    {
        int c;

        reset();
        for (c = 0; c < SIS_BIRDSPAWN_COUNT; c++) {
            live(c, (int8_t)sis_birdspawn[c][0],
                 (int8_t)(sis_birdspawn[c][1] - 10));
            live(c + 5, (int8_t)sis_birdspawn[c][0],
                 (int8_t)(sis_birdspawn[c][1] - 20));
        }

        sis_bird_spawn();

        /* C1: NOTHING PLACED, and nothing told. A budget that compared
         * against 2 rather than the pass number would place one. */
        assert(live_count() == 10);
        assert(n_add == 0);
        assert(n_19e42 == 0);
    }

    /* ---- D: the distance rule, and that it is SIGNED ---------------- */
    {
        /* One record in candidate 0's column, exactly 4 tiles above the
         * candidate: 4 is the boundary and it passes, so pass 1 uses
         * candidate 0. Every other candidate column is shut with two
         * records so nothing else can be chosen. */
        int c;

        reset();
        for (c = 1; c < SIS_BIRDSPAWN_COUNT; c++) {
            live(c, (int8_t)sis_birdspawn[c][0], 1);
            live(c + 5, (int8_t)sis_birdspawn[c][0], 2);
        }
        live(0, x0, (int8_t)(y0 - 4));
        sis_bird_spawn();
        assert(n_add == 1);
        /* SLOT 5, which is the only free one: the staging above fills
         * 0 through 4 and 6 through 9. */
        assert(sis_birdrec[5].pos_x.w.whole == (int16_t)(x0 * 8 + 4));

        /* AND THE SOUND IS CANDIDATE 0'S, which is knowable here
         * because every other candidate's column is shut. */
        assert(last_sound == (int32_t)sis_birdsound[0]);

        /* D1: THREE IS NOT ENOUGH. The same board one tile closer
         * places nothing, which is what makes the 4 above a boundary
         * rather than a sample. */
        reset();
        for (c = 1; c < SIS_BIRDSPAWN_COUNT; c++) {
            live(c, (int8_t)sis_birdspawn[c][0], 1);
            live(c + 5, (int8_t)sis_birdspawn[c][0], 2);
        }
        live(0, x0, (int8_t)(y0 - 3));
        sis_bird_spawn();
        assert(n_add == 0);

        /* D2: AND FOUR TILES THE OTHER WAY IS ALSO NOT ENOUGH. The
         * difference is negative, so a port taking an absolute
         * distance would place a record here and this would fail. That
         * is the group this whole block exists for. */
        reset();
        for (c = 1; c < SIS_BIRDSPAWN_COUNT; c++) {
            live(c, (int8_t)sis_birdspawn[c][0], 1);
            live(c + 5, (int8_t)sis_birdspawn[c][0], 2);
        }
        live(0, x0, (int8_t)(y0 + 4));
        sis_bird_spawn();
        assert(n_add == 0);

        /* D3: a long way the other way, still nothing. */
        reset();
        for (c = 1; c < SIS_BIRDSPAWN_COUNT; c++) {
            live(c, (int8_t)sis_birdspawn[c][0], 1);
            live(c + 5, (int8_t)sis_birdspawn[c][0], 2);
        }
        live(0, x0, (int8_t)(y0 + 40));
        sis_bird_spawn();
        assert(n_add == 0);
    }

    /* ---- E: the rule reads the EXTENT TABLE, not the array ---------- */
    {
        /* The occupant of candidate 0's column is record 0, three
         * tiles above, which fails the rule. Then its IMAGE copy alone
         * is moved forty tiles above, which passes it.
         *
         * A port that indexed sis_birdrec rather than following the
         * table reads the unmoved copy and still refuses, so this
         * group is the one that sees the ROM's indirection. The two
         * copies disagreeing is impossible on the board, which is
         * exactly why the board oracle cannot ask this question. */
        int c;

        reset();
        for (c = 1; c < SIS_BIRDSPAWN_COUNT; c++) {
            live(c, (int8_t)sis_birdspawn[c][0], 1);
            live(c + 5, (int8_t)sis_birdspawn[c][0], 2);
        }
        live(0, x0, (int8_t)(y0 - 3));
        imgrec(0)->pos_y.w.whole = (int16_t)((y0 - 40) * 8);

        sis_bird_spawn();
        assert(n_add == 1);
    }

    /* ---- F: a full array ends the routine --------------------------- */
    {
        /* Ten live records, none in any candidate column, so the
         * budget passes and the free-slot scan finds nothing. */
        int i;

        reset();
        for (i = 0; i < 10; i++)
            live(i, 1, 1);

        sis_bird_spawn();
        assert(n_add == 0);
        assert(n_19e42 == 0);

        /* F1: AND THE FIRST PASS'S RECORD IS STILL PLACED when there is
         * exactly one slot. The second pass then finds none and
         * returns, so the count goes to ten and not eleven. */
        reset();
        for (i = 1; i < 10; i++)
            live(i, 1, 1);
        sis_bird_spawn();
        assert(live_count() == 10);
        assert(n_add == 1);
    }

    /* ---- G: the slot chosen is the FIRST free one ------------------- */
    {
        int i;

        reset();
        for (i = 0; i < 10; i++)
            live(i, 1, 1);
        sis_birdrec[4].status = 0;

        sis_bird_spawn();
        assert(n_add == 1);
        assert(last_19e42 == &sis_birdrec[4]);
        assert(sis_birdrec[4].mode == 1);

        /* G1: A STATUS THAT IS NEITHER 0 NOR 1 COUNTS AS FREE, because
         * the ROM tests for exactly 1 at $19AD6. A port using `!= 0`
         * would walk past this record. */
        reset();
        for (i = 0; i < 10; i++)
            live(i, 1, 1);
        sis_birdrec[7].status = 2;
        sis_bird_spawn();
        assert(last_19e42 == &sis_birdrec[7]);
    }

    /* ---- H: the column scan tests the tile, not the position -------- */
    {
        /* A record anywhere in candidate 0's eight-pixel column
         * occupies it: at tile * 8 + 7 it is still the same tile. A
         * port comparing whole positions would see a different column
         * and let pass 0 spawn there. */
        int c;

        reset();
        for (c = 1; c < SIS_BIRDSPAWN_COUNT; c++) {
            live(c, (int8_t)sis_birdspawn[c][0], 1);
            live(c + 5, (int8_t)sis_birdspawn[c][0], 2);
        }
        /* Staged through `live` so BOTH copies carry the y the rule
         * reads, then nudged to the far end of the tile in both. */
        live(0, x0, (int8_t)(y0 - 3));
        sis_birdrec[0].pos_x.w.whole = (int16_t)(x0 * 8 + 7);
        imgrec(0)->pos_x.w.whole = (int16_t)(x0 * 8 + 7);

        sis_bird_spawn();
        assert(n_add == 0);
    }

    /* ---- I: the column scan tests for ONE, not for nonzero --------- */
    {
        /* A record with status 2 sitting in candidate 0's column: the
         * ROM's `cmpi.b #1` at $19A66 does not count it, so pass 0
         * still finds the column empty and spawns there.
         *
         * THE SAME EDIT IN TWO PLACES, and group G1 is the other: the
         * free-slot scan at $19AD6 is the same comparison and the same
         * mistake. A port could get one right and the other wrong, so
         * both are staged. */
        reset();
        live(0, x0, (int8_t)(y0 - 3));
        sis_birdrec[0].status = 2;
        imgrec(0)->status = 2;

        sis_bird_spawn();

        /* Pass 0 spawns into slot 0 itself, overwriting the status-2
         * record, because that record is also the first slot the free
         * scan calls free. */
        assert(n_add >= 1);
        assert(sis_birdrec[0].status == 1);
        assert(sis_birdrec[0].pos_x.w.whole == (int16_t)(x0 * 8 + 4));
    }

    printf("test_birds: ok\n");
    return 0;
}
