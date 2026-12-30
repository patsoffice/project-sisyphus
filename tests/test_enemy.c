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
#include "romdata.h"
#include "display_mob.h"
#include "rng.h"
#include "romcall.h"
#include "sndcue.h"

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

/* $158AC, stubbed as it was before it was ours: linking src/sndcue.c
 * would bring the suppression word and the BIOS hop in to watch one
 * number. The landing's cue is the only output of its arm that is not a
 * field, so the count and the id are both read below. */
static int n_cue;
static int32_t cue[8];

/* $158AC ANSWERS NOW, and the answer is what $117B2's coin
 * path branches on. Nothing in this file reads it, so the
 * stub gives the suppressed path's 0. */
int32_t sis_sound_request(int32_t id)
{
    if (n_cue < (int)(sizeof cue / sizeof cue[0]))
        cue[n_cue] = id;
    n_cue++;
    return 0;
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

#define MAX_ADD 64
static int n_add;
static int32_t add_type[MAX_ADD];
static int32_t add_index[MAX_ADD];

/* The other half of the pair, and stubbed for the same reason: $1844A
 * hands a detaching record to the display list and what these groups
 * read is WHICH record and WHEN. */
void sis_mob_add(int32_t type, int32_t index)
{
    assert(n_add < MAX_ADD);
    add_type[n_add] = type;
    add_index[n_add] = index;
    n_add++;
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
 * confused: every value says where it came from.
 *
 * FOUR OF THE SIX TABLES ARE NOT STAGED ANY MORE. word2, byte4, byte5
 * and word6 are carried as C arrays, so a write at their old addresses
 * reaches nothing and staging them would only tell the next reader
 * that those values matter. Groups A and B compare the records against
 * the arrays instead. The two SELECTORS and the tables they point at
 * are still Atari's and still staged here. */
static void stage_tables(void)
{
    int i;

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
    n_cue = 0;
    memset(cue, 0, sizeof cue);
    sis_tile_x = 0;
    sis_tile_y = 0;
    sis_save_x = 0;
    sis_save_y = 0;
}

/* One detached tile at a tile pair, with a height: the shape $1881C
 * looks for. Its code is -1, which $186AC's own groups above show is
 * what a detached record holds. */
static struct sis_enemy_rec *detached(int i, int8_t tx, int8_t ty,
                                      int16_t h)
{
    struct sis_enemy_rec *e = &sis_enemyrec[i];

    e->delay = -1;
    e->tile_x = tx;
    e->tile_y = ty;
    e->height = h;
    return e;
}

/* The marble over a point: the published tile pair and the saved
 * position the landing arm shifts down to a tile. 19 bits is 16 of
 * fraction and 3 from pixels to tiles, so a tile of n is n << 19. */
static struct sis_player_rec *over(int8_t tx, int8_t ty, int16_t ground)
{
    struct sis_player_rec *p = &sis_slots[0];

    sis_tile_x = (uint16_t)(uint8_t)tx;
    sis_tile_y = (uint16_t)(uint8_t)ty;
    sis_save_x = (uint32_t)((int32_t)tx << 19);
    sis_save_y = (uint32_t)((int32_t)ty << 19);
    p->ground.w.whole = ground;
    p->vel_x.all = 0x4000;
    p->vel_y.all = 0x8000;
    return p;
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
        assert(sis_enemyrec[i].delay == (int16_t)0x5A5A);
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
         * SPLIT is what this still tests: the carried table holds
         * delays under 256 and the staged arm holds $7000 and up, so a
         * port reading past the split lands in the wrong thousands.
         *
         * THE FIRST 24 ARE COMPARED AGAINST THE TABLE and not against
         * staged values, because $186AC reads the carried array now and
         * a poke at $242C6 reaches nothing. What the array HOLDS is
         * checked by check_enemy_delays, which knows the stagger, and
         * on the board by diff_186ac. */
        for (i = 0; i < 0x18; i++)
            assert(sis_enemyrec[i].delay
                   == (int16_t)sis_enemy_delay[0][i]);
        for (i = 0x18; i < 0x24; i++)
            assert(sis_enemyrec[i].delay
                   == (int16_t)(0x7000 + 2 * 12 + (i - 0x18)));

        /* A4: the two bytes and the height, all three carried now and
         * so compared against their tables for the reason A3 gives. */
        for (i = 0; i < 0x24; i++) {
            assert(sis_enemyrec[i].tile_x == sis_lvl3_byte4[i]);
            assert(sis_enemyrec[i].tile_y == sis_lvl3_byte5[i]);
            assert(sis_enemyrec[i].height == sis_lvl3_word6[i]);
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

        /* B1: once per record, in order, with that record's pair,
         * which comes from the carried tables as A4 says. */
        assert(n_publish == 0x24);
        for (i = 0; i < 0x24; i++) {
            assert(saw_x[i] == sis_lvl3_byte4[i]);
            assert(saw_y[i] == sis_lvl3_byte5[i]);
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
            sis_enemyrec[i].delay = (int16_t)(0x1000 + i);
            sis_enemyrec[i].tile_x = 7;
            sis_enemyrec[i].tile_y = 8;
            sis_enemyrec[i].height = 9;
        }
        sis_enemyrec[3].delay = -1;
        sis_enemyrec[0x20].delay = -1;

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
            assert(sis_enemyrec[i].delay == 0);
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
            assert(sis_enemyrec[0x18].delay
                   == (int16_t)(0x7000 + arm * 12));
            assert(sis_ram_764 == (uint32_t)(ARM1_AT + (uint32_t)arm * 0x18u));
        }
    }

    /* ---- H: $1881C's two gates ------------------------------------- */
    {
        uint16_t lv;

        /* H1: ANY LEVEL BUT 3 ANSWERS 0 and reads no record. The level
         * word is zero based, so this is level 4 on the screen, the one
         * $186AC arms for. */
        for (lv = 0; lv < 6u; lv++) {
            struct sis_player_rec *p;

            reset();
            sis_ram_760 = 1;
            detached(0, 5, 7, 0x20);
            p = over(5, 7, 0x20);
            sis_level = lv;
            assert(sis_enemy_land(p) == (lv == 3u ? 1 : 0));
        }

        /* H2: AND SO DOES AN UNARMED LEVEL 3. The latch byte $186AC
         * owns gates the whole body: without it the records are stale
         * paint rather than tiles, which is the map's note for
         * sis_ram_760 from the other side. */
        {
            struct sis_player_rec *p;

            reset();
            sis_ram_760 = 0;
            detached(0, 5, 7, 0x20);
            p = over(5, 7, 0x20);
            assert(sis_enemy_land(p) == 0);
            assert(p->support_state == 0);
            assert(n_cue == 0);
        }
    }

    /* ---- I: which records match ------------------------------------ */
    {
        struct sis_player_rec *p;

        /* I1: A RECORD THAT HAS NOT DETACHED IS SKIPPED, whatever tile
         * it sits on. $1886E tests the code against -1 before either
         * tile byte, and a code of 0 is what a cleared record holds. */
        reset();
        sis_ram_760 = 1;
        detached(0, 5, 7, 0x20)->delay = 0;
        p = over(5, 7, 0x20);
        assert(sis_enemy_land(p) == 0);

        /* I2: AND SO IS ONE ON ANOTHER TILE, in either axis. */
        reset();
        sis_ram_760 = 1;
        detached(0, 6, 7, 0x20);
        p = over(5, 7, 0x20);
        assert(sis_enemy_land(p) == 0);

        reset();
        sis_ram_760 = 1;
        detached(0, 5, 8, 0x20);
        p = over(5, 7, 0x20);
        assert(sis_enemy_land(p) == 0);

        /* I3: ALL 36 ARE WALKED. A match in the last record answers 1,
         * which a loop bounded at 35 would miss. */
        reset();
        sis_ram_760 = 1;
        detached(0x23, 5, 7, 0x20);
        p = over(5, 7, 0x20);
        assert(sis_enemy_land(p) == 1);
    }

    /* ---- J: the landing arm ---------------------------------------- */
    {
        struct sis_player_rec *p;

        reset();
        sis_ram_760 = 1;
        rand_answer = 1;
        detached(4, 5, 7, 0x20);
        p = over(5, 7, 0x20);

        assert(sis_enemy_land(p) == 1);

        /* J1: THE POSITION COMES FROM THE SAVED PAIR, not from the
         * marble's own, and both longs go across whole. */
        assert(p->pos_x.all == sis_save_x);
        assert(p->pos_y.all == sis_save_y);

        /* J2: AND THE REST OF THE ARM. +$8 to $70000, the ground up by
         * twelve whole units, the support state to 2 and one cue. */
        assert(p->unk_08.all == 0x70000u);
        assert(p->ground.all == (uint32_t)(0x20u << 16) + 0xC0000u);
        assert(p->support_state == 2);
        assert(n_cue == 1 && cue[0] == 0x45);

        /* J3: THE VELOCITIES ARE HALVED AND KICKED, and TWO DRAWS ARE
         * TAKEN even though the first answer decides nothing. $4000 asr
         * 1 is $2000 and $8000 asr 1 is $4000, each plus $6000. The
         * count is what pins the discarded draw: a port that skipped it
         * would agree on both velocities here and leave every later
         * draw in the frame one step out of phase. */
        assert(p->vel_x.all == 0x2000u + 0x6000u);
        assert(p->vel_y.all == 0x4000u + 0x6000u);
        assert(n_13a98 == 2);
        assert(last_bound == 2);

        /* J4: AN ANSWER OF ZERO STILL KICKS X UP. This is the half of
         * the ROM's dirty-register quirk that a host can stage: the
         * first `tst.l` sees $FFFF in D0's high word from the loop's
         * own `moveq #-1`, so the first kick never goes negative. A
         * port that read the answer fails here, and the board's probe
         * at frame 7658 is where that was found. */
        reset();
        sis_ram_760 = 1;
        rand_answer = 0;
        detached(4, 5, 7, 0x20);
        p = over(5, 7, 0x20);
        assert(sis_enemy_land(p) == 1);
        assert(p->vel_x.all == 0x2000u + 0x6000u);

        /* J5: AND THE Y KICK FOLLOWS THE WHOLE LONG. With the answer at
         * zero and the stored x velocity's high word zero too, the test
         * is zero and y goes down. */
        assert(p->vel_y.all == (uint32_t)(0x4000 - 0x6000));

        /* J6: A BIG X VELOCITY OVERRIDES THE ANSWER. $40000 asr 1 plus
         * the kick is $26000, whose high word is 2, so the second
         * `tst.l` is non-zero however the draw came out and y goes up.
         * A port testing the answer alone fails this and nothing else
         * in the suite. */
        reset();
        sis_ram_760 = 1;
        rand_answer = 0;
        detached(4, 5, 7, 0x20);
        p = over(5, 7, 0x20);
        p->vel_x.all = 0x40000;
        assert(sis_enemy_land(p) == 1);
        assert(p->vel_x.all == 0x20000u + 0x6000u);
        assert(p->vel_y.all == 0x4000u + 0x6000u);
    }

    /* ---- K: the bounce arm, and what sends a match to it ----------- */
    {
        struct sis_player_rec *p;

        /* K1: A HEIGHT THAT DOES NOT MATCH BOUNCES INSTEAD. The tile
         * pairs agree, so this is the third test alone: the record's
         * height against the marble's whole ground word. */
        reset();
        sis_ram_760 = 1;
        detached(4, 5, 7, 0x21);
        p = over(5, 7, 0x20);
        assert(sis_enemy_land(p) == 1);
        assert(p->support_state == 0);
        assert(n_cue == 0);
        assert(p->vel_x.all == (uint32_t)-0x4000);
        assert(p->vel_y.all == (uint32_t)-0x8000);

        /* K2: AND SO DOES A DESTINATION TILE THAT DOES NOT. Here the
         * published tile matches and the saved position names another,
         * which is the pair of pairs the port has to keep apart: a port
         * reading the published tile for both lands here. */
        reset();
        sis_ram_760 = 1;
        detached(4, 5, 7, 0x20);
        p = over(5, 7, 0x20);
        sis_save_x = (uint32_t)(6 << 19);
        assert(sis_enemy_land(p) == 1);
        assert(p->support_state == 0);
        assert(n_cue == 0);

        /* K3: TWELVE UNITS ABOVE DOES NOT BOUNCE. $18942 is `ble` on 12
         * against the difference, so 11 bounces and 12 does not: the
         * record matched, the answer is still 1, and nothing moved. */
        reset();
        sis_ram_760 = 1;
        detached(4, 5, 7, 0x20);
        p = over(5, 7, (int16_t)(0x20 + 11));
        assert(sis_enemy_land(p) == 1);
        assert(p->vel_x.all == (uint32_t)-0x4000);

        reset();
        sis_ram_760 = 1;
        detached(4, 5, 7, 0x20);
        p = over(5, 7, (int16_t)(0x20 + 12));
        assert(sis_enemy_land(p) == 1);
        assert(p->vel_x.all == 0x4000u);
        assert(p->support_state == 0);

        /* K4: AND A MARBLE BELOW THE TILE BOUNCES, because the
         * difference is signed: the ROM sign-extends both words before
         * subtracting, so anything negative is under twelve. */
        reset();
        sis_ram_760 = 1;
        detached(4, 5, 7, 0x20);
        p = over(5, 7, (int16_t)(0x20 - 40));
        assert(sis_enemy_land(p) == 1);
        assert(p->vel_x.all == (uint32_t)-0x4000);

        /* K5: THE POSITION IS WRITTEN EVEN BY A MATCH THAT DOES
         * NEITHER. $1888C runs before the arms, so the saved pair lands
         * in the record whatever follows. */
        reset();
        sis_ram_760 = 1;
        detached(4, 5, 7, 0x20);
        p = over(5, 7, (int16_t)(0x20 + 12));
        p->pos_x.all = 0x11111111u;
        sis_save_x = (uint32_t)(5 << 19);
        assert(sis_enemy_land(p) == 1);
        assert(p->pos_x.all == sis_save_x);
    }

    printf("test_enemy: ok\n");
    return 0;
}
