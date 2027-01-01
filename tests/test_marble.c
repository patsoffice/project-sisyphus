/* Host groups for $15A12, the marble spawn on a region move, with
 * $1599A, $159D8 and $15BD0, the three routines it calls.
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
#include "romdata.h"
#include "sight.h"   /* sis_gate, stubbed for $158F6 */
#include "anim.h"    /* sis_anim_step, stubbed with it */
#include "speed.h"   /* sis_roll_steer, stubbed with them */
#include "roll.h"    /* sis_roll_frame, the shell, stubbed too */
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "screenpos.h"
#include "romcall.h"
#include "score.h"  /* for the stub's prototype: src/score.c is not linked */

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
/* WHERE THE SECOND RECORD SITS, AND IT IS NOT ON THE $7C STRIDE. The
 * allocator reads both records out of type $02's entry table rather than
 * walking $4009A4 by $7C, and an off-stride second entry is what makes
 * the two readings answer differently: a port that walked the base
 * answers REC_AT + $7C in group H, which is staged in play. H4 used to
 * make this point by repointing the entry mid-case; the table is a
 * carried const array now, so every group carries it instead. */
#define REC1_OFF 0x400u
#define LIST_AT 0x28000  /* a spawn list of our own */
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* THE PREDICATE IS THE PORT NOW, and a group that wants it to answer
 * one stages a record in play holding the path in question. It reads
 * the REAL sis_marbrec array, which the first pass cannot reach on a
 * host, so staging it there says nothing about the spawn's own writes.
 */
static void hold_path(int i, const struct sis_spawn_node *path)
{
    sis_marbrec[i].status = 1;
    sis_marbrec[i].path_start = path;
}

#define MAX_CALLS 8

/* $18F46, the display list's REMOVE: what the kill arm reaches. It is
 * a port now, sis_mob_remove in display_mob.c, and stubbed here because
 * linking that file brings the whole display chain with it. */
static int n_18f46;
static int32_t f46_type[MAX_CALLS];
static int32_t f46_index[MAX_CALLS];

void sis_mob_remove(int32_t type, int32_t index)
{
    assert(n_18f46 < MAX_CALLS);
    f46_type[n_18f46] = type;
    f46_index[n_18f46] = index;
    n_18f46++;
}

/* $285B0, the award the players arm runs. A PORT NOW, STILL STUBBED
 * HERE: src/score.c is not linked into this test and should not be,
 * because what these groups are about is which records the arm picks
 * and what number it asks for. tests/test_score.c holds the award's
 * own groups. */
static int n_285b0;
static uint32_t b0_rec[MAX_CALLS];
static int32_t b0_seq[MAX_CALLS];

/* cppcheck-suppress constParameterPointer */
void sis_award(struct sis_player_rec *rec, int32_t award)
{
    assert(n_285b0 < MAX_CALLS);
    b0_rec[n_285b0] = SIS_OFF(rec);
    b0_seq[n_285b0] = award;
    n_285b0++;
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

/* $158F6'S FIVE ROM CALLEES AND ITS ONE PORTED ONE, all recorded into
 * one list. THE ORDER IS THE ROUTINE'S WHOLE CONTRIBUTION on most
 * paths: it writes two counter fields and then picks between the
 * status-2 chain and the tail of three, and nothing a final state can
 * show says which calls were made or in what order. $1B9CC is already
 * stubbed above and pushes its own tag from there. */
#define D_RETARGET 1
#define D_RSTEP    2
#define D_HEAD     3
#define D_MOVER    4
#define D_SHELL    5
#define D_TRAIL    6
#define D_GATE     7

static int n_disp;
static int disp_order[12];
static int32_t disp_rec[12];

static void disp_note(int tag, int32_t rec)
{
    if (n_disp < 12) {
        disp_order[n_disp] = tag;
        disp_rec[n_disp] = rec;
    }
    n_disp++;
}

/* cppcheck-suppress constParameterPointer */
void sis_retarget(struct sis_marble_rec *rec)
{
    disp_note(D_RETARGET, (int32_t)SIS_OFF(rec));
}
/* cppcheck-suppress constParameterPointer */
void sis_mark_footing(struct sis_player_rec *rec)
{
    disp_note(D_HEAD, (int32_t)SIS_OFF(rec));
}
/* cppcheck-suppress constParameterPointer */
void sis_roll_steer(struct sis_marble_rec *rec)
{
    disp_note(D_MOVER, (int32_t)SIS_OFF(rec));
}
/* cppcheck-suppress constParameterPointer */
void sis_roll_frame(struct sis_player_rec *rec)
{
    disp_note(D_SHELL, (int32_t)SIS_OFF(rec));
}

/* cppcheck-suppress constParameterPointer */
void sis_anim_step(struct sis_player_rec *rec)
{
    disp_note(D_RSTEP, (int32_t)SIS_OFF(rec));
}

/* cppcheck-suppress constParameterPointer */
void sis_gate(struct sis_player_rec *rec)
{
    disp_note(D_GATE, (int32_t)SIS_OFF(rec));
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
    disp_note(D_TRAIL, refresh);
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

/* THE SPAWN TABLE IS THE FIXTURE'S, as test_spawnpoint's region tables
 * are: this binary links src/marble.c alone, so it has to define what
 * the port reads. The cartridge's own six lists and four graphs are
 * checked against the ROM by tools/romdata.py, which holds the stride,
 * terminator and exit-range checks.
 *
 * sis_marbpath0 IS THE ONE THE ROUTINE SINGLES OUT, whose spawn lowers
 * the record's high bound by $10, so the fixture defines it under that
 * name rather than staging bytes at $2276E. */
/* ROOM FOR THE OFFSETS THE CASES USE. Several say "a different
 * path" as PATH plus $10 or $20, which were byte offsets into the
 * staged image and are node offsets now. The number is arbitrary
 * either way; the array just has to own them. */
#define PATH_NODES 64
static struct sis_spawn_node path_nodes[PATH_NODES];
const struct sis_spawn_node
    sis_marbpath0[SIS_MARBPATH0_LEN / sizeof(struct sis_spawn_node)] = {
    { 0x28, 0x23, { 1, 1, 1, 1 } },
    { -1, -1, { -1, -1, -1, -1 } },
};
#define PATH (&path_nodes[0])

#define LIST_ENTS 8
static struct sis_marble_spawn list_ents[LIST_ENTS];
static const struct sis_marble_spawn list_none[] = {
    { -1, -1, NULL, 0, 0 },
};

const struct sis_marble_spawn *const sis_marbspawn[6] = {
    list_none, list_ents, list_none, list_none, list_none, list_none,
};

/* One spawn entry at list_ents[i]. */
static void entry(int i, uint8_t lo, uint8_t hi,
                  const struct sis_spawn_node *path, uint8_t region)
{
    list_ents[i].band_lo = (int8_t)lo;
    list_ents[i].band_hi = (int8_t)hi;
    list_ents[i].path = path;
    list_ents[i].region = region;
    list_ents[i].res_07 = 0;
}

static void endlist(int i)
{
    entry(i, 0xFF, 0xFF, NULL, 0);
}

/* TYPE $02'S ENTRY TABLE IS CARRIED, so this file defines it: two
 * records staged in the image, the second off the stride. */
struct sis_marble_rec *const sis_extab_t2[SIS_MARBREC_COUNT] = {
    (struct sis_marble_rec *)(void *)&image[REC_AT],
    (struct sis_marble_rec *)(void *)&image[REC_AT + REC1_OFF],
};

static struct sis_marble_rec *imgrec(int i)
{
    return sis_extab_t2[i];
}

static void reset(void)
{
    memset(image, 0, sizeof image);
    memset(sis_marbrec, 0, sizeof sis_marbrec);
    sis_host_image = image;
    sis_level = 1;
    memset(list_ents, 0, sizeof list_ents);
    memset(path_nodes, 0, sizeof path_nodes);
    /* A path whose leading pair is identifiable. */
    path_nodes[0].cell_x = 0x14;
    path_nodes[0].cell_y = 0x22;
    /* Record 1 is staged in play, so the free one the allocator answers
     * with is record 0. Both free and it answers the SECOND, which group
     * F is about. */
    imgrec(1)->status = 1;
    ground_answer = 0x1234ABCDu;
    /* THE RECORDS CARRY DISTINCT INDEX BYTES, so a call that names one
     * of them says which. The second pass hands $18F46 the index and
     * not the address, and without this the two are the same call. */
    memset(sis_slots, 0, sizeof sis_slots);
    sis_nslots = 0;
    sis_marbrec[0].index = 0x40;
    sis_marbrec[1].index = 0x41;
    n_18f46 = 0;
    n_285b0 = 0;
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
        entry(0, 0x10, 0x20, PATH, 0x07);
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
        assert(r->path == PATH);
        assert(r->path_start == PATH);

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
        assert(r->support_state == 0);
        assert(r->effect_on == 0);
        assert(r->drag == 0);
        assert(r->cls == 0);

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
            entry(0, 0x10, 0x20, PATH, 0x07);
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
        entry(0, 0x10, 0x20, sis_marbpath0, 0x07);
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
        entry(0, 0x10, 0x20, &sis_marbpath0[1], 0x07);
        endlist(1);
        sis_marble_spawn(0x05, 0x10);
        assert(imgrec(0)->bound_hi == 0x20);
    }

    /* ---- D: the predicate and the allocator ------------------------- */
    {
        /* D1: AN ENTRY WHOSE PATH IS ALREADY HELD IS SKIPPED, and the
         * entry would otherwise fire. */
        reset();
        entry(0, 0x10, 0x20, PATH, 0x07);
        endlist(1);
        hold_path(0, PATH);
        sis_marble_spawn(0x05, 0x10);
        assert(n_add == 0);

        /* D1b: AND IT IS THAT ENTRY'S OWN PATH THAT IS COMPARED. The
         * same record holding a different path leaves the entry alone. */
        reset();
        entry(0, 0x10, 0x20, PATH, 0x07);
        endlist(1);
        hold_path(0, PATH + 1);
        sis_marble_spawn(0x05, 0x10);
        assert(n_add == 1);

        /* D2: A FULL ALLOCATOR ENDS THE WHOLE WALK, not just the entry.
         * Three entries, all of which would fire; none does, and the
         * predicate cannot save it. BOTH RECORDS ARE IN PLAY here, which
         * is what makes the allocator answer -1. */
        reset();
        imgrec(0)->status = 1;
        entry(0, 0x10, 0x20, PATH, 0x07);
        entry(1, 0x10, 0x20, PATH, 0x07);
        entry(2, 0x10, 0x20, PATH, 0x07);
        endlist(3);
        sis_marble_spawn(0x05, 0x10);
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
        entry(0, 0x10, 0x20, PATH, 0x07);
        entry(1, 0x10, 0x20, PATH, 0x07);
        endlist(2);
        sis_marble_spawn(0x05, 0x10);
        assert(n_add == 1);
        assert(imgrec(0)->status == 1);

        /* D4: and with both records free, both entries spawn. */
        reset();
        imgrec(1)->status = 0;
        entry(0, 0x10, 0x20, PATH, 0x07);
        entry(1, 0x10, 0x20, PATH, 0x07);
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

        /* E2: THE STEP IS EIGHT BYTES, and the predicate is asked about
         * the entry it has reached rather than the first. The two
         * entries name different paths and the live record holds the
         * SECOND one's, which is the entry that would otherwise fire: a
         * port reading the path from a fixed entry spawns here. */
        reset();
        entry(0, 0x40, 0x50, PATH, 0x07);
        entry(1, 0x10, 0x20, PATH + 0x10u, 0x07);
        endlist(2);
        hold_path(0, PATH + 0x10u);
        sis_marble_spawn(0x05, 0x10);
        assert(n_add == 0);

        /* AND WITH THE PATHS THE OTHER WAY ROUND it fires, which is
         * what says the group above turned on the entry's own path and
         * not on there being a live record at all. */
        reset();
        entry(0, 0x40, 0x50, PATH + 0x10u, 0x07);
        entry(1, 0x10, 0x20, PATH, 0x07);
        endlist(2);
        hold_path(0, PATH + 0x10u);
        sis_marble_spawn(0x05, 0x10);
        assert(n_add == 1);
        assert(imgrec(0)->path_start == PATH);

        /* E3: THE LEVEL CHOOSES THE LIST, and it is sis_marbspawn[3].
         * This used to stage a directory long at SIS_MARBSPAWN_ADDR
         * pointing at an empty list, but src/marble.c reads the C pointer
         * array, so that write reached nothing: the vector passed
         * unchanged with 0xDEADBEEF staged there. What it proves now is
         * the real list's gate. sis_marblist3 holds one entry spanning
         * $0C..$23, and $15A42 skips an entry whose bounds the
         * destination does not name, so a spawn to $10 adds nothing. The
         * list staged below is level 0's and the entry never reads it. */
        reset();
        sis_level = 3;
        entry(0, 0x10, 0x20, PATH, 0x07);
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
            /* TWO LIVE PLAYERS, so that the flag the second pass does
             * NOT pass has something to go wrong with. */
            sis_nslots = 2;
            sis_slots[0].status = 1;
            sis_slots[1].status = 1;
            sis_marble_spawn(rows[k].from, rows[k].to);
            /* WHAT A FIRE LOOKS LIKE NOW is the despawn's own writes,
             * $15BD0 being the port it calls rather than a stub: the
             * record out of play and off the display list. */
            assert(n_18f46 == (rows[k].fires ? 1 : 0));
            assert(sis_marbrec[0].status == (rows[k].fires ? 0 : 1));
            if (rows[k].fires) {
                assert(f46_type[0] == 2);
                assert(f46_index[0] == 0x40);
                /* AND THE PLAYERS ARE NOT TOUCHED. The second pass asks
                 * for the kill alone, so a port passing the other flag
                 * would run a sequence on every live player. */
                assert(n_285b0 == 0);
            }
        }

        /* F1: A DEAD RECORD IS SKIPPED however well its bounds match. */
        reset();
        endlist(0);
        sis_marbrec[0].status = 0;
        sis_marbrec[0].bound_lo = 0x10;
        sis_marbrec[0].bound_hi = 0x20;
        sis_marble_spawn(0x10, 0x05);
        assert(n_18f46 == 0);

        /* F2: BOTH RECORDS ARE WALKED, in order. */
        reset();
        endlist(0);
        for (i = 0; i < 2; i++) {
            sis_marbrec[i].status = 1;
            sis_marbrec[i].bound_lo = 0x10;
            sis_marbrec[i].bound_hi = 0x20;
        }
        sis_marble_spawn(0x10, 0x05);
        assert(n_18f46 == 2);
        assert(f46_index[0] == 0x40);
        assert(f46_index[1] == 0x41);

        /* F3: AND IT RUNS EVEN WHEN THE LIST SPAWNED SOMETHING, which a
         * port that returned after the first pass would skip. */
        reset();
        entry(0, 0x40, 0x50, PATH, 0x07);
        endlist(1);
        sis_marbrec[1].status = 1;
        sis_marbrec[1].bound_lo = 0x10;
        sis_marbrec[1].bound_hi = 0x20;
        sis_marble_spawn(0x10, 0x05);
        assert(n_18f46 == 1);
        assert(f46_index[0] == 0x41);
    }

    /* ---- G: the arguments are bytes ---------------------------------- */
    {
        /* $15A16 and $15A1A read the LOW BYTE of each long, so the high
         * bits cannot reach the comparisons. */
        reset();
        entry(0, 0x10, 0x20, PATH, 0x07);
        endlist(1);
        sis_marble_spawn(0x7F00, (int32_t)0x1234FF10);
        assert(n_add == 1);

        /* AND THEY ARE SIGNED. A bound of $F0 is -16, which $80 as a
         * signed byte is below. */
        reset();
        entry(0, 0xF0, 0xFA, PATH, 0x07);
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
        assert(sis_marble_free() == REC_AT + REC1_OFF);

        /* H2: with the second in play it is the first. */
        reset();
        assert(sis_marble_free() == REC_AT);

        /* H3: and with both in play, -1. */
        reset();
        imgrec(0)->status = 1;
        assert(sis_marble_free() == 0xFFFFFFFFu);

        /* H4 IS RETIRED, into every group above it. It pointed entry 1
         * away from the $7C stride mid-case to show that the records
         * come out of the entry table rather than off a stride from
         * $4009A4. The table is a carried const array now and cannot be
         * repointed, so REC1_OFF puts entry 1 off the stride for EVERY
         * group instead.
         *
         * IT CAN STILL FAIL: rewrite sis_marble_free to walk
         * &sis_marbrec[i] rather than sis_extab_t2[i] and H1 answers
         * REC_AT + $7C against an expectation of REC_AT + $400. */

        /* H5: ONLY THE LIVENESS BYTE DECIDES IT. A record full of
         * nonzero bytes with that one clear is free. */
        reset();
        memset(imgrec(0), 0x5A, 0x7C);
        imgrec(0)->status = 0;
        assert(sis_marble_free() == REC_AT);
    }

    /* ---- I: $159D8 on its own ---------------------------------------- */
    {
        const struct sis_marble_spawn *e = &list_ents[0];

        /* I1: nothing in play, nothing holds the path. */
        reset();
        entry(0, 0x10, 0x20, PATH, 0x07);
        assert(sis_marble_path_taken(e) == 0);

        /* I2: a record in play holding it answers one. */
        reset();
        entry(0, 0x10, 0x20, PATH, 0x07);
        hold_path(0, PATH);
        assert(sis_marble_path_taken(e) == 1);

        /* I3: THE LIVENESS BYTE IS TESTED FIRST. The same record with
         * the same path and status zero answers nothing. */
        reset();
        entry(0, 0x10, 0x20, PATH, 0x07);
        hold_path(0, PATH);
        sis_marbrec[0].status = 0;
        assert(sis_marble_path_taken(e) == 0);

        /* I4: BOTH RECORDS ARE WALKED, so the second one holding it is
         * found too. A port that looked at record 0 alone answers 0. */
        reset();
        entry(0, 0x10, 0x20, PATH, 0x07);
        hold_path(1, PATH);
        assert(sis_marble_path_taken(e) == 1);

        /* I5: IT IS +$72 THAT IS COMPARED, NOT +$6E. The record holds
         * the entry's path in the field the game advances and something
         * else in the one that stays put: that is not a match. The two
         * are equal on a fresh spawn, which is why a port can read
         * either and pass everything but this. */
        reset();
        entry(0, 0x10, 0x20, PATH, 0x07);
        hold_path(0, PATH + 0x20u);
        sis_marbrec[0].path = PATH;
        assert(sis_marble_path_taken(e) == 0);

        /* I6 IS THE COMPILER'S JOB NOW. It staged a record holding the
         * entry's path shifted a byte, to catch a port reading the long
         * at +$1 or +$3 instead of +$2. The entry is a struct and the
         * member is named, so there is no offset left to get wrong, and
         * the eight-byte stride the bytes do have is checked where they
         * are, in tools/romdata.py.
         */
    }

    /* ---- J: $15BD0 on its own ---------------------------------------- */
    {
        /* J1: THE KILL ARM, and nothing else. The record leaves play
         * and the display list is told, by type and index. */
        reset();
        sis_marbrec[0].status = 1;
        sis_marble_despawn(&sis_marbrec[0], 0, 1);
        assert(sis_marbrec[0].status == 0);
        assert(n_18f46 == 1);
        assert(f46_type[0] == 2);
        assert(f46_index[0] == 0x40);

        /* J2: WITHOUT IT THE RECORD IS NOT READ AT ALL. Three of the
         * seven call sites pass zero here, and one of those is handed a
         * record this arm would otherwise clear. */
        reset();
        sis_marbrec[0].status = 1;
        sis_marble_despawn(&sis_marbrec[0], 0, 0);
        assert(sis_marbrec[0].status == 1);
        assert(n_18f46 == 0);

        /* J3: THE INDEX IS SIGNED, widened from a byte: $9B is -101 and
         * not 155. */
        reset();
        sis_marbrec[0].status = 1;
        sis_marbrec[0].index = 0x9B;
        sis_marble_despawn(&sis_marbrec[0], 0, 1);
        assert(f46_index[0] == -101);

        /* J4: THE PLAYERS ARM RUNS SEQUENCE 3 on each live player, and
         * it is independent of the kill: no record is touched here. */
        reset();
        sis_marbrec[0].status = 1;
        sis_nslots = 2;
        sis_slots[0].status = 1;
        sis_slots[1].status = 5;
        sis_marble_despawn(&sis_marbrec[0], 1, 0);
        assert(n_285b0 == 2);
        assert(b0_rec[0] == SIS_OFF(&sis_slots[0]));
        assert(b0_rec[1] == SIS_OFF(&sis_slots[1]));
        assert(b0_seq[0] == 3);
        assert(b0_seq[1] == 3);
        assert(sis_marbrec[0].status == 1);
        assert(n_18f46 == 0);

        /* J5: STATE 2 IS SPARED ALONG WITH THE DEAD, and those are the
         * only two spared: 1 and 5 above went through, and 3 does here
         * while 0 and 2 do not. */
        reset();
        sis_nslots = 2;
        sis_slots[0].status = 2;
        sis_slots[1].status = 3;
        sis_marble_despawn(&sis_marbrec[0], 1, 0);
        assert(n_285b0 == 1);
        assert(b0_rec[0] == SIS_OFF(&sis_slots[1]));

        reset();
        sis_nslots = 2;
        sis_slots[0].status = 0;
        sis_slots[1].status = 0;
        sis_marble_despawn(&sis_marbrec[0], 1, 0);
        assert(n_285b0 == 0);

        /* J6: THE BOUND IS THE CELL AND NOT THE ARRAY'S TWO. With one
         * slot in play the second record is not even looked at, which
         * is the walk the ROM's `cmp.w ($400396)` describes. */
        reset();
        sis_nslots = 1;
        sis_slots[0].status = 1;
        sis_slots[1].status = 1;
        sis_marble_despawn(&sis_marbrec[0], 1, 0);
        assert(n_285b0 == 1);
        assert(b0_rec[0] == SIS_OFF(&sis_slots[0]));

        /* AND A COUNT OF ZERO WALKS NOTHING: the ROM tests before the
         * body, so an empty count is not one pass. */
        reset();
        sis_nslots = 0;
        sis_slots[0].status = 1;
        sis_marble_despawn(&sis_marbrec[0], 1, 0);
        assert(n_285b0 == 0);

        /* J7: BOTH ARMS AT ONCE, which is what four of the seven call
         * sites ask for. */
        reset();
        sis_marbrec[1].status = 1;
        sis_nslots = 1;
        sis_slots[0].status = 1;
        sis_marble_despawn(&sis_marbrec[1], 1, 1);
        assert(sis_marbrec[1].status == 0);
        assert(n_18f46 == 1);
        assert(f46_index[0] == 0x41);
        assert(n_285b0 == 1);

        /* J8: THE FLAGS ARE BYTES. $15BD8 and $15BDC read the low byte
         * of each long, so a value whose low byte is zero is a zero
         * however big the long. */
        reset();
        sis_marbrec[0].status = 1;
        sis_nslots = 1;
        sis_slots[0].status = 1;
        sis_marble_despawn(&sis_marbrec[0], (int32_t)0x1234FF00,
                           (int32_t)0x5678AB00);
        assert(sis_marbrec[0].status == 1);
        assert(n_18f46 == 0);
        assert(n_285b0 == 0);

        /* AND A HIGH BYTE ALONE DOES NOT MASK A LIVE LOW ONE. */
        reset();
        sis_marbrec[0].status = 1;
        sis_marble_despawn(&sis_marbrec[0], 0, (int32_t)0x12340001);
        assert(sis_marbrec[0].status == 0);
    }

    /* ---- $158F6, sis_marble_dispatch -------------------------------
     * THE DISPATCH, WHICH IS AN ORDER AND TWO COUNTDOWNS. Each case
     * stages one record's four read fields and reads back the calls
     * that followed. diff_158f6.rhai asks the same of the board;
     * here it costs four pokes a case. */
    {
        struct sis_marble_rec *r = &sis_marbrec[0];
        int32_t self = (int32_t)SIS_OFF(r);

        /* AA: a live record takes the tail of three, in order. */
        reset();
        memset(r, 0, sizeof *r);
        r->status = 1;
        r->mode = 0x20;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(n_disp == 3);
        assert(disp_order[0] == D_HEAD);
        assert(disp_order[1] == D_MOVER);
        assert(disp_order[2] == D_SHELL);
        assert(disp_rec[0] == self);

        /* BB: a dead one calls nothing at all. */
        r->status = 0;
        r->unk_6c = 1;
        r->drag = 1;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(n_disp == 0);

        /* CC: THE +$6C COUNTDOWN, which ticks only while POSITIVE and
         * retargets only on the tick that reaches zero. A fixture
         * staging 1 alone cannot tell the gate from its absence. */
        r->status = 1;
        r->mode = 0x21;
        r->unk_6c = 2;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(r->unk_6c == 1);
        assert(n_disp == 3);

        n_disp = 0;
        sis_marble_dispatch(r);
        assert(r->unk_6c == 0);
        assert(n_disp == 4);
        assert(disp_order[0] == D_RETARGET);

        /* AND IT STOPS THERE rather than going negative. */
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(r->unk_6c == 0);
        assert(n_disp == 3);

        /* DD: -1 IS A DISABLED COUNTER, which is what $15AFA writes. */
        r->unk_6c = -1;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(r->unk_6c == -1);
        assert(n_disp == 3);

        /* EE: MODE $22 RETARGETS TOO, AND $23 DOES NOT. */
        r->mode = 0x22;
        r->unk_6c = 1;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(disp_order[0] == D_RETARGET);

        r->mode = 0x23;
        r->unk_6c = 1;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(n_disp == 3);
        assert(disp_order[0] == D_HEAD);

        /* FF: THE DRAG BYTE IS THE OTHER SHAPE. It decrements only
         * while nonzero and is tested AFTER, so a record arriving
         * with it already clear retargets on this call. */
        r->mode = 0x24;
        r->unk_6c = 0;
        r->drag = 0;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(r->drag == 0);
        assert(n_disp == 4);
        assert(disp_order[0] == D_RETARGET);

        r->drag = 2;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(r->drag == 1);
        assert(n_disp == 3);

        n_disp = 0;
        sis_marble_dispatch(r);
        assert(r->drag == 0);
        assert(n_disp == 4);
        assert(disp_order[0] == D_RETARGET);

        /* GG: THE STATUS-2 CHAIN, which returns rather than falling
         * into the tail, and which the mode-$24 test comes before. */
        r->mode = 0x20;
        r->status = 2;
        r->drag = 0;
        r->unk_6c = 0;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(n_disp == 3);
        assert(disp_order[0] == D_RSTEP);
        assert(disp_order[1] == D_TRAIL);
        assert(disp_order[2] == D_GATE);

        /* AND THE TRAIL IS HANDED THE RECORD'S OWN ADDRESS, which is
         * what the ROM leaves at $8(SP) rather than a flag it wrote. */
        assert(disp_rec[1] == self);

        r->mode = 0x24;
        r->drag = 2;
        n_disp = 0;
        sis_marble_dispatch(r);
        assert(n_disp == 3);
        assert(disp_order[0] == D_HEAD);
    }

    printf("test_marble: ok\n");
    return 0;
}
