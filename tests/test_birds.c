/* Host groups for $19A40, the type $0F spawn.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "birds.h"
#include "heightfield.h"
#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"
#include "rng.h"
#include "romcall.h"
#include "romdata.h"
#include "sight.h"
#include "sndcue.h"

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
 * The image has to span $1F0BA and the three animation scripts at
 * $224CA, $224D6 and $224E2, which the tick steps through and reads
 * the terminator of, so it is the whole program's worth and then
 * some. SHRINKING IT BACK to $20000 fails group K4 on a read past the
 * end rather than quietly: $224D6 is outside that. */
#define IMAGE_LEN 0x23000
#define IMGREC_AT 0x100
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

static struct sis_bird_rec *imgrec(int i)
{
    return (struct sis_bird_rec *)(void *)
           &image[IMGREC_AT + (unsigned)i * SIS_BIRDREC_STRIDE];
}

/* THE COUNTER MOVED DOWN A LEVEL. It used to count calls into Atari's
 * $19E42; that routine is sis_bird_project in birds.c now and this file
 * links it, so what the spawn groups watch is the sight walk the
 * projection reaches, $264AA, and the projection's own writes. Nothing
 * else in birds.c calls $264AA, so a nonzero count here is still the
 * spawn having projected a record. */
static int n_19e42;
static const struct sis_bird_rec *last_19e42;
static int16_t last_sight_mode;
static int n_add;
static int32_t last_type;
static int32_t last_index;
static int n_sound;
static int32_t last_sound;

/* cppcheck-suppress constParameterPointer */
void sis_sight(struct sis_mob_head *rec, int16_t mode)
{
    n_19e42++;
    last_19e42 = (const struct sis_bird_rec *)(const void *)rec;
    last_sight_mode = mode;
}

void sis_mob_add(int32_t type, int32_t index)
{
    n_add++;
    last_type = type;
    last_index = index;
}

/* $158AC ANSWERS NOW, and the answer is what $117B2's coin
 * path branches on. Nothing in this file reads it, so the
 * stub gives the suppressed path's 0. */
int32_t sis_sound_request(int32_t sound)
{
    n_sound++;
    last_sound = sound;
    return 0;
}

/* THE TICK'S FOUR OTHER CALLEES, all stubbed for the same reason the
 * display list is: what group K is about is the state machine in
 * $19BAA, and a real ground interpolation would need a staged terrain
 * grid to answer anything. Stubbing sis_ground is also the only way to
 * ASK for a burst, since the burst is a comparison against its answer.
 *
 * sis_rand IS STUBBED RATHER THAN LINKED, which src/rng.c's own group
 * is the reason for: a forced sequence is what lets K7 pin the two
 * countdowns to a known value, and tests/test_rng.c already walks the
 * real generator. */
static int n_remove;
static int32_t last_remove_type;
static int32_t last_remove_index;
static int n_rand;
static int32_t last_bound;
static int16_t stub_rand;
static int n_pub;
static const void *last_pub;
static int n_ground;
static uint32_t stub_ground;

void sis_mob_remove(int32_t type, int32_t index)
{
    n_remove++;
    last_remove_type = type;
    last_remove_index = index;
}

int16_t sis_rand(int32_t bound)
{
    n_rand++;
    last_bound = bound;
    return stub_rand;
}

/* cppcheck-suppress constParameterPointer */
void sis_publish_point(const struct sis_player_rec *rec)
{
    n_pub++;
    last_pub = (const void *)rec;
}

uint32_t sis_ground(int32_t rebuild)
{
    n_ground++;
    (void)rebuild;
    return stub_ground;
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
    /* AND A CURSOR EACH, because a record the game runs always has one:
     * $18D1E plants a script when it spawns a bird and the step reads
     * through the cursor on the frame after. A zeroed cursor used to
     * mean image address 0, which read as harmlessly as anything else;
     * it is a null pointer now, and no bird ever carries one. */
    for (i = 0; i < SIS_BIRDREC_COUNT; i++) {
        sis_birdrec[i].index = (uint8_t)(0xB0 + i);
        sis_birdrec[i].anim = sis_birdflap;
    }
    stage_extab();
    n_19e42 = 0;
    n_add = 0;
    n_sound = 0;
    last_type = -1;
    last_index = -1;
    last_sound = -1;
    last_19e42 = NULL;
    n_remove = 0;
    last_remove_type = -1;
    last_remove_index = -1;
    n_rand = 0;
    last_bound = -1;
    stub_rand = 0;
    n_pub = 0;
    last_pub = NULL;
    n_ground = 0;
    /* BELOW EVERY RECORD'S GROUND, so nothing bursts unless a group
     * asks for it: the burst arm needs this ABOVE the record's own
     * stored height. */
    stub_ground = 0;
    sis_camtotal = 0;
    sis_level = 4;
    sis_planter_gate[0] = 0;
    sis_ram_010 = 1;
}

/* One live record set up to tick: mode 0, a rate of 4 so the script
 * does not step on the first call, and a ground of zero. */
static struct sis_bird_rec *ticker(int i)
{
    struct sis_bird_rec *rec = &sis_birdrec[i];

    rec->status = 1;
    rec->mode = 0;
    rec->unk_24 = 0;
    rec->unk_25 = 4;
    rec->vel_y.all = 0xFFFE0000u;
    rec->ground.all = 0;
    rec->anim = sis_birdflap;
    return rec;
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

/* HOW THE SPAWN GROUPS SEE THE PROJECTION now that it is ours and not a
 * stub: $19E42 writes the screen pair, which reset() leaves zero and
 * which no other part of the spawn touches. The column alone is $88
 * plus a difference, so a projected record cannot read back as zero
 * unless the row cancels it exactly, and no candidate's does. */
static int projected_count(void)
{
    int i;
    int n = 0;

    for (i = 0; i < SIS_BIRDREC_COUNT; i++)
        if (sis_birdrec[i].screen.all != 0)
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
        assert(projected_count() == 2);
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
        assert(sis_birdrec[0].anim == sis_birdanim);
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
        assert(projected_count() == 0);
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

    /* ---- E: the extent table IS the array, and far enough passes ---- */
    {
        /* THIS GROUP USED TO ASK A QUESTION THAT NO LONGER HAS AN ANSWER.
         * sis_extab_t0f was read out of Atari's bytes, so the port could
         * either follow it or index sis_birdrec, and the two were told
         * apart by planting copies that disagreed - a state impossible
         * on the board, which is why no board oracle could ask it.
         *
         * OUR OWN .rodata CARRIES THE TABLE NOW, one &sis_birdrec[i] per
         * entry, checked entry by entry against the cartridge's longs by
         * tools/romdata.py. Following it and indexing the array are the
         * same operation, so the divergent copy the old group planted is
         * unreachable by any correct port. What survives is the
         * invariant that made it unreachable, and the half of the rule
         * the D groups above do not reach: FAR ENOUGH ABOVE PASSES. D1
         * has three tiles refusing and D3 has forty the other way
         * refusing, so without this nothing here places a record on the
         * strength of the distance at all. */
        int c;

        for (c = 0; c < SIS_BIRDREC_COUNT; c++)
            assert(sis_extab_t0f[c] == &sis_birdrec[c]);

        reset();
        for (c = 1; c < SIS_BIRDSPAWN_COUNT; c++) {
            live(c, (int8_t)sis_birdspawn[c][0], 1);
            live(c + 5, (int8_t)sis_birdspawn[c][0], 2);
        }
        live(0, x0, (int8_t)(y0 - 40));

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
        assert(projected_count() == 0);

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
        assert(projected_count() == 1);
        assert(sis_birdrec[4].screen.all != 0);
        assert(sis_birdrec[4].mode == 1);

        /* G1: A STATUS THAT IS NEITHER 0 NOR 1 COUNTS AS FREE, because
         * the ROM tests for exactly 1 at $19AD6. A port using `!= 0`
         * would walk past this record. */
        reset();
        for (i = 0; i < 10; i++)
            live(i, 1, 1);
        sis_birdrec[7].status = 2;
        sis_bird_spawn();
        assert(projected_count() == 1);
        assert(sis_birdrec[7].screen.all != 0);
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

    /* ---- J: the projection, $19E42, on its own ---------------------- */
    {
        struct sis_bird_rec *rec = &sis_birdrec[0];

        /* J1: THE PAIR IS $1B9CC'S ARITHMETIC. x $100, y $180 and a
         * height of $20 with sis_camtotal at $10 gives a column of
         * $180 - $100 + $88 and a row of $10 + $20 + $54 - $140. Both
         * halves are asserted, so swapping them fails, and so does
         * dropping either constant. */
        reset();
        sis_camtotal = 0x10;
        rec->pos_x.w.whole = 0x100;
        rec->pos_y.w.whole = 0x180;
        rec->ground.w.whole = 0x20;
        sis_bird_project(rec);
        assert(rec->screen.w.col == (int16_t)(0x180 - 0x100 + 0x88));
        assert(rec->screen.w.row == (int16_t)(0x10 + 0x20 + 0x54 - 0x140));

        /* J2: AND IT PUBLISHES THE AXES, which is the part the sight
         * walk reads rather than the record. */
        assert(sis_pub_x == 0x100);
        assert(sis_pub_y == 0x180);

        /* J3: THE HALF IS TAKEN ON A LONG AND KEEPS ITS SIGN. $7000 and
         * $7800 sum to $E800, which is negative as a word: halving the
         * truncated word would subtract $F400 and move the row UP by
         * three thousand pixels instead of down. */
        reset();
        sis_camtotal = 0;
        rec->pos_x.w.whole = 0x7000;
        rec->pos_y.w.whole = 0x7800;
        sis_bird_project(rec);
        assert(rec->screen.w.row == (int16_t)(0x54 - 0x7400));

        /* J4: OUTSIDE THE THREE COLUMNS THE TRIPLES ARE CLEARED and the
         * sight walk is not entered. All three, and a port clearing one
         * or walking the wrong stride leaves one set. */
        reset();
        rec->sight[0].first = 0x1111;
        rec->sight[1].first = 0x2222;
        rec->sight[2].first = 0x3333;
        rec->sight[1].off_x = 0x4444;
        rec->pos_x.w.whole = 0x30 * 8;
        rec->pos_y.w.whole = 0x40 * 8;
        sis_bird_project(rec);
        assert(n_19e42 == 0);
        assert(rec->sight[0].first == 0);
        assert(rec->sight[1].first == 0);
        assert(rec->sight[2].first == 0);

        /* J5: AND ONLY THE FIRST WORD OF EACH, which is all $264F6
         * clears. A port clearing the whole triple wipes this. */
        assert(rec->sight[1].off_x == 0x4444);

        /* J6: THE THREE COLUMNS, each over the row bound, reach the
         * sight walk with mode 3 and leave the triples alone. */
        {
            const int8_t cols[3] = { 0x29, 0x31, 0x39 };
            int k;

            for (k = 0; k < 3; k++) {
                reset();
                rec->sight[0].first = 0x1111;
                rec->pos_x.w.whole = (int16_t)(cols[k] * 8);
                rec->pos_y.w.whole = 0x34 * 8;
                sis_bird_project(rec);
                assert(n_19e42 == 1);
                assert(last_19e42 == rec);
                assert(last_sight_mode == 3);
                assert(rec->sight[0].first == 0x1111);
            }
        }

        /* J7: THE COLUMN BETWEEN TWO OF THEM IS NOT ONE. $2D is inside
         * the span and fails, so the test is three values and not a
         * range. */
        reset();
        rec->pos_x.w.whole = 0x2D * 8;
        rec->pos_y.w.whole = 0x34 * 8;
        sis_bird_project(rec);
        assert(n_19e42 == 0);

        /* J8: THE ROW BOUND IS $34 AND INCLUSIVE. One tile short of it
         * clears instead, which is the edit $19ED2's `blt` makes: a
         * port writing `>` rather than `>=` fails exactly here. */
        reset();
        rec->pos_x.w.whole = 0x31 * 8;
        rec->pos_y.w.whole = 0x33 * 8;
        sis_bird_project(rec);
        assert(n_19e42 == 0);

        /* J9: AND IT IS SIGNED. A row of $50 tiles is $280, whose byte
         * after the shift is $50 and positive, so it passes; a row of
         * $90 tiles shifts to $90, which is NEGATIVE as a byte and
         * fails. An unsigned comparison would accept it. */
        reset();
        rec->pos_x.w.whole = 0x31 * 8;
        rec->pos_y.w.whole = 0x50 * 8;
        sis_bird_project(rec);
        assert(n_19e42 == 1);

        reset();
        rec->pos_x.w.whole = 0x31 * 8;
        rec->pos_y.w.whole = (int16_t)(0x90 * 8);
        sis_bird_project(rec);
        assert(n_19e42 == 0);

        /* J10: THE COLUMN TEST IS ON A BYTE TOO. Tile column $129 is
         * $948 pixels in, and its low byte after the shift is $29, so
         * the ROM accepts it: the `cmpi.b` compares what is left after
         * the truncation and a port comparing words would reject it. */
        reset();
        rec->pos_x.w.whole = (int16_t)(0x129 * 8);
        rec->pos_y.w.whole = 0x34 * 8;
        sis_bird_project(rec);
        assert(n_19e42 == 1);
    }

    /* ---- K: $19BAA, the per-frame walk ---------------------------- */
    {
        struct sis_bird_rec *rec;

        /* K1: THE LEVEL WORD HOLDS THE WHOLE TYPE. $19BB0 returns on
         * anything but 4, so a live record on level 1 is not even
         * counted up. Name the edit: drop the test and the counter
         * moves. */
        reset();
        sis_level = 1;
        rec = ticker(0);
        sis_bird_tick();
        assert(rec->unk_24 == 0);
        assert(n_19e42 == 0);

        /* K2: THE SPAWN GATE AND THE FRAME MASK ARE SEPARATE. The
         * spawn is real code here, and what it does when it runs is
         * place records; live_count is how this sees it. */
        reset();
        sis_planter_gate[0] = 0;
        sis_ram_010 = 8;        /* a multiple of 8 */
        sis_bird_tick();
        assert(live_count() == 0);

        reset();
        sis_planter_gate[0] = 1;
        sis_ram_010 = 9;        /* not a multiple of 8 */
        sis_bird_tick();
        assert(live_count() == 0);

        reset();
        sis_planter_gate[0] = 1;
        sis_ram_010 = 8;
        sis_bird_tick();
        assert(live_count() > 0);

        /* K3: THE RATE IS A COUNTDOWN TO THE NEXT SCRIPT ENTRY, and
         * the comparison is `unk_25 <= unk_24` AFTER the increment, so
         * a rate of 4 steps on the fourth call and not the fifth. */
        reset();
        rec = ticker(0);
        sis_bird_tick();
        assert(rec->unk_24 == 1);
        assert(rec->anim == sis_birdflap);
        sis_bird_tick();
        sis_bird_tick();
        assert(rec->unk_24 == 3);
        assert(rec->anim == sis_birdflap);
        sis_bird_tick();
        assert(rec->unk_24 == 0);
        assert(rec->anim == sis_birdflap + 1);

        /* K4: THE TERMINATOR SENDS A LIVE RECORD BACK TO THE FLIGHT
         * SCRIPT. The entry the step lands on is what decides, so the
         * cursor is parked one entry short of a staged terminator. */
        reset();
        rec = ticker(0);
        rec->unk_25 = 1;
        /* PARKED ONE SHORT OF THE TERMINATOR THE LIST CARRIES. The
         * old staging wrote $FFFFFFFF into the image because the list
         * lived there; it is a C array now and ends in SIS_FRAME_END
         * already, so walking to the last entry is the whole setup. */
        rec->anim = sis_birdflap;
        while (rec->anim[1] != SIS_FRAME_END) {
            rec->anim++;
        }
        rec->unk_1b = 5;
        sis_bird_tick();
        assert(rec->anim == sis_birdflap);
        assert(rec->mode == 0);
        assert(rec->unk_1b == 4);   /* decremented, not switched */
        assert(n_rand == 0);

        /* K5: AND A BURSTING ONE IS REMOVED. Mode 2 at the same
         * terminator clears the status byte and hands $18F46 the type
         * and the record's own index, SIGN EXTENDED: reset() writes
         * $B0 and up, so an unsigned read would pass $B3 where the
         * ROM's `ext.w`/`ext.l` pass -$4D. */
        reset();
        rec = ticker(3);
        rec->mode = 2;
        rec->unk_25 = 1;
        /* PARKED ONE SHORT OF THE TERMINATOR THE LIST CARRIES. The
         * old staging wrote $FFFFFFFF into the image because the list
         * lived there; it is a C array now and ends in SIS_FRAME_END
         * already, so walking to the last entry is the whole setup. */
        rec->anim = sis_birdflap;
        while (rec->anim[1] != SIS_FRAME_END) {
            rec->anim++;
        }
        sis_bird_tick();
        assert(rec->status == 0);
        assert(n_remove == 1);
        assert(last_remove_type == 0x0F);
        assert(last_remove_index == (int32_t)(int8_t)(0xB0 + 3));
        assert(last_remove_index < 0);

        /* K6: THE COUNTDOWN AT ZERO SWITCHES THE FLAP. A record at the
         * slow velocity with nothing below it goes to the fast one,
         * with a rate of 1, and takes its new countdown from the
         * random plus FOUR. */
        reset();
        rec = ticker(0);
        rec->unk_25 = 1;
        /* PARKED ONE SHORT OF THE TERMINATOR THE LIST CARRIES. The
         * old staging wrote $FFFFFFFF into the image because the list
         * lived there; it is a C array now and ends in SIS_FRAME_END
         * already, so walking to the last entry is the whole setup. */
        rec->anim = sis_birdflap;
        while (rec->anim[1] != SIS_FRAME_END) {
            rec->anim++;
        }
        rec->unk_1b = 0;
        stub_rand = 1;
        sis_bird_tick();
        assert(rec->vel_y.all == 0xFFFC0000u);
        assert(rec->unk_25 == 1);
        assert(n_rand == 1);
        assert(last_bound == 2);
        assert(rec->unk_1b == 5);

        /* And the other arm, from the fast velocity: back to the slow
         * one, a rate of 4, and the random plus ONE. The two constants
         * are what tell the arms apart. */
        reset();
        rec = ticker(0);
        rec->vel_y.all = 0xFFFC0000u;
        rec->unk_25 = 1;
        /* PARKED ONE SHORT OF THE TERMINATOR THE LIST CARRIES. The
         * old staging wrote $FFFFFFFF into the image because the list
         * lived there; it is a C array now and ends in SIS_FRAME_END
         * already, so walking to the last entry is the whole setup. */
        rec->anim = sis_birdflap;
        while (rec->anim[1] != SIS_FRAME_END) {
            rec->anim++;
        }
        rec->unk_1b = 0;
        stub_rand = 1;
        sis_bird_tick();
        assert(rec->vel_y.all == 0xFFFE0000u);
        assert(rec->unk_25 == 4);
        assert(rec->unk_1b == 2);

        /* K7: ANOTHER LIVE RECORD BELOW HOLDS IT AT THE SLOW FLAP.
         * Same column, smaller pos_y, and the record that would have
         * gone fast takes the slow arm instead. */
        reset();
        rec = ticker(0);
        rec->pos_x.w.whole = 0x40;
        rec->pos_y.w.whole = 0x80;
        rec->unk_25 = 1;
        /* PARKED ONE SHORT OF THE TERMINATOR THE LIST CARRIES. The
         * old staging wrote $FFFFFFFF into the image because the list
         * lived there; it is a C array now and ends in SIS_FRAME_END
         * already, so walking to the last entry is the whole setup. */
        rec->anim = sis_birdflap;
        while (rec->anim[1] != SIS_FRAME_END) {
            rec->anim++;
        }
        rec->unk_1b = 0;
        sis_birdrec[5].status = 1;
        sis_birdrec[5].pos_x.w.whole = 0x40;
        sis_birdrec[5].pos_y.w.whole = 0x7F;
        sis_bird_tick();
        assert(rec->vel_y.all == 0xFFFE0000u);
        assert(rec->unk_25 == 4);

        /* A record at the same column on the other side does not
         * count, which is what makes the test an ordering and not a
         * column match. */
        reset();
        rec = ticker(0);
        rec->pos_x.w.whole = 0x40;
        rec->pos_y.w.whole = 0x80;
        rec->unk_25 = 1;
        /* PARKED ONE SHORT OF THE TERMINATOR THE LIST CARRIES. The
         * old staging wrote $FFFFFFFF into the image because the list
         * lived there; it is a C array now and ends in SIS_FRAME_END
         * already, so walking to the last entry is the whole setup. */
        rec->anim = sis_birdflap;
        while (rec->anim[1] != SIS_FRAME_END) {
            rec->anim++;
        }
        rec->unk_1b = 0;
        sis_birdrec[5].status = 1;
        sis_birdrec[5].pos_x.w.whole = 0x40;
        sis_birdrec[5].pos_y.w.whole = 0x81;
        sis_bird_tick();
        assert(rec->vel_y.all == 0xFFFC0000u);

        /* Nor does one in a DIFFERENT column, however far below. */
        reset();
        rec = ticker(0);
        rec->pos_x.w.whole = 0x40;
        rec->pos_y.w.whole = 0x80;
        rec->unk_25 = 1;
        /* PARKED ONE SHORT OF THE TERMINATOR THE LIST CARRIES. The
         * old staging wrote $FFFFFFFF into the image because the list
         * lived there; it is a C array now and ends in SIS_FRAME_END
         * already, so walking to the last entry is the whole setup. */
        rec->anim = sis_birdflap;
        while (rec->anim[1] != SIS_FRAME_END) {
            rec->anim++;
        }
        rec->unk_1b = 0;
        sis_birdrec[5].status = 1;
        sis_birdrec[5].pos_x.w.whole = 0x41;
        sis_birdrec[5].pos_y.w.whole = 0x00;
        sis_bird_tick();
        assert(rec->vel_y.all == 0xFFFC0000u);

        /* Nor does a record that is not live. Status 1 exactly, as
         * $19C22's `cmpi.b #1` has it. */
        reset();
        rec = ticker(0);
        rec->pos_x.w.whole = 0x40;
        rec->pos_y.w.whole = 0x80;
        rec->unk_25 = 1;
        /* PARKED ONE SHORT OF THE TERMINATOR THE LIST CARRIES. The
         * old staging wrote $FFFFFFFF into the image because the list
         * lived there; it is a C array now and ends in SIS_FRAME_END
         * already, so walking to the last entry is the whole setup. */
        rec->anim = sis_birdflap;
        while (rec->anim[1] != SIS_FRAME_END) {
            rec->anim++;
        }
        rec->unk_1b = 0;
        sis_birdrec[5].status = 2;
        sis_birdrec[5].pos_x.w.whole = 0x40;
        sis_birdrec[5].pos_y.w.whole = 0x7F;
        sis_bird_tick();
        assert(rec->vel_y.all == 0xFFFC0000u);

        /* K8: MODE 0 MOVES AND PUBLISHES, and the velocity is added as
         * a whole long rather than to the whole part: -2.0 off a
         * position of 3.5 leaves 1.5 and not 1.0. */
        reset();
        rec = ticker(0);
        rec->pos_y.all = 0x00038000u;
        sis_bird_tick();
        assert(rec->pos_y.all == 0x00018000u);
        assert(n_pub == 1);
        assert(last_pub == (const void *)rec);
        assert(n_ground == 1);

        /* Any other mode moves nothing and asks nothing. */
        reset();
        rec = ticker(0);
        rec->mode = 2;
        rec->pos_y.all = 0x00038000u;
        sis_bird_tick();
        assert(rec->pos_y.all == 0x00038000u);
        assert(n_pub == 0);
        assert(n_ground == 0);

        /* K9: THE GROUND ABOVE THE BIRD IS THE BURST. The position
         * goes back to where the step began, ROUNDED DOWN to a whole
         * four units, and the record takes the burst script, a rate of
         * 1 and mode 2. */
        reset();
        rec = ticker(0);
        rec->pos_y.all = 0x00038000u;
        rec->ground.all = 0;
        stub_ground = 1;
        sis_bird_tick();
        assert(rec->pos_y.all == 0u);      /* $38000 & $FFFC0000 */
        assert(rec->anim == sis_birdburst);
        assert(rec->mode == 2);
        assert(rec->unk_24 == 0);
        assert(rec->unk_25 == 1);
        assert(n_sound == 1);
        assert(last_sound == 0x59);

        /* The comparison is `>`, not `>=`: a ground exactly equal does
         * not burst. */
        reset();
        rec = ticker(0);
        rec->ground.all = 1;
        stub_ground = 1;
        sis_bird_tick();
        assert(rec->mode == 0);
        assert(n_sound == 0);

        /* And it is SIGNED, which a record below the origin is what
         * shows: zero is above -1. */
        reset();
        rec = ticker(0);
        rec->ground.all = 0xFFFFFFFFu;     /* -1 */
        stub_ground = 0;
        sis_bird_tick();
        assert(rec->mode == 2);

        /* K10: THE SOUND HAS A WINDOW AND THE BURST DOES NOT. Each of
         * the three bounds below suppresses the sound while the record
         * still bursts, which is what stops the window from being read
         * as part of the burst test. */
        reset();
        rec = ticker(0);
        rec->pos_x.w.whole = (int16_t)(0x35 * 8);
        rec->ground.all = 0;
        stub_ground = 1;
        sis_bird_tick();
        assert(rec->mode == 2);
        assert(n_sound == 0);

        reset();
        rec = ticker(0);
        rec->pos_y.w.whole = 0x100;        /* row $54 - $80 < 0 */
        rec->ground.all = 0;
        stub_ground = 1;
        sis_bird_tick();
        assert(rec->mode == 2);
        assert(rec->screen.w.row < 0);
        assert(n_sound == 0);

        reset();
        rec = ticker(0);
        rec->pos_y.w.whole = (int16_t)-0x140;  /* row $54 + $A0 */
        rec->ground.all = 0;
        stub_ground = 1;
        sis_bird_tick();
        assert(rec->mode == 2);
        assert(rec->screen.w.row >= 0xF0);
        assert(n_sound == 0);

        /* And the sound is the burst's FRAME, not the burst's state: a
         * record already in mode 2 inside the window is silent. */
        reset();
        rec = ticker(0);
        rec->mode = 2;
        stub_ground = 1;
        sis_bird_tick();
        assert(n_sound == 0);
    }

    printf("test_birds: ok\n");
    return 0;
}
