/* Host groups for $15A12, the marble spawn on a region move, and
 * $1599A, the free record it asks for.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "display_mob.h"
#include "heightfield.h"
#include "marble.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "screenpos.h"
#include "romcall.h"

/* THE SPAWN LISTS AND THE PATHS LIVE IN THE IMAGE, because the port
 * reaches them the way the ROM does: a long out of sis_marbspawn, then
 * bytes through it. The records do NOT: the allocator hands back an
 * address, and on a host the only addresses that resolve are inside the
 * image, so the fixture allocates image records and the second pass
 * walks the real sis_marbrec array. Those are two different pieces of
 * memory here and one on the board, which is what lets a group tell the
 * first pass's writes from the second pass's reads. */
#define IMAGE_LEN 0x30000
#define REC_AT 0x2F000   /* two records the allocator can answer with */
#define LIST_AT 0x28000  /* a spawn list of our own */
#define PATH_AT 0x29000  /* a path of our own */
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

static int32_t pred_answer;
static int n_pred;
static uint32_t pred_saw[16];

int32_t sis_rom_159d8(const uint8_t *entry)
{
    if (n_pred < 16) {
        pred_saw[n_pred] = SIS_OFF(entry);
    }
    n_pred++;
    return pred_answer;
}

#define MAX_CALLS 8
static int n_15bd0;
static uint32_t bd0_rec[MAX_CALLS];
static int32_t bd0_a[MAX_CALLS];
static int32_t bd0_b[MAX_CALLS];

/* cppcheck-suppress constParameterPointer */
void sis_rom_15bd0(struct sis_marble_rec *rec, int32_t a, int32_t b)
{
    assert(n_15bd0 < MAX_CALLS);
    bd0_rec[n_15bd0] = SIS_OFF(rec);
    bd0_a[n_15bd0] = a;
    bd0_b[n_15bd0] = b;
    n_15bd0++;
}

/* $1BAB2, stubbed. WHAT IT RECORDS IS THE TWO CELLS AS IT FOUND THEM,
 * because the poison written just before the call is the only reason
 * its answer belongs to this record. */
static int n_query;
static int16_t query_tile_x;
static int16_t query_tile_y;
static uint32_t query_pos_x;

void sis_query_point(const struct sis_player_rec *rec)
{
    query_tile_x = (int16_t)sis_tile_x;
    query_tile_y = (int16_t)sis_tile_y;
    query_pos_x = ((const struct sis_marble_rec *)(const void *)rec)->pos_x.all;
    n_query++;
}

static uint32_t ground_answer;
static int n_ground;
static int32_t ground_arg;

uint32_t sis_ground(int32_t rebuild)
{
    ground_arg = rebuild;
    n_ground++;
    return ground_answer;
}

/* $1B9CC, stubbed. It runs AFTER the field writes, so what it sees of
 * the record is what a group can pin the order with. */
static int n_track;
static int32_t track_arg;
static uint8_t track_saw_status;
static uint8_t track_saw_mode;
static uint16_t track_saw_sight0;

/* cppcheck-suppress constParameterPointer */
void sis_screen_track(struct sis_player_rec *rec, int32_t refresh)
{
    const struct sis_marble_rec *m =
        (const struct sis_marble_rec *)(const void *)rec;

    track_arg = refresh;
    track_saw_status = m->status;
    track_saw_mode = m->mode;
    track_saw_sight0 = m->sight[0].first;
    n_track++;
}

static int n_add;
static int32_t add_type[MAX_CALLS];
static int32_t add_index[MAX_CALLS];

void sis_mob_add(int32_t type, int32_t index)
{
    assert(n_add < MAX_CALLS);
    add_type[n_add] = type;
    add_index[n_add] = index;
    n_add++;
}

static void wr32(uint32_t at, uint32_t v)
{
    image[at] = (uint8_t)(v >> 24);
    image[at + 1] = (uint8_t)(v >> 16);
    image[at + 2] = (uint8_t)(v >> 8);
    image[at + 3] = (uint8_t)v;
}

/* One spawn entry at LIST_AT + i*8. */
static void entry(int i, uint8_t lo, uint8_t hi, uint32_t path, uint8_t region)
{
    uint32_t at = LIST_AT + (uint32_t)i * 8u;

    image[at] = lo;
    image[at + 1] = hi;
    wr32(at + 2, path);
    image[at + 6] = region;
    image[at + 7] = 0;
}

static void endlist(int i)
{
    image[LIST_AT + (uint32_t)i * 8u] = 0xFF;
}

static struct sis_marble_rec *imgrec(int i)
{
    return (struct sis_marble_rec *)(void *)
           &image[REC_AT + (unsigned)i * 0x7Cu];
}

static void reset(void)
{
    memset(image, 0, sizeof image);
    memset(sis_marbrec, 0, sizeof sis_marbrec);
    sis_host_image = image;
    sis_level = 1;
    /* Level 1's long points at our own list. */
    wr32(SIS_MARBSPAWN_ADDR + 4u, LIST_AT);
    /* A path whose leading pair is identifiable. */
    image[PATH_AT] = 0x14;
    image[PATH_AT + 1] = 0x22;
    /* The path the routine singles out, staged where the ROM has it. */
    image[SIS_MARBPATH_26E_ADDR] = 0x28;
    image[SIS_MARBPATH_26E_ADDR + 1] = 0x23;
    /* TYPE $02'S ENTRY TABLE POINTS AT OUR TWO RECORDS, because that is
     * where the allocator reads them from, and record 1 is staged in
     * play so that the free one it answers with is record 0. Both free
     * and it answers the SECOND, which group F is about. */
    wr32(SIS_EXTAB_T2_ADDR, REC_AT);
    wr32(SIS_EXTAB_T2_ADDR + 4u, REC_AT + 0x7Cu);
    imgrec(1)->status = 1;
    pred_answer = 0;
    ground_answer = 0x1234ABCDu;
    n_pred = 0;
    n_15bd0 = 0;
    n_query = 0;
    n_ground = 0;
    n_track = 0;
    n_add = 0;
    sis_tile_x = 0x7777u;
    sis_tile_y = 0x6666u;
}

int main(void)
{
    int i;

    /* ---- A: one entry fires, and every field it writes -------------- */
    {
        struct sis_marble_rec *r;

        reset();
        entry(0, 0x10, 0x20, PATH_AT, 0x07);
        endlist(1);
        /* EVERY FIELD THE ROUTINE CLEARS IS POISONED FIRST, or a
         * missing clear is indistinguishable from a zeroed fixture:
         * dropping trail[1] and dropping two of the five sight triples
         * both passed this group while it only read zeros back out of
         * memory that was already zero. */
        memset(imgrec(0), 0x5A, 0x7C);
        /* EXCEPT THE LIVENESS BYTE: the allocator reads it, and a $5A
         * there is a record in play, which leaves the entry nothing to
         * spawn into. */
        imgrec(0)->status = 0;
        imgrec(0)->index = 0x9B;
        imgrec(0)->trail[2].all = 0xDEADBEEFu;

        sis_marble_spawn(0x05, 0x10);

        r = imgrec(0);

        /* A1: THE PATH IS STORED TWICE. */
        assert(r->path == PATH_AT);
        assert(r->path_start == PATH_AT);

        /* A2: the region comes from the entry's +$6, and the bounds
         * from its first two bytes, sign extended. */
        assert(r->region == 0x07);
        assert(r->bound_lo == 0x10);
        assert(r->bound_hi == 0x20);

        /* A3: THE POSITION COMES THROUGH THE PATH, not from the entry:
         * each byte shifted left $13 with $40000 added, which centers
         * the marble in its tile. */
        assert(r->pos_x.all == (uint32_t)((0x14 << 0x13) + 0x40000));
        assert(r->pos_y.all == (uint32_t)((0x22 << 0x13) + 0x40000));

        /* A4: the ground is $1CC62's answer, asked with zero. */
        assert(n_ground == 1);
        assert(ground_arg == 0);
        assert(r->ground.all == 0x1234ABCDu);

        /* A5: THE CELLS WERE POISONED BEFORE THE QUERY. Without this
         * the query answers against whatever the last caller left. */
        assert(n_query == 1);
        assert(query_tile_x == -1);
        assert(query_tile_y == -1);

        /* A6: AND THE POSITION WAS ALREADY WRITTEN when it ran. */
        assert(query_pos_x == (uint32_t)((0x14 << 0x13) + 0x40000));

        /* A7: the rest of the fields. */
        assert(r->unk_6c == -1);
        assert(r->vel_x.all == 0);
        assert(r->vel_y.all == 0);
        assert(r->status == 1);
        assert(r->mode == 0x20);
        assert(r->res_36 == 0);
        assert(r->res_67 == 0);
        assert(r->res_56 == 0);
        assert(r->res_58 == 0);

        /* A8: FIVE SIGHT TRIPLES CLEARED, first word only, and the
         * other two words of each left as they were. */
        for (i = 0; i < 5; i++)
            assert(r->sight[i].first == 0);

        /* A9: TRAIL[0] AND TRAIL[1] CLEARED, TRAIL[2] NOT. */
        assert(r->trail[0].all == 0);
        assert(r->trail[1].all == 0);
        assert(r->trail[2].all == 0xDEADBEEFu);

        /* A10: the display list is told, as type 2, by the record's own
         * index sign extended from a byte. */
        assert(n_add == 1);
        assert(add_type[0] == 2);
        /* AND THE INDEX IS NEGATIVE AS A SIGNED BYTE, which is the
         * only way this says anything: $9B widened unsigned is 155 and
         * widened the ROM's way is -101. */
        assert(add_index[0] == -101);

        /* A11: AND $1B9CC RAN LAST, with the record already filled. */
        assert(n_track == 1);
        assert(track_arg == 0);
        assert(track_saw_status == 1);
        assert(track_saw_mode == 0x20);
        assert(track_saw_sight0 == 0);
    }

    /* ---- B: the range test ------------------------------------------ */
    {
        /* `to` must BE one of the two bounds and `from` must be OUTSIDE
         * the range. Each row is from, to, and whether it fires. */
        static const struct { uint8_t from, to; int fires; } rows[] = {
            {0x05, 0x10, 1},   /* below, arriving at the low bound */
            {0x05, 0x20, 1},   /* below, arriving at the high bound */
            {0x30, 0x10, 1},   /* above, arriving at the low bound */
            {0x30, 0x20, 1},   /* above, arriving at the high bound */
            {0x05, 0x18, 0},   /* inside the range is not a bound */
            {0x05, 0x11, 0},   /* one past the low bound */
            {0x05, 0x1F, 0},   /* one short of the high bound */
            {0x10, 0x20, 0},   /* FROM AT THE LOW BOUND: inside */
            {0x20, 0x10, 0},   /* FROM AT THE HIGH BOUND: inside */
            {0x18, 0x10, 0},   /* from inside */
            {0x0F, 0x10, 1},   /* one below the low bound is outside */
            {0x21, 0x20, 1},   /* one above the high bound is outside */
        };
        unsigned k;

        for (k = 0; k < sizeof rows / sizeof rows[0]; k++) {
            reset();
            entry(0, 0x10, 0x20, PATH_AT, 0x07);
            endlist(1);
            sis_marble_spawn(rows[k].from, rows[k].to);
            assert(n_add == (rows[k].fires ? 1 : 0));
            assert(imgrec(0)->status == (rows[k].fires ? 1 : 0));
        }
    }

    /* ---- C: the singled-out path ------------------------------------ */
    {
        struct sis_marble_rec *r;

        /* C1: a record on that one path has its HIGH bound lowered by
         * $10, and nothing else changes. */
        reset();
        entry(0, 0x10, 0x20, SIS_MARBPATH_26E_ADDR, 0x07);
        endlist(1);
        sis_marble_spawn(0x05, 0x10);
        r = imgrec(0);
        assert(r->bound_lo == 0x10);
        assert(r->bound_hi == 0x20 - 0x10);
        /* AND ITS POSITION COMES FROM THAT PATH'S OWN PAIR. */
        assert(r->pos_x.all == (uint32_t)((0x28 << 0x13) + 0x40000));
        assert(r->pos_y.all == (uint32_t)((0x23 << 0x13) + 0x40000));

        /* C2: one byte away is not that path. */
        reset();
        entry(0, 0x10, 0x20, SIS_MARBPATH_26E_ADDR + 1u, 0x07);
        endlist(1);
        sis_marble_spawn(0x05, 0x10);
        assert(imgrec(0)->bound_hi == 0x20);
    }

    /* ---- D: the predicate and the allocator ------------------------- */
    {
        /* D1: A NONZERO PREDICATE SKIPS THE ENTRY, and it is handed the
         * entry's own address. */
        reset();
        entry(0, 0x10, 0x20, PATH_AT, 0x07);
        endlist(1);
        pred_answer = 1;
        sis_marble_spawn(0x05, 0x10);
        assert(n_pred == 1);
        assert(pred_saw[0] == LIST_AT);
        assert(n_add == 0);

        /* D2: A FULL ALLOCATOR ENDS THE WHOLE WALK, not just the entry.
         * Three entries, all of which would fire; none does, and the
         * predicate is never even asked. BOTH RECORDS ARE IN PLAY here,
         * which is what makes the allocator answer -1. */
        reset();
        imgrec(0)->status = 1;
        entry(0, 0x10, 0x20, PATH_AT, 0x07);
        entry(1, 0x10, 0x20, PATH_AT, 0x07);
        entry(2, 0x10, 0x20, PATH_AT, 0x07);
        endlist(3);
        sis_marble_spawn(0x05, 0x10);
        assert(n_pred == 0);
        assert(n_add == 0);

        /* D3: A SPAWN CONSUMES THE RECORD IT WAS GIVEN, so the walk runs
         * out partway. Two entries that both fire and one free record:
         * the first spawns, and the second finds the allocator empty
         * because the spawn wrote the liveness byte the allocator reads.
         *
         * THIS IS THE GROUP THE CALL COUNTER USED TO BE. While $1599A
         * was a stub the fixture could say how many times it was asked,
         * and that is gone with the stub; what the real allocator gives
         * back instead is this, which the stub could not stage at all. */
        reset();
        entry(0, 0x10, 0x20, PATH_AT, 0x07);
        entry(1, 0x10, 0x20, PATH_AT, 0x07);
        endlist(2);
        sis_marble_spawn(0x05, 0x10);
        assert(n_add == 1);
        assert(imgrec(0)->status == 1);

        /* D4: and with both records free, both entries spawn. */
        reset();
        imgrec(1)->status = 0;
        entry(0, 0x10, 0x20, PATH_AT, 0x07);
        entry(1, 0x10, 0x20, PATH_AT, 0x07);
        endlist(2);
        sis_marble_spawn(0x05, 0x10);
        assert(n_add == 2);
        assert(imgrec(0)->status == 1);
        assert(imgrec(1)->status == 1);
    }

    /* ---- E: the walk ------------------------------------------------- */
    {
        /* E1: AN EMPTY LIST SPAWNS NOTHING. It used to say more, that
         * the terminator is read before the allocator is asked, and that
         * was the stub's counter talking; a free record left free says
         * the same thing only if something would have consumed it. */
        reset();
        endlist(0);
        sis_marble_spawn(0x05, 0x10);
        assert(n_add == 0);
        assert(imgrec(0)->status == 0);

        /* E2: the step is eight bytes. Two entries, the second firing,
         * and its address is what the predicate saw. */
        reset();
        entry(0, 0x40, 0x50, PATH_AT, 0x07);
        entry(1, 0x10, 0x20, PATH_AT, 0x07);
        endlist(2);
        sis_marble_spawn(0x05, 0x10);
        assert(n_pred == 2);
        assert(pred_saw[1] == LIST_AT + 8u);

        /* E3: THE LEVEL CHOOSES THE LIST, by four times the level word.
         * Level 3's long points somewhere else, which is empty. */
        reset();
        sis_level = 3;
        wr32(SIS_MARBSPAWN_ADDR + 3u * 4u, LIST_AT + 0x100u);
        image[LIST_AT + 0x100u] = 0xFF;
        entry(0, 0x10, 0x20, PATH_AT, 0x07);
        endlist(1);
        sis_marble_spawn(0x05, 0x10);
        assert(n_add == 0);
    }

    /* ---- F: the second pass ------------------------------------------ */
    {
        /* It walks the REAL array, so the first pass cannot reach these
         * records on a host and the two passes are cleanly separated.
         *
         * `from` must equal a bound and `to` must be strictly past it
         * on the far side: below the low bound, above the high. */
        static const struct {
            uint8_t from, to; int16_t lo, hi; int fires;
        } rows[] = {
            {0x10, 0x05, 0x10, 0x20, 1},  /* at the low bound, going below */
            {0x20, 0x30, 0x10, 0x20, 1},  /* at the high bound, going above */
            {0x10, 0x20, 0x10, 0x20, 0},  /* at the low bound, going UP */
            {0x20, 0x10, 0x10, 0x20, 0},  /* at the high bound, going DOWN */
            {0x10, 0x10, 0x10, 0x20, 0},  /* no move at all */
            {0x20, 0x20, 0x10, 0x20, 0},
            {0x18, 0x05, 0x10, 0x20, 0},  /* from is not a bound */
            {0x11, 0x05, 0x10, 0x20, 0},  /* one off the low bound */
            {0x10, 0x0F, 0x10, 0x20, 1},  /* one below is still below */
            {0x20, 0x21, 0x10, 0x20, 1},
        };
        unsigned k;

        for (k = 0; k < sizeof rows / sizeof rows[0]; k++) {
            reset();
            endlist(0);
            sis_marbrec[0].status = 1;
            sis_marbrec[0].bound_lo = rows[k].lo;
            sis_marbrec[0].bound_hi = rows[k].hi;
            sis_marble_spawn(rows[k].from, rows[k].to);
            assert(n_15bd0 == (rows[k].fires ? 1 : 0));
            if (rows[k].fires) {
                assert(bd0_rec[0] == SIS_OFF(&sis_marbrec[0]));
                assert(bd0_a[0] == 0);
                assert(bd0_b[0] == 1);
            }
        }

        /* F1: A DEAD RECORD IS SKIPPED however well its bounds match. */
        reset();
        endlist(0);
        sis_marbrec[0].status = 0;
        sis_marbrec[0].bound_lo = 0x10;
        sis_marbrec[0].bound_hi = 0x20;
        sis_marble_spawn(0x10, 0x05);
        assert(n_15bd0 == 0);

        /* F2: BOTH RECORDS ARE WALKED, in order. */
        reset();
        endlist(0);
        for (i = 0; i < 2; i++) {
            sis_marbrec[i].status = 1;
            sis_marbrec[i].bound_lo = 0x10;
            sis_marbrec[i].bound_hi = 0x20;
        }
        sis_marble_spawn(0x10, 0x05);
        assert(n_15bd0 == 2);
        assert(bd0_rec[0] == SIS_OFF(&sis_marbrec[0]));
        assert(bd0_rec[1] == SIS_OFF(&sis_marbrec[1]));

        /* F3: AND IT RUNS EVEN WHEN THE LIST SPAWNED SOMETHING, which a
         * port that returned after the first pass would skip. */
        reset();
        entry(0, 0x40, 0x50, PATH_AT, 0x07);
        endlist(1);
        sis_marbrec[1].status = 1;
        sis_marbrec[1].bound_lo = 0x10;
        sis_marbrec[1].bound_hi = 0x20;
        sis_marble_spawn(0x10, 0x05);
        assert(n_15bd0 == 1);
        assert(bd0_rec[0] == SIS_OFF(&sis_marbrec[1]));
    }

    /* ---- G: the arguments are bytes ---------------------------------- */
    {
        /* $15A16 and $15A1A read the LOW BYTE of each long, so the high
         * bits cannot reach the comparisons. */
        reset();
        entry(0, 0x10, 0x20, PATH_AT, 0x07);
        endlist(1);
        sis_marble_spawn(0x7F00, (int32_t)0x1234FF10);
        assert(n_add == 1);

        /* AND THEY ARE SIGNED. A bound of $F0 is -16, which $80 as a
         * signed byte is below. */
        reset();
        entry(0, 0xF0, 0xFA, PATH_AT, 0x07);
        endlist(1);
        sis_marble_spawn(0x80, 0xF0);
        assert(n_add == 1);
        assert(imgrec(0)->bound_lo == -16);
        assert(imgrec(0)->bound_hi == -6);
    }

    /* ---- H: $1599A on its own ---------------------------------------- */
    {
        /* H1: BOTH FREE ANSWERS THE SECOND. The walk does not stop at
         * the one it found, so record 1 replaces record 0's answer. A
         * port that broke out of the loop returns REC_AT here. */
        reset();
        imgrec(1)->status = 0;
        assert(sis_marble_free() == REC_AT + 0x7Cu);

        /* H2: with the second in play it is the first. */
        reset();
        assert(sis_marble_free() == REC_AT);

        /* H3: and with both in play, -1. */
        reset();
        imgrec(0)->status = 1;
        assert(sis_marble_free() == 0xFFFFFFFFu);

        /* H4: THE RECORDS COME OUT OF THE ENTRY TABLE, not off a stride
         * from $4009A4. Point entry 1 somewhere else entirely and the
         * answer follows the pointer: a port that walked the base by
         * $7C answers REC_AT + $7C here, which is in play. */
        reset();
        wr32(SIS_EXTAB_T2_ADDR + 4u, REC_AT + 0x400u);
        imgrec(1)->status = 1;
        image[REC_AT + 0x400u + 0x18u] = 0;
        assert(sis_marble_free() == REC_AT + 0x400u);

        /* H5: ONLY THE LIVENESS BYTE DECIDES IT. A record full of
         * nonzero bytes with that one clear is free. */
        reset();
        memset(imgrec(0), 0x5A, 0x7C);
        imgrec(0)->status = 0;
        assert(sis_marble_free() == REC_AT);
    }

    printf("test_marble: ok\n");
    return 0;
}
