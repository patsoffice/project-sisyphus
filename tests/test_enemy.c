/* Host groups for $186AC, the type $29 latch.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "enemy.h"
#include "heightfield.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "display_mob.h"
#include "rng.h"
#include "romcall.h"

/* THE SIX TABLES LIVE IN THE IMAGE, because the port reaches them where
 * the ROM does: through SIS_AT off the map's own addresses. On the board
 * those are cartridge ROM; here the fixture writes each entry, which is
 * what lets a group tell the tables apart. The image has to span
 * $2444E plus 72 bytes, so it is the whole program's worth. */
#define IMAGE_LEN 0x26000
#define ARM0_AT 0x25000  /* a table sis_lvl3_sel0 can point at */
#define ARM1_AT 0x25100
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

static int n_13a98;
static int16_t rand_answer;
static int32_t last_bound;

/* A PORT NOW, STILL STUBBED: src/rng.c is not linked here, and what
 * these groups need is a forced answer rather than the real sequence. */
int16_t sis_rand(int32_t bound)
{
    n_13a98++;
    last_bound = bound;
    return rand_answer;
}

#define MAX_REMOVE 64
static int n_remove;
static int32_t rm_type[MAX_REMOVE];
static int32_t rm_index[MAX_REMOVE];

/* NOW A PORT RATHER THAN A ROM CALL, and still stubbed here: linking
 * display_mob.c would bring the whole display chain in to watch two
 * numbers go past. */
void sis_mob_remove(int32_t type, int32_t index)
{
    assert(n_remove < MAX_REMOVE);
    rm_type[n_remove] = type;
    rm_index[n_remove] = index;
    n_remove++;
}

/* $1BB28, stubbed: what it does with the pair is heightfield.c's
 * business and test_heightfield's. What matters here is WHEN it is
 * called and what the record held at the time.
 * cppcheck-suppress constParameterPointer */
static int n_publish;
static int8_t saw_x[MAX_REMOVE];
static int8_t saw_y[MAX_REMOVE];
static int16_t saw_height[MAX_REMOVE];

void sis_publish_enemy(const struct sis_enemy_rec *enemy)
{
    assert(n_publish < MAX_REMOVE);
    saw_x[n_publish] = enemy->tile_x;
    saw_y[n_publish] = enemy->tile_y;
    saw_height[n_publish] = enemy->height;
    n_publish++;
}

static void wr16(uint32_t at, uint16_t v)
{
    image[at] = (uint8_t)(v >> 8);
    image[at + 1] = (uint8_t)v;
}

static void wr32(uint32_t at, uint32_t v)
{
    wr16(at, (uint16_t)(v >> 16));
    wr16(at + 2, (uint16_t)v);
}

/* Each table filled so that no two entries, and no two TABLES, can be
 * confused: every value says where it came from. */
static void stage_tables(void)
{
    int i;

    for (i = 0; i < 0x18; i++)
        wr16(SIS_LVL3_WORD2_ADDR + (uint32_t)i * 2u, (uint16_t)(0x1000 + i));
    for (i = 0; i < 0x24; i++) {
        image[SIS_LVL3_BYTE4_ADDR + (uint32_t)i] = (uint8_t)(0x20 + i);
        image[SIS_LVL3_BYTE5_ADDR + (uint32_t)i] = (uint8_t)(0x50 + i);
        wr16(SIS_LVL3_WORD6_ADDR + (uint32_t)i * 2u, (uint16_t)(0x6000 + i));
    }
    /* Four arms each, and the two selectors point at DIFFERENT places
     * so a port that confused them is visible. */
    for (i = 0; i < 4; i++) {
        wr32(SIS_LVL3_SEL0_ADDR + (uint32_t)i * 4u,
             (uint32_t)(ARM0_AT + (uint32_t)i * 0x18u));
        wr32(SIS_LVL3_SEL1_ADDR + (uint32_t)i * 4u,
             (uint32_t)(ARM1_AT + (uint32_t)i * 0x18u));
    }
    /* The pointed-at code tables, one per arm, 12 words each and
     * ABUTTING: arm k's word j is index k*12+j, because the selectors
     * step by $18. */
    for (i = 0; i < 4 * 12; i++) {
        wr16((uint32_t)(ARM0_AT + (uint32_t)i * 2u),
             (uint16_t)(0x7000 + i));
        wr16((uint32_t)(ARM1_AT + (uint32_t)i * 2u),
             (uint16_t)(0x8000 + i));
    }
}

static void reset(void)
{
    memset(image, 0, sizeof image);
    memset(sis_enemyrec, 0, sizeof sis_enemyrec);
    memset(sis_slots, 0, sizeof sis_slots);
    sis_host_image = image;
    stage_tables();
    sis_level = 3;
    sis_nslots = 2;
    sis_ram_760 = 0;
    sis_ram_764 = 0;
    n_13a98 = 0;
    n_remove = 0;
    n_publish = 0;
    rand_answer = 0;
    last_bound = -1;
}

/* EVERY FIELD THE TWO ARMS WRITE, still holding the poison. Checking
 * the index alone was not enough: the disarming arm does not touch it,
 * so dropping the latch test from `else if` cleared 36 records and the
 * group still passed. */
static void intact(void)
{
    int i;

    for (i = 0; i < 0x24; i++) {
        assert(sis_enemyrec[i].index == 0x5A);
        assert(sis_enemyrec[i].code == (int16_t)0x5A5A);
        assert(sis_enemyrec[i].tile_x == 0x5A);
        assert(sis_enemyrec[i].tile_y == 0x5A);
        assert(sis_enemyrec[i].height == (int16_t)0x5A5A);
    }
}

static void marble(int i, uint8_t region)
{
    sis_slots[i].status = 1;
    sis_slots[i].region = region;
}

int main(void)
{
    int i;

    /* ---- A: arming, and every field it writes ---------------------- */
    {
        reset();
        marble(0, 4);
        rand_answer = 2;

        sis_enemy_arm();

        /* A1: THE RANDOM IS ASKED FOR ONE OF FOUR, once. */
        assert(n_13a98 == 1);
        assert(last_bound == 4);

        /* A2: all 36 filled, each with its own index. */
        for (i = 0; i < 0x24; i++)
            assert(sis_enemyrec[i].index == (uint8_t)i);

        /* A3: THE FIRST 24 CODES COME FROM sis_lvl3_word2 and the rest
         * through the pointer into ARM 2, which the random chose. The
         * two tables hold different value spaces, so a port that read
         * past the split, or used the wrong arm, lands in the wrong
         * thousands. */
        for (i = 0; i < 0x18; i++)
            assert(sis_enemyrec[i].code == (int16_t)(0x1000 + i));
        for (i = 0x18; i < 0x24; i++)
            assert(sis_enemyrec[i].code
                   == (int16_t)(0x7000 + 2 * 12 + (i - 0x18)));

        /* A4: the two bytes and the height. */
        for (i = 0; i < 0x24; i++) {
            assert(sis_enemyrec[i].tile_x == (int8_t)(0x20 + i));
            assert(sis_enemyrec[i].tile_y == (int8_t)(0x50 + i));
            assert(sis_enemyrec[i].height == (int16_t)(0x6000 + i));
        }

        /* A5: THE POINTER IS LEFT HOLDING ARM 1'S TABLE, not arm 0's,
         * which is the value the rest of the frame reads. */
        assert(sis_ram_764 == (uint32_t)(ARM1_AT + 2 * 0x18));

        /* A6: and the latch is set. */
        assert(sis_ram_760 == 1);

        /* A7: NOTHING WAS REMOVED FROM THE DISPLAY LIST. Arming is not
         * the arm that talks to it. */
        assert(n_remove == 0);
    }

    /* ---- B: $1BB28 sees the pair and not yet the height ------------ */
    {
        reset();
        marble(1, 5);
        sis_enemy_arm();

        /* B1: once per record, in order, with that record's pair. */
        assert(n_publish == 0x24);
        for (i = 0; i < 0x24; i++) {
            assert(saw_x[i] == (int8_t)(0x20 + i));
            assert(saw_y[i] == (int8_t)(0x50 + i));
        }

        /* B2: AND THE HEIGHT WAS STILL ZERO WHEN IT RAN, because
         * $1879E writes it afterwards. Moving the call one line later
         * fails this and nothing else. */
        for (i = 0; i < 0x24; i++)
            assert(saw_height[i] == 0);
    }

    /* ---- C: the latch ----------------------------------------------- */
    {
        /* C1: ALREADY ARMED, SO NOTHING HAPPENS. The records keep the
         * poison, which a port that re-filled every frame would
         * overwrite. */
        reset();
        marble(0, 4);
        sis_ram_760 = 1;
        memset(sis_enemyrec, 0x5A, sizeof sis_enemyrec);

        sis_enemy_arm();
        assert(n_13a98 == 0);
        assert(n_publish == 0);
        assert(n_remove == 0);
        intact();

        /* C2: NO MARBLE AND NOT ARMED: also nothing. */
        reset();
        memset(sis_enemyrec, 0x5A, sizeof sis_enemyrec);
        sis_enemy_arm();
        assert(n_publish == 0);
        assert(n_remove == 0);
        intact();
    }

    /* ---- D: disarming ------------------------------------------------ */
    {
        reset();
        sis_ram_760 = 1;
        for (i = 0; i < 0x24; i++) {
            sis_enemyrec[i].index = (uint8_t)(0x90 + i);
            sis_enemyrec[i].code = (int16_t)(0x1000 + i);
            sis_enemyrec[i].tile_x = 7;
            sis_enemyrec[i].tile_y = 8;
            sis_enemyrec[i].height = 9;
        }
        sis_enemyrec[3].code = -1;
        sis_enemyrec[0x20].code = -1;

        sis_enemy_arm();

        /* D1: ONLY THE DETACHED ONES ARE REMOVED, as type $29, named by
         * the record's own index sign-extended from a byte. $90 is
         * negative, so a port widening it unsigned sends 144. */
        assert(n_remove == 2);
        assert(rm_type[0] == 0x29);
        assert(rm_index[0] == (int32_t)(int8_t)(0x90 + 3));
        assert(rm_index[0] < 0);
        assert(rm_index[1] == (int32_t)(int8_t)(0x90 + 0x20));

        /* D2: all 36 cleared in the four fields the ROM clears. */
        for (i = 0; i < 0x24; i++) {
            assert(sis_enemyrec[i].code == 0);
            assert(sis_enemyrec[i].tile_x == 0);
            assert(sis_enemyrec[i].tile_y == 0);
            assert(sis_enemyrec[i].height == 0);
        }

        /* D3: AND THE INDEX IS NOT CLEARED, which is the one field the
         * ROM leaves alone. */
        for (i = 0; i < 0x24; i++)
            assert(sis_enemyrec[i].index == (uint8_t)(0x90 + i));

        /* D4: the latch is cleared. */
        assert(sis_ram_760 == 0);
    }

    /* ---- E: the level gate ------------------------------------------ */
    {
        static const uint16_t shut_at[] = {0, 1, 2, 4, 5, 6};
        unsigned k;

        for (k = 0; k < sizeof shut_at / sizeof shut_at[0]; k++) {
            reset();
            sis_level = shut_at[k];
            marble(0, 4);
            sis_enemy_arm();
            assert(n_publish == 0);
            assert(sis_ram_760 == 0);
        }
    }

    /* ---- F: which marbles count -------------------------------------- */
    {
        /* F1: REGIONS 4 AND 5 AND NO OTHERS. */
        static const uint8_t arms[] = {4, 5};
        static const uint8_t idles[] = {0, 1, 2, 3, 6, 7, 0x1E};
        unsigned k;

        for (k = 0; k < sizeof arms / sizeof arms[0]; k++) {
            reset();
            marble(0, arms[k]);
            sis_enemy_arm();
            assert(sis_ram_760 == 1);
        }
        for (k = 0; k < sizeof idles / sizeof idles[0]; k++) {
            reset();
            marble(0, idles[k]);
            sis_enemy_arm();
            assert(sis_ram_760 == 0);
        }

        /* F2: A DEAD SLOT DOES NOT COUNT however good its region. */
        reset();
        sis_slots[0].status = 0;
        sis_slots[0].region = 4;
        sis_enemy_arm();
        assert(sis_ram_760 == 0);

        /* F3: THE SCAN REACHES THE SECOND SLOT, which it only does if
         * it advances past a dead first one. A port that advanced only
         * on a live slot reads slot 0 twice and never sees this. */
        reset();
        sis_slots[0].status = 0;
        marble(1, 4);
        sis_enemy_arm();
        assert(sis_ram_760 == 1);

        /* F4: AND IT STOPS AT sis_nslots. With the count at 1, slot 1
         * is out of play. */
        reset();
        sis_nslots = 1;
        marble(1, 4);
        sis_enemy_arm();
        assert(sis_ram_760 == 0);
    }

    /* ---- G: the random's arm reaches the right pair ------------------ */
    {
        /* Every arm staged apart, so the chosen one is identifiable in
         * both the codes it supplies and the pointer it leaves. */
        int arm;

        for (arm = 0; arm < 4; arm++) {
            reset();
            marble(0, 4);
            rand_answer = (int16_t)arm;
            sis_enemy_arm();
            assert(sis_enemyrec[0x18].code
                   == (int16_t)(0x7000 + arm * 12));
            assert(sis_ram_764 == (uint32_t)(ARM1_AT + (uint32_t)arm * 0x18u));
        }
    }

    printf("test_enemy: ok\n");
    return 0;
}
