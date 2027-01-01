/* Host groups for $175C8, the acid-pool overlap test.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "acid.h"
#include "heightfield.h"
#include "romdata.h" /* prototypes for the two stubs below */
#include "rng.h"         /* and for sis_rand */
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "screenpos.h"
#include "romcall.h"
#include "sndcue.h"
#include "setup.h"

/* An image for the two indirections off a pool's anim: the pool holds
 * the address of a pointer, and the pointer holds the frame's. */
/* BIG ENOUGH FOR THE SPAWN TABLES. $17346 reaches sis_acidlevtab at
 * $23D4A and the chains it names, so the image has to cover them; at
 * $400 every one of those reads ran off the end. The pool tests below
 * use the first page and nothing in between is touched. */
#define IMAGE_LEN 0x24200
/* A FRAME AND THE LIST THAT NAMES IT, in C. These were two spare image
 * addresses, because a cursor was an address and a frame was bytes at
 * one; both are objects now. */
static struct sis_frame acidframe;
/* FOUR ENTRIES, BECAUSE THE STEP ADVANCES BEFORE IT LOOKS: a one-entry
 * fixture ran off its end on the first call, where the image it
 * replaced had the next table behind it to read. */
static const struct sis_frame *acidlist[4];
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* The two callees, both the ROM's, counted and recorded. */
static int n_spawn;
static int32_t last_subop;
static const struct sis_player_rec *last_rec;
static int n_sound;
static int32_t last_sound;

/* The pointer cannot take a const: this stub stands in for the real
 * sis_rspawn, which writes through it, and a signature that disagrees
 * with setup.h is a different function. */
/* cppcheck-suppress constParameterPointer */
void sis_rspawn(struct sis_player_rec *rec, int32_t subop)
{
    n_spawn++;
    last_subop = subop;
    last_rec = rec;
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

/* WHAT A MISS ANSWERS. Not zero: the last live pool's right edge, low
 * byte, sign-extended. Group H is where that is explained; every other
 * group has to spell it too, because every group that stages a live
 * pool and expects a miss gets it. Writing `== 0` there was the first
 * draft and group C failed on the first run. */
#define EDGE(right) ((int32_t)(int8_t)(uint8_t)(right))

/* AND WHY NO GROUP HERE SAYS `!= 0`. A hit answers exactly 1 and a miss
 * answers an edge, so `!= 0` passes on BOTH and tests nothing. The
 * first draft of this file used it for every hit, and six of twenty
 * breaks came back green because of it: a probe narrowed to a point
 * still "hit", because the pool it then missed answered its own right
 * edge. Hits assert 1. Misses assert the edge. */

/* $1725A IS OURS NOW, so the walk calls sis_acid_step directly and the
 * seam these stubs sit on moved down to its own two callees. The packer
 * is the useful one: it runs for every LIVE record whether that record
 * advanced or not, so recording the pointer there still gives the walk
 * test what it had - which records arrived, in what order, and how
 * many. The mover runs only on a wrap and is counted apart.
 *
 * ONE STUB, AND IT IS FOR ONE OF OUR OWN ROUTINES rather than a ROM
 * thunk, the way tests/test_marble.c stands in for sis_retarget.
 *
 * THE DEEPER CHAIN CANNOT BE STUBBED AT ALL NOW. sis_acid_walk and
 * sis_acid_move are both in src/acid.c, which this test links, so a
 * stub for either is a duplicate definition rather than a seam. The
 * n_move counter that used to stand at the mover's thunk is gone with
 * it. Nothing is lost that the asserts do not already cover: an idle
 * record is pinned by n_step and by its bytes coming back unchanged,
 * and the chain below the step is compared against the board by
 * diff_1d1ec and diff_1d242 rather than counted here.
 *
 * sis_project IS STILL STUBBABLE because it lives in src/screenpos.c,
 * which this test does not link.
 * n_move still counts exactly what it counted before: sis_acid_step
 * reaches sis_acid_walk only on an animation wrap, and the walk calls
 * $1D242 unconditionally once it is there, so one count per wrap either
 * way. What changed is which name the test defines, not what it sees.
 * Linking the real sis_project would pull src/screenpos.c and its own
 * callees in to witness a walk, and diff_1778e covers the arithmetic
 * against the board instead.
 *
 * WHAT THIS COSTS THE TEST, stated rather than papered over: the stub
 * used to fire for a dead record too, so the walk's own indifference to
 * status was visible from out here. It is not any more - the step's
 * guard returns before either callee - so I1 below now pins the guard
 * instead, and the stride and order ride on live records. */
static int n_step;
static struct sis_acid_rec *stepped[16];

void sis_project(struct sis_acid_rec *rec)
{
    if (n_step < (int)(sizeof stepped / sizeof stepped[0])) {
        stepped[n_step] = rec;
    }
    n_step++;
}


/* $17346's five callees, stubbed for the same reason sis_project above
 * is: every one of them is ported C that lives in another file, and
 * linking heightfield.c and display_mob.c in here would drag the whole
 * extent rebuild into a test about the acid pools.
 *
 * THE MOB PAIR AND THE DRAW ARE WITNESSES and not just stubs. $17346
 * adds an index to the type $0E list for every pool it plants and
 * removes one for every pool it retires, so the two counts are what
 * say the array and the list agree. sis_rand records its calls because
 * the routine draws ONCE PER ENTRY, before the plant loop, and a port
 * that drew per pool is otherwise invisible from out here. */
static int n_publish;
static int n_ground;
static int n_rand;
static int n_add;
static int n_remove;
static int32_t add_type[16];
static int32_t add_index[16];
static int32_t rm_type[16];
static int32_t rm_index[16];
static uint32_t ans_ground;

static int seq;
static int pub_at;
static int gnd_at;

void sis_publish_point(const struct sis_player_rec *rec)
{
    (void)rec;
    n_publish++;
    pub_at = ++seq;
}

uint32_t sis_ground(int32_t rebuild)
{
    (void)rebuild;
    n_ground++;
    gnd_at = ++seq;
    return ans_ground;
}

int16_t sis_rand(int32_t bound)
{
    (void)bound;
    n_rand++;
    return 0;
}

void sis_mob_add(int32_t type, int32_t index)
{
    if (n_add < 16) {
        add_type[n_add] = type;
        add_index[n_add] = index;
    }
    n_add++;
}

void sis_mob_remove(int32_t type, int32_t index)
{
    if (n_remove < 16) {
        rm_type[n_remove] = type;
        rm_index[n_remove] = index;
    }
    n_remove++;
}

static struct sis_player_rec marble;

/* One pool, live, at (x,y), with a frame box of (ox,oy) by (ex,ey). */
static void pool(int i, int16_t x, int16_t y,
                 int8_t ox, int8_t oy, int8_t ex, int8_t ey)
{
    struct sis_acid_rec *p = &sis_acidrec[i];
    struct sis_frame *f = &acidframe;

    p->status = 1;
    p->index = (uint8_t)(0xA0 + i);
    p->pos_x.w.whole = x;
    p->pos_y.w.whole = y;
    acidlist[0] = &acidframe;
    acidlist[1] = &acidframe;
    acidlist[2] = &acidframe;
    acidlist[3] = SIS_FRAME_END;
    p->anim = acidlist;
    f->off_x = ox;
    f->off_y = oy;
    f->ext_x = ex;
    f->ext_y = ey;
}

static void reset(void)
{
    memset(image, 0, sizeof image);
    memset(sis_acidrec, 0, sizeof sis_acidrec);
    memset(&marble, 0, sizeof marble);
    sis_host_image = image;
    sis_level = 2;
    sis_pub_x = 100;
    sis_pub_y = 200;
    n_spawn = 0;
    n_sound = 0;
    last_subop = -1;
    last_sound = -1;
    last_rec = NULL;
    n_step = 0;
}

int main(void)
{
    /* ---- A: the level gate ----------------------------------------- */
    {
        /* A1: level 2 and level 5 look; everything else returns zero
         * WITHOUT looking, which the untouched pool proves. A pool is
         * staged right under the probe so a port that dropped the gate
         * would hit it and fail every assertion here at once. */
        static const uint16_t open_at[] = {2, 5};
        static const uint16_t shut_at[] = {0, 1, 3, 4, 6, 7};
        unsigned k;

        for (k = 0; k < sizeof open_at / sizeof open_at[0]; k++) {
            reset();
            sis_level = open_at[k];
            pool(0, 100, 200, 0, 0, 12, 12);
            assert(sis_acid_touch(&marble) == 1);
            assert(n_spawn == 1);
        }
        for (k = 0; k < sizeof shut_at / sizeof shut_at[0]; k++) {
            reset();
            sis_level = shut_at[k];
            pool(0, 100, 200, 0, 0, 12, 12);
            assert(sis_acid_touch(&marble) == 0);
            assert(n_spawn == 0);
            assert(sis_acidrec[0].anim_limit == 0);
        }
    }

    /* ---- B: what a hit does ---------------------------------------- */
    {
        reset();
        pool(3, 100, 200, 0, 0, 12, 12);

        assert(sis_acid_touch(&marble) == 1);

        /* B1: respawn sub-op NINE, with the marble's own record. */
        assert(n_spawn == 1);
        assert(last_subop == 9);
        assert(last_rec == &marble);

        /* B2: sound $5E. */
        assert(n_sound == 1);
        assert(last_sound == 0x5E);

        /* B3: THE POOL'S INDEX INTO THE MARBLE, which is how the
         * marble knows which pool. Staged as $A0 + i so a port that
         * copied the loop counter instead would read 3. */
        assert(marble.cls == 0xA3);

        /* B4: and $1C into the pool. */
        assert(sis_acidrec[3].anim_limit == 0x1C);
    }

    /* ---- C: the probe is seven wide, not a point ------------------- */
    {
        /* A pool one wide at x, so only a probe edge can reach it. The
         * near edge is x-3 and the far edge x+3, and a pool at x+3
         * is caught by the far edge alone: a port that tested the
         * point itself misses both of these. */
        reset();
        pool(0, 103, 200, 0, 0, 0, 12);
        assert(sis_acid_touch(&marble) == 1);

        reset();
        pool(0, 97, 200, 0, 0, 0, 12);
        assert(sis_acid_touch(&marble) == 1);

        /* C1: AND ONE PAST EITHER EDGE DOES NOT HIT, which is what
         * makes the two above a measurement of the width rather than
         * of "somewhere near". */
        reset();
        pool(0, 104, 200, 0, 0, 0, 12);
        assert(sis_acid_touch(&marble) == EDGE(104));
        assert(n_spawn == 0);

        reset();
        pool(0, 96, 200, 0, 0, 0, 12);
        assert(sis_acid_touch(&marble) == EDGE(96));
    }

    /* ---- D: the same on the y axis --------------------------------- */
    {
        reset();
        pool(0, 100, 203, 0, 0, 12, 0);
        assert(sis_acid_touch(&marble) == 1);

        reset();
        pool(0, 100, 204, 0, 0, 12, 0);
        assert(sis_acid_touch(&marble) == EDGE(100 + 12));

        /* D1: AND AN X HIT WITH A Y MISS IS A MISS. Without this the
         * two axes could be tested as one. */
        reset();
        pool(0, 100, 260, 0, 0, 12, 12);
        assert(sis_acid_touch(&marble) == EDGE(100 + 12));
        assert(n_spawn == 0);
    }

    /* ---- E: the frame's box moves the pool's span ------------------ */
    {
        /* The offsets are SIGNED and they shift the span: a pool at
         * x = 120 with off_x = -20 spans 100 to 112 and catches the
         * probe, where the same pool with off_x = 0 does not. */
        reset();
        pool(0, 120, 200, 0, 0, 12, 12);
        assert(sis_acid_touch(&marble) == EDGE(120 + 12));

        reset();
        pool(0, 120, 200, -20, 0, 12, 12);
        assert(sis_acid_touch(&marble) == 1);

        /* E1: and the extent is added to the SHIFTED edge, not to the
         * record's own position. A pool at 80 with off_x 0 and ext_x
         * 12 reaches 92 and misses; shift it by +10 and it reaches
         * 102 and hits. A port that computed right as pos + ext would
         * get both of these backwards. */
        reset();
        pool(0, 80, 200, 0, 0, 12, 12);
        assert(sis_acid_touch(&marble) == EDGE(80 + 12));

        reset();
        pool(0, 80, 200, 10, 0, 12, 12);
        assert(sis_acid_touch(&marble) == 1);
    }

    /* ---- F: the -1 sentinel's default box -------------------------- */
    {
        /* With the frame pointer -1 the box is (-2,-2) by 12 by 12, so
         * a pool at 105 spans 103 to 115 and catches the probe's far
         * edge. Staged against a REAL frame of (0,0,0,0) at the same
         * place, which spans 105 to 105 and misses: the two differ only
         * in the sentinel, so a port that ignored it fails here. */
        reset();
        pool(0, 105, 200, 0, 0, 0, 0);
        assert(sis_acid_touch(&marble) == EDGE(105));

        reset();
        pool(0, 105, 200, 0, 0, 0, 0);
        acidlist[0] = SIS_FRAME_END;
        assert(sis_acid_touch(&marble) == 1);

        /* F1: and the default's TWELVE, not just its offset. A pool at
         * 114 spans 112 to 124 under the default and still catches the
         * far edge; with an extent of 2 it would start at 112 and end
         * at 114, which also hits, so the discriminating pool is one
         * at 90: 88 to 100 catches the NEAR edge at 97 only because
         * the extent is 12. */
        reset();
        pool(0, 90, 200, 0, 0, 0, 0);
        acidlist[0] = SIS_FRAME_END;
        assert(sis_acid_touch(&marble) == 1);
    }

    /* ---- G: the walk ------------------------------------------------ */
    {
        /* G1: AN IDLE POOL IS SKIPPED even when it sits under the
         * probe.
         *
         * SKIPPED MEANS INDISTINGUISHABLE FROM ABSENT, which is a
         * stronger claim than a fixed answer and is why the empty
         * table is measured first rather than written down: a walk
         * that failed to skip would answer EDGE(100 + 12) here.
         *
         * AND THE ANSWER IS NONZERO, which used to read `== 0`. With
         * no live pool the routine never computes an edge, and Atari's
         * $176C4 then returns whatever D2 was left holding: measured
         * over a full playthrough, 539 calls with the level gate open
         * and no pool live, D2 was $400692 every time, so the ROM
         * answers $FFFFFF92 and the caller runs the query. Only the
         * nonzero-ness is reproducible, never the value, so that is
         * all either side asserts. tests/phosphor/diff_175c8.rhai
         * pins the same thing against the board. */
        int32_t empty;

        reset();
        empty = sis_acid_touch(&marble);
        assert(empty != 0);
        assert(n_spawn == 0);

        reset();
        pool(0, 100, 200, 0, 0, 12, 12);
        sis_acidrec[0].status = 0;
        assert(sis_acid_touch(&marble) == empty);
        assert(n_spawn == 0);

        /* G2: ALL SEVEN ARE WALKED. The last one hits, which a loop
         * bound of six would miss. */
        reset();
        pool(6, 100, 200, 0, 0, 12, 12);
        assert(sis_acid_touch(&marble) == 1);
        assert(marble.cls == 0xA6);

        /* G3: AND IT STOPS AT THE FIRST HIT. Two pools under the probe,
         * and only the earlier one is marked. */
        reset();
        pool(2, 100, 200, 0, 0, 12, 12);
        pool(5, 100, 200, 0, 0, 12, 12);
        assert(sis_acid_touch(&marble) == 1);
        assert(n_spawn == 1);
        assert(sis_acidrec[2].anim_limit == 0x1C);
        assert(sis_acidrec[5].anim_limit == 0);
    }

    /* ---- H: the answer is the last right edge, not zero ------------- */
    {
        /* THIS IS ATARI'S BUG AND THE PORT KEEPS IT. D2 carries each
         * pool's right edge and then the hit flag, and $176C4 returns
         * its low byte. A live pool nowhere near the probe therefore
         * makes this routine answer NONZERO, and $123E0 reads any
         * nonzero as a hit.
         *
         * A pool at 1000 spans 1000 to 1012: $3F4 low byte $F4, which
         * sign-extends to -12. Nowhere near the probe at 100, and the
         * answer is not zero. */
        reset();
        pool(0, 1000, 200, 0, 0, 12, 12);
        assert(sis_acid_touch(&marble) == -12);
        assert(n_spawn == 0);

        /* H1: AND IT IS THE LAST POOL EXAMINED, not the first. Two
         * live pools, neither overlapping; the answer is the second
         * one's edge. 0x200 + 12 = 0x20C, low byte $0C. */
        reset();
        pool(0, 1000, 200, 0, 0, 12, 12);
        pool(4, 0x200, 200, 0, 0, 12, 12);
        assert(sis_acid_touch(&marble) == 0x0C);

        /* H2: WHICH CAN ALSO BE ZERO, by accident, when the edge's low
         * byte happens to be zero. A pool at $2F4 spans to $300. The
         * caller then reads a miss, correctly, for the wrong reason. */
        reset();
        pool(0, 0x2F4, 200, 0, 0, 12, 12);
        assert(sis_acid_touch(&marble) == 0);
    }

    /* ---- I: $17230, the walk over all seven pools ------------------- */
    {
        int i;

        /* I0: SEVEN CALLS, IN ORDER, ONE PER RECORD. The stride is the
         * struct's and the count the map's, so what this pins is that
         * neither was turned into something else: a halved stride, a
         * reversed walk and an eighth call all change this list. Every
         * record is staged live, because the step returns before the
         * packer on an idle one and a dead set would show nothing. */
        reset();
        for (i = 0; i < 7; i++) {
            pool(i, (int16_t)(0x100 * (i + 1)), 200, 0, 0, 12, 12);
        }
        sis_acid_step_all();
        assert(n_step == 7);
        for (i = 0; i < 7; i++) {
            assert(stepped[i] == &sis_acidrec[i]);
        }

        /* I0b: AND THE STRIDE LANDED ON EACH RECORD'S OWN BYTES. The
         * order above comes from the pointers the walk passed; this
         * comes from what the step then did to them. Each pool's limit
         * is 0 from the memset, so every one reaches the advance and
         * moves its cursor one long - a walk that stepped half a
         * record would leave some of these untouched and move bytes
         * inside a neighbor instead. */
        for (i = 0; i < 7; i++) {
            assert(sis_acidrec[i].anim == acidlist + 1);
            assert(sis_acidrec[i].tick == 0);
        }

        /* I1: AN IDLE RECORD IS THE STEP'S OWN GATE. $17230 tests
         * nothing before it starts - not the level, which
         * sis_acid_touch above does test, and not a record's status.
         * Seven records are still handed over; what stops is the work,
         * at sis_acid_step's first test, so neither callee is reached
         * and the records come back exactly as they went in. */
        reset();
        sis_level = 0;
        for (i = 0; i < 7; i++) {
            sis_acidrec[i].status = 0;
            sis_acidrec[i].tick = 9;
        }
        sis_acid_step_all();
        assert(n_step == 0);
        for (i = 0; i < 7; i++) {
            assert(sis_acidrec[i].tick == 9);
        }

        /* I2: A MIXED SET, which pins the walk's positions and not just
         * its length. Three live pools at 0, 3 and 6 reach the packer
         * and the four idle ones between them do not, so the records
         * that arrive are those three in that order - a reversed walk
         * or a wrong stride puts different pools in the list. */
        reset();
        pool(0, 100, 200, 0, 0, 12, 12);
        pool(3, 0x200, 200, 0, 0, 12, 12);
        pool(6, 0x300, 200, 0, 0, 12, 12);
        sis_acid_step_all();
        assert(n_step == 3);
        assert(stepped[0] == &sis_acidrec[0]);
        assert(stepped[1] == &sis_acidrec[3]);
        assert(stepped[2] == &sis_acidrec[6]);
    }

    /* J: $17346, THE BAND CROSSING. The board differential covers both
     * arms, the sweep and the random draw; what it cannot see is the
     * ORDER of sis_publish_point and sis_ground, because the height
     * table it stages makes the ground answer zero either way. Both are
     * stubs here, so the order is simply observable.
     *
     * THE SHIPPED LEVEL 6 LIST IS THE FIXTURE. It used to stage an
     * entry and a chain into the image at the addresses the ROM reads
     * them from; sis_acidspawn is a C array now and this binary links
     * src/romdata.c, so the data it would have staged over is the data
     * under test. Level 6's four entries are the only ones in the
     * cartridge that name a route of their own, which is what this case
     * is about: the two spanning $06..$20 both fire on a crossing into
     * $06 and neither draws from the random tables. */
    {
        reset();
        n_publish = 0;
        n_ground = 0;
        n_rand = 0;
        n_add = 0;
        n_remove = 0;
        seq = 0;
        pub_at = 0;
        gnd_at = 0;
        ans_ground = 0x1234u;
        sis_level = 5;

        /* Arriving at $06 from below. Entries 0 and 1 span $00..$19, so
         * $06 is neither of their bounds and they are passed over. */
        sis_acid_cross(0x05, 0x06);

        assert(n_publish == 2);
        assert(n_ground == 2);
        assert(pub_at < gnd_at);  /* publish, THEN ground, on each */
        assert(n_rand == 0);      /* an entry with a route draws none */
        assert(n_add == 2);
        assert(add_type[0] == 0x0E);
        assert(add_type[1] == 0x0E);

        /* sis_acidfree answers the LAST free slot, so the first pool
         * goes in record 6 and the second in record 5, and the index
         * each registers is its own record's. */
        assert(sis_acidrec[6].status == 1u);
        assert(sis_acidrec[5].status == 1u);
        assert(add_index[0] == (int32_t)sis_acidrec[6].index);
        assert(add_index[1] == (int32_t)sis_acidrec[5].index);
        assert(sis_acidrec[6].region == 0x1Eu);
        assert(sis_acidrec[6].band_lo == 0x06);
        assert(sis_acidrec[6].band_hi == 0x20);
        assert(sis_acidrec[6].path_start == sis_acidpath2);
        assert(sis_acidrec[5].path_start == sis_acidpath3);
        assert(sis_acidrec[6].ground.all == 0x1234u);

        /* THE ROUTE IS WHERE THE POOL STARTS: node 0 of each is the
         * spawn tile, so a port that planted the cursor one route over
         * would place the pool in the wrong corner. */
        assert(sis_acidrec[6].pos_x.all
               == (uint32_t)((int32_t)sis_acidpath2[0].x << 19));
        assert(sis_acidrec[5].pos_x.all
               == (uint32_t)((int32_t)sis_acidpath3[0].x << 19));

        /* And the sweep takes them away again when the crossing leaves
         * the span they were spawned for, telling the mob list as it
         * goes. */
        n_remove = 0;
        sis_acid_cross(0x20, 0x21);
        assert(sis_acidrec[6].status == 0u);
        assert(sis_acidrec[5].status == 0u);
        assert(n_remove == 2);
        assert(rm_type[0] == 0x0E);
    }

    printf("test_acid: ok\n");
    return 0;
}
