/* Host groups for $17934, the respawn-point search.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "heightfield.h"
#include "membus.h"
#include "memmap.h"
#include "players.h"
#include "playerstate.h"
#include "proximity.h"
/* For struct sis_respawn_pt and the sis_respawntab declaration this
 * file defines below. */
#include "romdata.h"
#include "recmap.h"
#include "romcall.h"   /* the three entries $251DE still reaches */
#include "score.h"     /* sis_award, stubbed below */
#include "screenpos.h" /* sis_screen_track, with it */
#include "sndcue.h"    /* sis_sound_request, with it */
#include "spawnpoint.h"
#include "sysctl.h"

#include "region.h"

/* THE TABLES ARE THIS FILE'S, not the ROM's. $17934 reaches four tables
 * through pointers it reads out of the image, so a fixture can stage
 * every one of them and make each candidate identifiable: a group gives
 * each candidate its own attr, which is how it can say WHICH candidate
 * the search settled on rather than only that it settled on something.
 * The ROM's own tables are what diff_17934.rhai drives, on the board. */

#define IMAGE_LEN 0x28000
/* THE TWO REGION TABLES ARE CARRIED, so this file DEFINES them rather
 * than staging them in the image, the way it already defines
 * sis_respawntab. What these cases check is $17934, and the lists are
 * the fixture's to choose: Atari's own eight are checked by
 * tools/romdata.py against its answer keys, which is where a wrong
 * region belongs.
 *
 * SIX ROWS A SLOT, where the staged table pointed every level at one
 * address. set0 and set1 fill all six, which reproduces that exactly;
 * one case writes a single row to tell level 2 from the rest, which
 * the old table could only do by repointing a slot. */
static uint8_t tl0[6][64];
static uint8_t tl1[6][64];

/* AND THE ROW BOUNDS, now that they are carried too. These are THIS
 * FILE'S, wide enough that a staged row passes through, which is what
 * the two pokes into the image used to buy. Atari's own 72 and 168 are
 * checked by tools/romdata.py against its answer key, and the geometry
 * they make is what diff_17934.rhai drives on the board.
 *
 * WIDE IS NOT AN ACCIDENT HERE. $17C8A's fallback window is ABSOLUTE,
 * 8 to 232, so on Atari's bounds it swallows the whole band and a
 * candidate the band rejects is picked up by the fallback instead.
 * Every rejection case below would then assert the fallback's answer
 * rather than the band's, and the band's edges would stop being
 * observable through sis_respawn_x at all. */
#define ROWBOUND_LO 0x0010
#define ROWBOUND_HI 0x0400

const int16_t sis_rowbound[SIS_ROWBOUND_COUNT] = { ROWBOUND_LO, ROWBOUND_HI };

const uint8_t *const sis_spawnattr0[6] = {
    tl0[0], tl0[1], tl0[2], tl0[3], tl0[4], tl0[5],
};
const uint8_t *const sis_spawnattr1[6] = {
    tl1[0], tl1[1], tl1[2], tl1[3], tl1[4], tl1[5],
};

static void set_rows(uint8_t rows[6][64], const char *attrs, unsigned n)
{
    unsigned lv;
    unsigned k;

    for (lv = 0; lv < 6u; lv++) {
        for (k = 0; k < n; k++) {
            rows[lv][k] = (uint8_t)attrs[k];
        }
        rows[lv][n] = 0xFFu;
    }
}
#define MATE_AT 0x27000   /* the other slot */
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* THE TYPE TABLE IS CARRIED, so this file defines it, the way it already
 * defines sis_respawntab and the two region tables. Its two entries are
 * fixed: a const array cannot be repointed between cases, and the pair
 * of wr32s that used to do that are gone.
 *
 * THE MATE SITS AT $5A PAST ITS RECORD ADDRESS ON PURPOSE. $17966 leaves
 * the OTHER slot's address in D3 and only a capture overwrites it, so a
 * walk that found nothing visible writes that address's low byte as the
 * attr. With the mate at a round address that byte is zero and a group
 * cannot tell it from a cleared one; at $5A every such group reads a
 * byte that moves if the record does, which is why they assert
 * `(uint8_t)SIS_OFF(mate())` rather than a literal. */
#define MATE_SKEW 0x5A

struct sis_player_rec *const sis_extab_t1[SIS_SLOTS_COUNT] = {
    (struct sis_player_rec *)(void *)&image[0x20000],
    (struct sis_player_rec *)(void *)&image[MATE_AT + MATE_SKEW],
};

/* Which entry the staged slot is, so slot() and mate() swap with it the
 * way the staged table used to. */
static uint8_t staged_index;

/* The ground answer, keyed by the published point's tile, so a group can
 * give two candidates different rows without moving them. */
static uint32_t ground_for[0x100];
static int n_ground;
static int n_quantize;

uint32_t sis_ground(int32_t rebuild)
{
    (void)rebuild;
    n_ground++;
    return ground_for[(uint8_t)(sis_pub_x >> 3)];
}

void sis_quantize(void)
{
    n_quantize++;
}

/* $251DE's OWN CALLEES, STUBBED AND NOT ASSERTED ON. The supervisor
 * landed in this file after sis_respawn_pick, which is what it exists
 * to use, and these seven are what it calls around it. Its own checks
 * are tests/phosphor/diff_251de.rhai, which plants the call on the
 * board where $253EC is real and the deadman is ours: 35 vectors, 30 of
 * 31 deliberate breakages fail it, the one exception being a port that
 * reads the screen row unsigned and does not compile. Recording the
 * calls here as well would be a second count of the same thing, so
 * these only close the link. */
static int n_watch_calls;

void sis_mark_regions(void) { n_watch_calls++; }
void sis_deadman(void) { n_watch_calls++; }
void sis_player_step(struct sis_player_rec *rec)
{
    (void)rec;
    n_watch_calls++;
}
void sis_query_point(const struct sis_player_rec *rec)
{
    (void)rec;
    n_watch_calls++;
}
void sis_screen_track(struct sis_player_rec *rec, int32_t refresh)
{
    (void)rec;
    (void)refresh;
    n_watch_calls++;
}
int32_t sis_sound_request(int32_t cue)
{
    (void)cue;
    n_watch_calls++;
    return 0;
}
void sis_award(struct sis_player_rec *rec, int32_t award)
{
    (void)rec;
    (void)award;
    n_watch_calls++;
}

/* Which published points the proximity scan rejects, by tile x. */
static uint8_t prox_blocks[0x100];
static int n_prox;
static int32_t prox_radius;
static const struct sis_player_rec *prox_self;

int32_t sis_prox(const struct sis_player_rec *self, int32_t x, int32_t y,
                 int32_t radius)
{
    (void)y;
    n_prox++;
    prox_radius = radius;
    prox_self = self;
    return prox_blocks[(uint8_t)(x >> 3)] != 0 ? 1 : 0;
}

static struct sis_player_rec *slot(void)
{
    return sis_extab_t1[staged_index];
}

static struct sis_player_rec *mate(void)
{
    return sis_extab_t1[1u - staged_index];
}

/* THE CANDIDATE TABLE, OWNED HERE AND TYPED. src/spawnpoint.c reads
 * sis_respawntab, which romdata.py defines for the board from Atari's
 * six lists; this test supplies the same declaration so a case can
 * choose its candidates, the way a differential chooses its vectors.
 *
 * ONE LIST PER LEVEL, which is what retires the old spelling. The test
 * used to write six longs over SIS_RESPAWNTAB_ADDR and point them at
 * one fabricated list, then repoint level 3 to prove the level chooses
 * the table at all. Six real arrays prove that by existing: a case
 * stages a level and fills that level's list, and a port reading the
 * wrong one finds nothing.
 *
 * AND NOT image[] ANY MORE. The port walks a C array now, so bytes
 * written into the host image would be read by nothing and every group
 * below would pass on an empty list. */
#define POINTS_MAX 24
static struct sis_respawn_pt points[SIS_RESPAWN_LEVELS][POINTS_MAX];

const struct sis_respawn_pt *const sis_respawntab[SIS_RESPAWN_LEVELS] = {
    points[0], points[1], points[2], points[3], points[4], points[5],
};

/* WHICH LEVEL THE CASE STAGED, so point() and at_row() reach the list
 * the port will. stage() sets it. */
static unsigned cur_level;

/* A candidate in the staged level's list: tile pair, attr, pad. */
static void point(unsigned k, uint8_t tx, uint8_t ty, uint8_t attr)
{
    struct sis_respawn_pt *p = points[cur_level];

    assert(k + 1 < POINTS_MAX);
    p[k].tile_x = tx;
    p[k].tile_y = ty;
    p[k].attr = attr;
    p[k].pad = 0;
    p[k + 1].tile_x = 0xFFu;
}

/* Put candidate k's screen row at `row`, by staging the ground answer
 * its published point will read.
 *
 * THIS IS STAGING AND NOT A CHECK. The formula here is written from the
 * ROM the same way the port's is, and the two are not the same text: a
 * port whose half-sum changed sign or whose bias moved does not shift
 * this with it, so the band groups below fail rather than following the
 * break. What the formula ITSELF is doing is pinned by group N. */
static void at_row(unsigned k, int32_t row)
{
    int32_t px = (int32_t)points[cur_level][k].tile_x * 8 + 4;
    int32_t py = (int32_t)points[cur_level][k].tile_y * 8 + 4;

    ground_for[(uint8_t)(px >> 3)] =
        (uint32_t)(row - 0x54 + ((py + px) >> 1)) << 16;
}

static void stage(uint16_t level, uint8_t index, uint8_t mate_region,
                  int16_t mate_row)
{
    memset(image, 0, sizeof image);
    memset(ground_for, 0, sizeof ground_for);
    memset(prox_blocks, 0, sizeof prox_blocks);
    sis_host_image = image;

    sis_level = level;
    sis_camtotal = 0;
    n_ground = 0;
    n_quantize = 0;
    n_prox = 0;
    prox_radius = -1;
    prox_self = NULL;

    /* The table names our two slots, each at ITS OWN index, so the mate
     * sits where `1 - index` reaches. slot() and mate() read this, which
     * is how the two records swap roles when a group stages index 1. */
    staged_index = index;

    {
        unsigned k;

        for (k = 0; k < 6; k++) {
            /* Every level starts with an empty candidate list. */
            points[k][0].tile_x = 0xFFu;
        }
    }
    /* Both slots' lists start empty, every level. */
    set_rows(tl0, "", 0);
    set_rows(tl1, "", 0);
    cur_level = level;

    slot()->index = index;
    mate()->index = (uint8_t)(1 - index);
    mate()->region = mate_region;
    mate()->trail[0].w.row = mate_row;
}

static void list0(const char *attrs, unsigned n)
{
    set_rows(tl0, attrs, n);
}

/* The common shape of the band groups: one candidate carrying the
 * mate's region, placed on a row, with the list naming that region.
 *
 * EVERY ROW THESE GROUPS USE IS PAST $E7, which is deliberate: the
 * second walk's fallback would otherwise answer for a candidate the band
 * rejected, and then both the accepting and the rejecting case would
 * leave the same point behind. With the row out of the fallback's window
 * a rejected candidate leaves (0, 0). */
static void one_candidate(uint16_t level, int16_t mate_row, int32_t row)
{
    stage(level, 0, 7, mate_row);
    list0("\x07", 1);
    point(0, 0, 0, 7);
    at_row(0, row);
}

int main(void)
{
    /* ---- A: the band on a level that is not 4 ------------------------ */
    {
        /* The band reaches $20 above the mate's row and $40 below, and
         * both edges are excluded. */
        one_candidate(0, 0x200, 0x200);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 7);
        assert(sis_respawn_x == 4);

        one_candidate(0, 0x200, 0x200 + 0x3F);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        one_candidate(0, 0x200, 0x200 + 0x40);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);
        assert(sis_respawn_attr == (uint8_t)SIS_OFF(mate()));

        one_candidate(0, 0x200, 0x200 - 0x1F);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        one_candidate(0, 0x200, 0x200 - 0x20);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);
    }

    /* ---- B: level 4 turns the band around --------------------------- */
    {
        /* $40 above is inside on level 4 where it is outside elsewhere,
         * and $20 to $3F below is outside where it is inside elsewhere.
         * Those two rows are the whole difference, and each is checked
         * against the level that disagrees. */
        one_candidate(4, 0x200, 0x200 - 0x3F);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        one_candidate(4, 0x200, 0x200 - 0x40);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);

        one_candidate(4, 0x200, 0x200 + 0x1F);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        one_candidate(4, 0x200, 0x200 + 0x20);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);

        /* AND NO OTHER LEVEL TAKES THAT ARM. Level 4's shape on each of
         * the five others would answer the opposite in both places. */
        {
            static const uint16_t others[] = {0, 1, 2, 3, 5};
            unsigned k;

            for (k = 0; k < 5; k++) {
                one_candidate(others[k], 0x200, 0x200 - 0x3F);
                sis_respawn_pick(slot());
                assert(sis_respawn_x == 0);

                one_candidate(others[k], 0x200, 0x200 + 0x20);
                sis_respawn_pick(slot());
                assert(sis_respawn_x == 4);
            }
        }
    }

    /* ---- C: the widened band, and $FF as a region -------------------- */
    {
        /* A row $80 below the mate is outside the $40 band and inside
         * the $A0 one. Level 1 widens for region $0C, level 2 for a
         * region past 8, and BOTH widen for $FF. */
        static const struct {
            uint16_t level;
            uint8_t region;
            int wide;
        } rows[] = {
            {1, 0x0C, 1}, {1, 0xFF, 1}, {1, 0x0B, 0}, {1, 0x0D, 0},
            {2, 0x09, 1}, {2, 0xFF, 1}, {2, 0x08, 0}, {2, 0x40, 1},
            /* $90 IS WHERE THE SIGN SHOWS. It is -112 signed, which does
             * not pass `> 8`, and 144 unsigned, which does; $FF cannot
             * say so because the sentinel's own arm widens it either
             * way, so an unsigned reading agreed with this table until
             * this row existed. */
            {2, 0x90, 0}, {2, 0x7F, 1}, {2, 0x80, 0},
            {0, 0x0C, 0}, {0, 0xFF, 0}, {3, 0xFF, 0}, {5, 0x0C, 0},
            {3, 0x0C, 0}, {5, 0xFF, 0},
        };
        unsigned k;

        /* THE CANDIDATE'S ATTR IS NOT THE MATE'S REGION HERE, and it
         * cannot be: a region of $FF put into a list terminates it, so
         * the list would be empty and the walk would reject everything
         * whatever the band said. $55 is in the list and is no row's
         * region, so the first walk is skipped for every row and the
         * second decides on the band alone. */
        for (k = 0; k < sizeof rows / sizeof rows[0]; k++) {
            stage(rows[k].level, 0, rows[k].region, 0x200);
            list0("\x55", 1);
            point(0, 0, 0, 0x55);
            at_row(0, 0x200 + 0x80);
            sis_respawn_pick(slot());
            assert(sis_respawn_x == (rows[k].wide ? 4u : 0u));
        }

        /* $FF MUST BE SPELLED SEPARATELY ON LEVEL 2. Read unsigned it is
         * 255, which is past 8 and would widen by accident; read signed
         * it is -1, which is not, and the ROM's extra test is what
         * carries it. Level 1 makes the same point the other way: $FF
         * widens there although $0C is the only region that does.
         *
         * The level 2 rows for $FF and for 8 are the pair that says
         * so: a port reading the byte unsigned widens for $FF through
         * the `> 8` arm and agrees with this everywhere else. */
    }

    /* ---- D: the clamp ------------------------------------------------ */
    {
        /* The mate's row is clamped into sis_rowbound BEFORE the band is
         * built, so a mate far below the board still centers the band at
         * the bound. Without the clamp the band would be around $4000
         * and the candidate at $200 would miss it. */
        one_candidate(0, 0x4000, ROWBOUND_HI);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        /* And from below. */
        one_candidate(0, -0x400, ROWBOUND_LO);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        /* THE ROW AND THE BOUNDS ARE SIGNED WORDS. A mate row of $8000
         * is negative, so it clamps UP to the low bound rather than down
         * to the high one, and the band lands at $200 instead of at
         * $7FFF where an unsigned reading would put it. */
        one_candidate(0, (int16_t)0x8000, ROWBOUND_LO);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        /* THE HIGH BOUND IS READ FROM $1F1D2 AND THE LOW FROM $1F1D0,
         * which is the one thing a port could have the wrong way round
         * and still clamp: with them swapped a row between them clamps
         * to the wrong end. */
        one_candidate(0, 0x300, 0x300);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4); /* inside both, so the row stands */

        /* AND A ROW ALREADY INSIDE THE BOUNDS IS LEFT ALONE, which the
         * arms above cannot show because each of them clamps. */
        one_candidate(0, 0x200, 0x200);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);
    }

    /* ---- E: the first walk, and what gates it ------------------------ */
    {
        /* E1: the walk runs only when the MATE'S region is in the list,
         * and considers only candidates carrying that same region.
         * Three candidates, one of them the mate's region. */
        stage(0, 0, 0x20, 0x200);
        list0("\x20", 1);
        point(0, 0x10, 0, 0x21);
        point(1, 0x20, 0, 0x20);
        point(2, 0x30, 0, 0x22);
        at_row(0, 0x200);
        at_row(1, 0x210);
        at_row(2, 0x220);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x20);
        assert(sis_respawn_x == 0x20 * 8 + 4);

        /* E2: take the mate's region OUT of the list and the first walk
         * is skipped entirely. The second then runs, nothing in it is
         * listed, and only the fallback answers: the FIRST candidate
         * with a visible row, which is a different one. */
        stage(0, 0, 0x20, 0x200);
        list0("\x21", 1);
        point(0, 0x10, 0, 0x21);
        point(1, 0x20, 0, 0x20);
        at_row(0, 0x40);
        at_row(1, 0x50);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x21);
        assert(sis_respawn_x == 0x10 * 8 + 4);

        /* E3: AND THE REGION TESTED IS THE MATE'S, not the slot's. Give
         * the slot a region of its own that one candidate carries; the
         * walk must ignore it. */
        stage(0, 0, 0x20, 0x200);
        slot()->region = 0x21;
        list0("\x20\x21", 2);
        point(0, 0x10, 0, 0x21);
        point(1, 0x20, 0, 0x20);
        at_row(0, 0x200);
        at_row(1, 0x210);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x20);
    }

    /* ---- F: the band narrows as the walk goes ------------------------ */
    {
        /* EACH ACCEPTED CANDIDATE BECOMES THE NEW TOP OF THE BAND, so a
         * later candidate must beat the one before it rather than only
         * fit the original band. In rising order only the first is
         * taken; in falling order each replaces the last.
         *
         * A port that kept the original band would answer the LAST
         * candidate in both orders. */
        stage(0, 0, 0x20, 0x200);
        list0("\x20", 1);
        point(0, 0x10, 0, 0x20);
        point(1, 0x20, 0, 0x20);
        point(2, 0x30, 0, 0x20);
        at_row(0, 0x1F0);
        at_row(1, 0x1F5);
        at_row(2, 0x1FA);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0x10 * 8 + 4);

        stage(0, 0, 0x20, 0x200);
        list0("\x20", 1);
        point(0, 0x10, 0, 0x20);
        point(1, 0x20, 0, 0x20);
        point(2, 0x30, 0, 0x20);
        at_row(0, 0x1FA);
        at_row(1, 0x1F5);
        at_row(2, 0x1F0);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0x30 * 8 + 4);

        /* AND THE LOW EDGE DOES NOT MOVE WITH IT. A third candidate
         * below the band is still rejected after two have narrowed the
         * top, which a port that narrowed the wrong end would take. */
        stage(0, 0, 0x20, 0x200);
        list0("\x20", 1);
        point(0, 0x10, 0, 0x20);
        point(1, 0x20, 0, 0x20);
        at_row(0, 0x1FA);
        at_row(1, 0x1E0);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0x10 * 8 + 4);
    }

    /* ---- G: the proximity scan --------------------------------------- */
    {
        /* G1: a blocked candidate is skipped and the next one answers,
         * which also proves the scan is consulted at all. */
        stage(0, 0, 0x20, 0x200);
        list0("\x20", 1);
        point(0, 0x10, 0, 0x20);
        point(1, 0x20, 0, 0x20);
        at_row(0, 0x1F0);
        at_row(1, 0x1F5);
        prox_blocks[0x10] = 1;
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0x20 * 8 + 4);

        /* G2: the radius is $180 and the record passed is the SLOT being
         * placed, not the mate, which is how the scan skips it. */
        assert(prox_radius == 0x180);
        assert(prox_self == slot());

        /* G3: A BLOCKED CANDIDATE NARROWS NOTHING. Blocked first and
         * BELOW the one that follows, so a port that narrowed the band
         * before consulting the scan would reject the second too. */
        stage(0, 0, 0x20, 0x200);
        list0("\x20", 1);
        point(0, 0x10, 0, 0x20);
        point(1, 0x20, 0, 0x20);
        at_row(0, 0x1F0);
        at_row(1, 0x1FA);
        prox_blocks[0x10] = 1;
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0x20 * 8 + 4);

        /* G4: and it is asked about EVERY candidate, blocked or not. */
        assert(n_prox == 2);
    }

    /* ---- H: the second walk ------------------------------------------ */
    {
        /* H1: it runs only when the first settled nothing, and it asks
         * about the CANDIDATE'S OWN attr rather than the mate's. The
         * mate's region is not in the list, so the first walk is
         * skipped; candidate 1's attr is, so the second walk takes it
         * over candidate 0 even though candidate 0 is nearer the top. */
        stage(0, 0, 0x30, 0x200);
        list0("\x21", 1);
        point(0, 0x10, 0, 0x22);
        point(1, 0x20, 0, 0x21);
        at_row(0, 0x1F0);
        at_row(1, 0x1F5);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x21);
        assert(sis_respawn_x == 0x20 * 8 + 4);

        /* H2: AND IT DOES NOT RUN when the first settled something. Put
         * the mate's region in the list and give the first walk a
         * candidate; the second walk's better candidate is then never
         * considered. */
        stage(0, 0, 0x30, 0x200);
        list0("\x30\x21", 2);
        point(0, 0x10, 0, 0x30);
        point(1, 0x20, 0, 0x21);
        at_row(0, 0x1FA);
        at_row(1, 0x1F0);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x30);
        assert(sis_respawn_x == 0x10 * 8 + 4);

        /* H3: the second walk narrows the band the same way, and starts
         * from the band the first one left rather than from scratch.
         * Here the first walk is skipped, so this is the plain case. */
        stage(0, 0, 0x30, 0x200);
        list0("\x21\x22", 2);
        point(0, 0x10, 0, 0x22);
        point(1, 0x20, 0, 0x21);
        point(2, 0x30, 0, 0x21);
        at_row(0, 0x1FA);
        at_row(1, 0x1F5);
        at_row(2, 0x1FC);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0x20 * 8 + 4);
    }

    /* ---- J: the fallback --------------------------------------------- */
    {
        /* J1: the fallback is the FIRST candidate whose row is in
         * [9, $E7], whatever the band says and whatever the list says.
         * Nothing here is listed, so the walk accepts nothing. */
        stage(0, 0, 0x30, 0x200);
        list0("\x21", 1);
        point(0, 0x10, 0x18, 0x40);
        point(1, 0x20, 0x28, 0x41);
        at_row(0, 0x50);
        at_row(1, 0x60);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x40);
        assert(sis_respawn_x == 0x10 * 8 + 4);
        /* BOTH AXES, which the tile pairs above are chosen to show: a
         * fallback that kept only the x would leave a zero here and
         * nothing else in this file would see it. */
        assert(sis_respawn_y == 0x18 * 8 + 4);

        /* J2: A ROW OF $E8 IS OUTSIDE and 8 is outside, so the window is
         * [9, $E7]. Put the first candidate on each edge and watch the
         * second take over. */
        {
            static const struct {
                int32_t row;
                int takes;
            } edges[] = {
                {0xE8, 0}, {0xE7, 1}, {8, 0}, {9, 1},
            };
            unsigned k;

            for (k = 0; k < 4; k++) {
                stage(0, 0, 0x30, 0x200);
                list0("\x21", 1);
                point(0, 0x10, 0, 0x40);
                point(1, 0x20, 0, 0x41);
                at_row(0, edges[k].row);
                at_row(1, 0x60);
                sis_respawn_pick(slot());
                assert(sis_respawn_attr == (edges[k].takes ? 0x40 : 0x41));
            }
        }

        /* J3: the fallback is used only if the walk accepted nothing,
         * and the test is on the POINT. An accepted candidate whose attr
         * is ZERO must not be thrown away, which is the case a port
         * testing the attr instead gets wrong: every one of the ROM's
         * own lists begins with a zero. */
        stage(0, 0, 0x30, 0x200);
        list0("\x00", 1);
        point(0, 0x10, 0, 0x40);
        point(1, 0x20, 0, 0x00);
        at_row(0, 0x50);
        at_row(1, 0x1F0);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x00);
        assert(sis_respawn_x == 0x20 * 8 + 4);

        /* J4: AND A CANDIDATE AT TILE ZERO IS NOT AN EMPTY ANSWER. The
         * test is `tst.l` on the x, and tile 0 publishes 4 rather than
         * 0, so no real candidate can look like one. */
        one_candidate(0, 0x200, 0x200);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        /* J5: THE FALLBACK ATTR IS THE MATE POINTER'S LOW BYTE when
         * nothing was captured. $17966 leaves the other slot's address
         * in D3 and only the capture overwrites it, so a walk that found
         * no visible candidate writes that byte here. Move the mate by
         * $5A and the byte moves with it, which is the only way to tell
         * this from a zero. */
        stage(0, 0, 0x30, 0x200);
        list0("\x21", 1);
        point(0, 0x10, 0, 0x40);
        at_row(0, 0x400);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);
        assert(sis_respawn_y == 0);
        /* $5A, which is MATE_SKEW: the mate is staged there for this. */
        assert(sis_respawn_attr == (uint8_t)SIS_OFF(mate()));
        assert(sis_respawn_attr != 0x00);
    }

    /* ---- K: which slot, and which table ------------------------------ */
    {
        /* K1: slot 1 reads the OTHER table. Stage slot 1's list with the
         * mate's region in it and slot 0's without, then the first walk
         * runs only if the right table was read. */
        stage(0, 1, 0x30, 0x200);
        set_rows(tl1, "\x30", 1);
        list0("\x21", 1);
        point(0, 0x10, 0, 0x30);
        at_row(0, 0x1F0);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x30);

        /* K2: and slot 0 reads slot 0's, with the same two tables. */
        stage(0, 0, 0x30, 0x200);
        set_rows(tl1, "\x30", 1);
        list0("\x21", 1);
        point(0, 0x10, 0, 0x30);
        at_row(0, 0x1F0);
        sis_respawn_pick(slot());
        /* The first walk is skipped and the second finds nothing listed,
         * so only the fallback could answer, and the row is past it. */
        assert(sis_respawn_x == 0);
        assert(n_prox == 1);

        /* K3 IS RETIRED: THE MATE IS `1 - index` AND THE INDEX IS
         * SIGNED. It staged an index of $FF so that `1 - index` reached
         * entry 2 of the type table, and named a record there through a
         * third wr32.
         *
         * THE INDEX CANNOT BE $FF. sis_game_start writes 0 and 1 into
         * the two slots and nothing else writes the field, so entry 2 is
         * not a value this routine can be handed; the whole game has
         * been played through on ROM3 without one. Now that the table is
         * a two-element C array, asking for entry 2 is out of bounds
         * rather than a read of the next type's entries, and the
         * sanitizer says so: `index 2 out of bounds for type
         * 'sis_player_rec *[2]'` at src/spawnpoint.c:163.
         *
         * WHAT STILL COVERS THE SIGNEDNESS: the field is uint8_t and the
         * port casts through int8_t before the subtraction, which K1 and
         * K2 above exercise at 0 and 1, and tests/phosphor/diff_17934
         * drives $17934 against Atari's own tables on the board. */

        /* K4: THE LEVEL CHOOSES THE CANDIDATE TABLE TOO. Fill level 3's
         * own list and leave every other level's empty, which stage()
         * has already done: only level 3 finds anything. */
        stage(3, 0, 0x30, 0x200);
        point(0, 0x10, 0, 0x30);
        list0("\x30", 1);
        ground_for[0x10] = (uint32_t)(0x1F0 - 0x54 + 0x44) << 16;
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x30);
        assert(sis_respawn_x == 0x10 * 8 + 4);

        /* And level 0 with the candidate in LEVEL 3's list finds
         * nothing, so K4's pass is the level and not the table. The
         * staged level is 0, so point() would fill the wrong one: this
         * writes level 3's directly. */
        stage(0, 0, 0x30, 0x200);
        points[3][0].tile_x = 0x10;
        points[3][0].tile_y = 0;
        points[3][0].attr = 0x30;
        points[3][0].pad = 0;
        points[3][1].tile_x = 0xFFu;
        list0("\x30", 1);
        ground_for[0x10] = (uint32_t)(0x1F0 - 0x54 + 0x44) << 16;
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);

        /* K6: THE FIRST WALK READS THE PER-LEVEL TABLE TOO, which K4
         * cannot say: there the second walk reads the right table and
         * reaches the same candidate, so a first walk looking at level
         * 0's pointer answers correctly anyway.
         *
         * This is H2's shape on level 3 with the table moved. The two
         * walks would pick DIFFERENT candidates here, the first being
         * restricted to the mate's own region, so a first walk that
         * found an empty table would fall through and answer the other
         * one. */
        stage(3, 0, 0x30, 0x200);
        point(0, 0x20, 0, 0x21); /* nearer the top */
        point(1, 0x10, 0, 0x30); /* the mate's region */
        list0("\x30\x21", 2);
        ground_for[0x20] = (uint32_t)(0x1F0 - 0x54 + 0x84) << 16;
        ground_for[0x10] = (uint32_t)(0x1FA - 0x54 + 0x44) << 16;
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x30);
        assert(sis_respawn_x == 0x10 * 8 + 4);

        /* K5: AND THE LEVEL CHOOSES THE LIST. Level 2's list carries the
         * mate's region and level 0's does not. */
        stage(2, 0, 0x30, 0x200);
        /* EVERY LEVEL GETS $21 AND THEN LEVEL 2 ALONE GETS $30, in that
         * order, because list0 fills all six rows. This is sharper than
         * the staged table could be: that one repointed slot 0's
         * level-2 entry at a second list, and this writes the row the
         * entry names. */
        list0("\x21", 1);
        tl0[2][0] = 0x30u;
        tl0[2][1] = 0xFFu;
        point(0, 0x10, 0, 0x30);
        at_row(0, 0x1F0);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x30);
    }

    /* ---- L: the table's shape ---------------------------------------- */
    {
        /* L1: a table that is nothing but a terminator leaves the search
         * with no answer at all, and asks the scan nothing. */
        stage(0, 0, 0x30, 0x200);
        list0("\x30", 1);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);
        assert(sis_respawn_y == 0);
        assert(sis_respawn_attr == (uint8_t)SIS_OFF(mate()));
        assert(n_prox == 0);
        assert(n_quantize == 0);

        /* L2: THE STRIDE IS FOUR. A second candidate placed at +4 is
         * seen, and its bytes read at +3 would be the first one's pad. */
        stage(0, 0, 0x30, 0x200);
        list0("\x30", 1);
        point(0, 0x10, 0x11, 0x31);
        point(1, 0x20, 0x21, 0x30);
        at_row(1, 0x1F0);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0x30);
        assert(sis_respawn_x == 0x20 * 8 + 4);
        assert(sis_respawn_y == 0x21 * 8 + 4);

        /* L3: THE PUBLISHED POINT IS tile*8+4 ON BOTH AXES and the two
         * come from different bytes, so an entry whose first two bytes
         * were swapped would answer differently. */
        assert(sis_respawn_x != sis_respawn_y);
        assert(sis_respawn_x == 0x104 && sis_respawn_y == 0x10C);

        /* L4: a FIRST byte of $FF ends the walk, and the attr byte does
         * not: a candidate carrying attr $FF is a candidate. */
        stage(0, 0, 0xFF, 0x200);
        list0("\xFE", 1);
        set_rows(tl0, "\xFE", 1);
        point(0, 0x10, 0, 0xFF);
        point(1, 0x20, 0, 0xFE);
        at_row(0, 0x1FA);
        at_row(1, 0x1F0);
        sis_respawn_pick(slot());
        assert(sis_respawn_attr == 0xFE);
        assert(sis_respawn_x == 0x20 * 8 + 4);
    }

    /* ---- M: the ground and the quantize ------------------------------ */
    {
        /* M1: both are called once per candidate, in both walks, and the
         * quantize comes first: the ground answer is read from the point
         * the quantize was given. Three candidates, none accepted, so
         * one walk. */
        stage(0, 0, 0x30, 0x200);
        list0("\x21", 1);
        point(0, 0x10, 0, 0x40);
        point(1, 0x20, 0, 0x41);
        point(2, 0x30, 0, 0x42);
        at_row(0, 0x400);
        at_row(1, 0x400);
        at_row(2, 0x400);
        sis_respawn_pick(slot());
        assert(n_quantize == 3);
        assert(n_ground == 3);

        /* M2: and when the first walk runs too, each candidate matching
         * the mate's region is measured a second time. Here one of the
         * three does, so the count is four and not six. */
        stage(0, 0, 0x41, 0x200);
        list0("\x41", 1);
        point(0, 0x10, 0, 0x40);
        point(1, 0x20, 0, 0x41);
        point(2, 0x30, 0, 0x42);
        at_row(0, 0x400);
        at_row(1, 0x400);
        at_row(2, 0x400);
        sis_respawn_pick(slot());
        assert(n_quantize == 4);
    }

    /* ---- N: the row itself ------------------------------------------- */
    {
        /* N1: sis_camtotal is part of the row, so moving it moves every
         * candidate at once: the staging that was inside the band with a
         * bias of zero falls out of it with a bias of $200. */
        one_candidate(0, 0x200, 0x200);
        sis_camtotal = 0x200;
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);

        /* N2: AND IT IS SIGNED. A bias of -$200 is as far out the other
         * way, where an unsigned reading would be $FE00 and wrap. */
        one_candidate(0, 0x200, 0x200);
        sis_camtotal = -0x200;
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);

        /* N3: and a bias that moves a candidate INTO the band is what
         * says the two are added rather than compared. */
        one_candidate(0, 0x200, 0x200 - 0x40);
        sis_camtotal = 0x30;
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        /* N4: the ground's HIGH WORD is what enters the row, so the low
         * half of the long changes nothing. */
        one_candidate(0, 0x200, 0x200);
        ground_for[0] |= 0xFFFFu;
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 4);

        /* N5: AND IT IS SIGNED THERE TOO. A ground long of -$200 in its
         * high word puts the candidate as far below as $200 puts it
         * above; read unsigned the high word would be $FE00. */
        one_candidate(0, 0x200, 0x200);
        /* $FE000000: a high word of -$200, spelled whole rather than
         * shifted, a negative left shift being undefined. */
        ground_for[0] = 0xFE000000u;
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0);

        /* N6: THE HALF-SUM USES BOTH AXES. Two candidates on the same
         * staged ground answer but at different tiles sit on different
         * rows, and moving the y alone moves one of them. */
        stage(0, 0, 0x30, 0x200);
        list0("\x30", 1);
        point(0, 0x10, 0x00, 0x30);
        point(1, 0x11, 0x40, 0x30);
        at_row(0, 0x1FA);
        at_row(1, 0x1F0);
        sis_respawn_pick(slot());
        assert(sis_respawn_x == 0x11 * 8 + 4);
        assert(sis_respawn_y == 0x40 * 8 + 4);
    }

    printf("test_spawnpoint: ok\n");
    return 0;
}
