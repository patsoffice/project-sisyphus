/* $12F44, on the host: the two sub-ops, the match test and the flavor.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT A BOARD ROW CANNOT REACH HERE. The effects oracle plants the
 * calls the game makes, and the game makes them with a literal sub-op of
 * 0 or 1: the arms for 2, for $7F and for a negative byte are Atari's
 * dead code and are reachable from a host and nowhere else. The flavor
 * test and the +$1E early return are live, but whether a window holds a
 * record of flavor 6 or a record with +$1E set is the window's business
 * rather than the port's, so the cases below stage both deliberately.
 *
 * THE RECORD LIVES IN THE IMAGE, not in sis_driverec. Sub-op 1 compares
 * the record's own address against sis_draw_rec, and on a host SIS_OFF
 * of an ordinary global is a number no image contains: test_birds.c's
 * note says the same thing from the other side. Staging it in the image
 * is what gives the comparison two addresses that can be equal.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drive.h"
#include "drivetab.h"  /* sis_freescan, stubbed below */
#include "rng.h"
#include "romdata.h"

#include "display_list.h"
#include "display_mob.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "pace.h"
#include "recmap.h"
#include "palette.h"
#include "rlink.h"
#include "romcall.h"
#include "script.h"

/* THE TWO CALLS display_mob.c MAKES AND THIS FILE DOES NOT WANT. Neither
 * is reachable from $12F44: the post and the frame wait belong to
 * $18E6C's neighbors in that file, and linking the file is what drags
 * them in. They count rather than assert, so a case that reached one
 * through the remove would be visible rather than silent. */
static int n_26f3e;
static int n_wait;

void sis_display_build(void)
{
    n_26f3e++;
}

/* THE WALK'S LENGTH IS WHAT NOTHING ELSE CAN SEE: $12FD0's A/B row
 * passes with the drive loop one record short AND one record long,
 * attract's records past the first few being dead so that the step
 * writes nothing for them. Group P below reads it off the step's own
 * effects, which is what it had to become: $13068 was substituted, so
 * sis_drive_step is real code in this binary and a counting stub for it
 * would be a second definition. */

/* $11AC2's port, stubbed to count. It was sis_rom_11ac2 until the
 * routine was substituted; src/rlink.c is not linked here, so a stub
 * is still what this binary needs and only the name changed. The
 * prototype comes from rlink.h rather than romcall.h now. */
static int n_11ac2;

void sis_rlink_seed(void)
{
    n_11ac2++;
}

/* THE TWO CALLEES sis_drive_step REACHES THAT THIS FILE DOES NOT TEST.
 * Both only close the link: the step's own arms are checked on the
 * board by tests/phosphor/diff_13068.rhai, where they are the real
 * routines, so counting calls here would prove less than that does.
 * BOTH ASSERT INSTEAD OF RETURNING: group P stages its records into
 * mode 4, which reaches neither, and a step that called one would be
 * taking an arm this file cannot check. */
void sis_script_run(struct sis_drive_rec *rec)
{
    (void)rec;
    assert(0);
}

/* $13A98, THE GAME'S ONLY RANDOM, stubbed because sis_drive_scroll's
 * roll arm calls it. No group here drives that arm: it reads the spawn
 * lists through $1DEC0, which is cartridge ROM well past the end of
 * this file's image, so the board differential is its oracle and this
 * exists to link. The bound is recorded rather than ignored, so a
 * caller asking for the wrong range would be visible if a group ever
 * does reach it. */
static int32_t rand_bound;
static int rand_n;

int16_t sis_rand(int32_t bound)
{
    rand_bound = bound;
    rand_n++;
    return 0;
}

/* $12D6E, THE FREE-RECORD SCAN, stubbed so this file can drive
 * sis_drive_plant's sentinel from both sides: a host has no ROM and
 * romcall.h declares this without defining it. The answer is what the
 * test sets, so -1 and a real record are both reachable, which is the
 * whole of what $12D46 decides. */
static int n_12d6e;
static struct sis_drive_rec *free_rec;

struct sis_drive_rec *sis_freescan(void)
{
    n_12d6e++;
    return free_rec;
}

void sis_frame_wait(void)
{
    n_wait++;
}

#define IMAGE_LEN 0x400
#define REC_AT 0x40
#define OTHER_AT 0x200

static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* THE TWO $13334 ENTERS AND drive.c DOES NOT PORT: $1D06A writes a
 * palette from eight tables and $26B66 pushes a sound. Counted here, and
 * the argument kept, because which flavor reaches which with what is the
 * part of the tail this file can see. The board oracle is what checks
 * the routines themselves. */
static int n_1d06a;
static int32_t seen_1d06a;
static int n_26b66;
static int16_t seen_26b66;

/* $1D06A IS sis_rlink_fill NOW, and like the push below this stays a
 * stub: what these groups read is the number $13334 hands it, not the
 * triplets it writes. test_rlink.c owns those. */
void sis_rlink_fill(int16_t n)
{
    seen_1d06a = n;
    n_1d06a++;
}

/* $26B66 IS sis_palette_push NOW, and this stays a stub rather than
 * linking src/palette.c: what these groups read is the cue $13334
 * chooses, not where the push puts it. test_palette.c owns the queue. */
void sis_palette_push(int16_t set)
{
    seen_26b66 = set;
    n_26b66++;
}

static struct sis_drive_rec *rec_at(uint32_t off)
{
    return (struct sis_drive_rec *)(void *)&image[off];
}

/* A live record of the given flavor, with one motion object in the list
 * carrying its (flavor, index) pair and one belonging to another record,
 * so a remove that matched too widely would show. */
/* THREE CURSORS THAT CAN BE TOLD APART, which is all the made-up
 * addresses $12345, $300 and $100 ever were: the arms under test carry
 * a cursor from one field to another and the assertions check which one
 * arrived. Each names a real frame, because the project pass follows
 * the cursor it is handed.
 *
 * AND A TABLE WITH DRAWREQ'S SHAPE. The flavor-3 arm indexes projcue by
 * (anim - anim_a) / 2, two cursor entries to a drawreq row, so the
 * fixture is twice the step count. */
static const struct sis_frame *cur1[1] = { &sis_driveframes[0] };
static const struct sis_frame *cur2[1] = { &sis_driveframes[1] };
static const struct sis_frame *cuetab[2 * SIS_PROJCUE_STEPS];

/* TWENTY-SIX CURSORS THAT DIFFER, one per record and one for the record
 * past the end. These were $BEEF00 plus the index, distinct for the same
 * reason: the pass under test replaces each record's cursor and the
 * assertions check that it reached every one of them. */
static const struct sis_frame *distinct[26];

/* A CURSOR THAT IS ALREADY AT A TERMINATOR. The poke that used to say
 * this wrote $FFFFFFFF to image address $100, which is what a cursor
 * was when it was an address. */
static const struct sis_frame *ended[1] = { SIS_FRAME_END };

static struct sis_drive_rec *stage(uint32_t off, uint8_t flavor,
                                   uint8_t index)
{
    struct sis_drive_rec *r;

    memset(image, 0, sizeof image);
    sis_host_image = image;
    memset(sis_olist, 0, sizeof(sis_olist));
    memset(sis_dlist, 0xFF, sizeof(sis_dlist));
    wr_be32(sis_draw_rec, 0);
    wr_be32(sis_draw_frame, 0);
    wr_be32(sis_drawn_frame, 0);
    /* THE PUBLISHED PAIR AND THE SCROLL, which $13334 writes and reads
     * back. Cleared here so a row asserting that the projection did NOT
     * run is reading its own staging and not the row before it. */
    sis_pub_x = 0;
    sis_pub_y = 0;
    sis_camtotal = 0;
    /* AND THE TWO TAIL COUNTS, per row rather than per file: each row
     * below says whether ITS flavor reached a tail. n_26f3e and n_wait
     * stay cumulative on purpose, being asserted once at the end. */
    n_1d06a = 0;
    seen_1d06a = 0;
    n_26b66 = 0;
    seen_26b66 = 0;
    sis_reccount[0] = 5;

    r = rec_at(off);
    r->status = 1;
    r->mode = 3;
    r->flavor = flavor;
    r->index = index;

    sis_olist[0].kind = flavor;
    sis_olist[0].index = index;
    sis_olist[1].kind = 0x29;
    sis_olist[1].index = 4;
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_dlist[2] = 0xFF;
    return r;
}

/* THE PROJECTION'S OWN ANSWER, worked out from the position rather than
 * from the routine: the column is y less x biased by $88 and the row is
 * the height plus sis_camtotal biased by $54, less half the sum of the two
 * axes. The halving is on the sign-extended longs, which is why this
 * takes int32_t and not int16_t. */
static int16_t want_col(int16_t px, int16_t py)
{
    return (int16_t)((int16_t)(py - px) + 0x88);
}

static int16_t want_row(int16_t px, int16_t py, int16_t ground)
{
    int32_t half = ((int32_t)py + (int32_t)px) >> 1;

    return (int16_t)((int16_t)((int16_t)(ground + sis_camtotal) + 0x54)
                     - (int16_t)half);
}

static void put_world(struct sis_drive_rec *r, int16_t px, int16_t py,
                      int16_t ground)
{
    r->pos_x.w.whole = px;
    r->pos_y.w.whole = py;
    r->ground.w.whole = ground;
}

static int listed(uint8_t kind, uint8_t index)
{
    int i;

    for (i = 0; i < 2; i++) {
        if (sis_olist[i].kind == kind && sis_olist[i].index == index)
            return 1;
    }
    return 0;
}

int main(void)
{
    /* ---- I: sub-op 0, which arms a record --------------------------- */
    {
        struct sis_drive_rec *r = stage(REC_AT, 6, 3);

        r->status = 0;
        r->mode = 0;
        sis_drive_op(r, 0, 0x0001DE9E);

        /* I1: THE LONG GOES TO +$3A AND NOWHERE ELSE. $12F6C stores it
         * there, four bytes above the script cursor at +$36 that $128A4
         * walks: a port that aimed at +$36 would hand the interpreter a
         * cursor the record never asked for, and this pair of reads is
         * what separates the two. */
        assert(r->script_park == 0x0001DE9Eu);
        assert(r->script_pc == 0);
        assert(r->mode == 3);
        assert(r->status == 1);

        /* I2: AND IT TOUCHES NOTHING OUTSIDE THE RECORD. No cell, no
         * list: the whole of sub-op 0 is three stores. */
        assert(rd_be32(sis_draw_rec) == 0);
        assert(sis_reccount[0] == 5);
        assert(listed(6, 3));
    }

    /* ---- J: sub-op 1, which retires one ----------------------------- */
    {
        struct sis_drive_rec *r = stage(REC_AT, 6, 3);

        sis_drive_op(r, 1, 0);

        /* J1: THE RECORD'S TWO BYTES, THE COUNT AND THE LIST, in one
         * call. The count falls because the flavor is 6. */
        assert(r->status == 0);
        assert(r->mode == 0);
        assert(sis_reccount[0] == 4);
        assert(!listed(6, 3));

        /* J2: AND THE OTHER OBJECT STAYS. $18F46 matches on both bytes,
         * so a remove that compared only the kind would take this one
         * too once a flavor repeated. */
        assert(listed(0x29, 4));
    }

    /* ---- K: the flavor gate on the count ---------------------------- */
    {
        struct sis_drive_rec *r = stage(REC_AT, 5, 3);

        sis_drive_op(r, 1, 0);

        /* K1: FLAVOR 5 LEAVES THE COUNT ALONE, which is the whole of
         * $12F9C's test. Dropping it makes this read 4. */
        assert(sis_reccount[0] == 5);
        assert(r->status == 0);
        assert(!listed(5, 3));

        /* K2: AND THE COUNT WRAPS RATHER THAN STOPPING. The ROM's
         * `subq.b` has no floor, so a stop at zero leaves $FF: a port
         * that clamped would answer differently from the board on the
         * first spurious stop. */
        r = stage(OTHER_AT, 6, 1);
        sis_reccount[0] = 0;
        sis_drive_op(r, 1, 0);
        assert(sis_reccount[0] == 0xFF);
    }

    /* ---- L: the draw request, retracted only on a match ------------- */
    {
        struct sis_drive_rec *r = stage(REC_AT, 6, 3);

        wr_be32(sis_draw_rec, SIS_OFF(r));
        wr_be32(sis_drawn_frame, 0x00013FAA);
        sis_drive_op(r, 1, 0);

        /* L1: ITS OWN REQUEST GOES. Both cells, and sis_drawn_frame as
         * well as the record pointer. */
        assert(rd_be32(sis_draw_rec) == 0);
        assert(rd_be32(sis_drawn_frame) == 0);

        /* L2: ANOTHER RECORD'S REQUEST STAYS. This is the asymmetry the
         * map's note for sis_draw_rec describes: a port that cleared
         * unconditionally would retract a blit that belongs to a record
         * still running, and nothing in RAM would say which call did
         * it. */
        r = stage(REC_AT, 6, 3);
        wr_be32(sis_draw_rec, SIS_OFF(rec_at(OTHER_AT)));
        wr_be32(sis_drawn_frame, 0x00013FAA);
        sis_drive_op(r, 1, 0);
        assert(rd_be32(sis_draw_rec) == SIS_OFF(rec_at(OTHER_AT)));
        assert(rd_be32(sis_drawn_frame) == 0x00013FAAu);
    }

    /* ---- M: +$1E keeps the list entry ------------------------------- */
    {
        struct sis_drive_rec *r = stage(REC_AT, 6, 3);

        r->draw_as = 1;
        sis_drive_op(r, 1, 0);

        /* M1: STOPPED AND UNCOUNTED, BUT STILL IN THE LIST. $12FAA's
         * early return comes after the two clears and after the count,
         * so dropping it takes the object out and dropping the three
         * stores above it leaves a record that is still running. */
        assert(r->status == 0);
        assert(r->mode == 0);
        assert(sis_reccount[0] == 4);
        assert(listed(6, 3));

        /* M2: AND ANY OTHER VALUE OF THAT BYTE DOES NOT. The test is
         * `cmpi.b #1`, not a nonzero test, so 2 removes. */
        r = stage(REC_AT, 6, 3);
        r->draw_as = 2;
        sis_drive_op(r, 1, 0);
        assert(!listed(6, 3));
    }

    /* ---- N: every other sub-op ------------------------------------- */
    {
        static const int32_t ops[] = { 2, 3, 0x7F, -1, -128, 0x102 };
        unsigned k;

        for (k = 0; k != sizeof ops / sizeof ops[0]; k++) {
            struct sis_drive_rec *r = stage(REC_AT, 6, 3);

            sis_drive_op(r, ops[k], 0x0001DE9E);
            assert(r->status == 1);
            assert(r->mode == 3);
            assert(r->script_park == 0);
            assert(sis_reccount[0] == 5);
            assert(listed(6, 3));
        }

        /* N1: AND ONLY THE LOW BYTE DECIDES. $102 is in the list above
         * because its low byte is 2; $100's is 0, so the ROM arms the
         * record from it exactly as it would from 0. A port that
         * compared the whole long would do nothing here, and nothing
         * else in the suite reads a sub-op above $FF. */
        {
            struct sis_drive_rec *r = stage(REC_AT, 6, 3);

            r->status = 0;
            sis_drive_op(r, 0x100, 0x0001DE9E);
            assert(r->script_park == 0x0001DE9Eu);
            assert(r->status == 1);
        }
    }

    /* ---- O: $13334, the projection --------------------------------- */
    {
        /* O1: THE ISOMETRIC PAIR, over positions that separate the two
         * axes and the two biases. A column that took x less y, or a row
         * that added where it subtracts, fails on the asymmetric rows
         * rather than on the symmetric one, which is why 0,0 is not the
         * only case. */
        static const struct {
            int16_t px;
            int16_t py;
            int16_t ground;
        } pts[] = {
            {    0,     0,     0 },
            {  100,     0,     0 },
            {    0,   100,     0 },
            {  100,   100,     0 },
            {   64,    96,    32 },
            { -100,   -40,   -16 },
            {  300,  -200,   100 },
            { 0x4000, 0x4000, 0 },
        };
        unsigned k;

        for (k = 0; k != sizeof pts / sizeof pts[0]; k++) {
            struct sis_drive_rec *r = stage(REC_AT, 9, 3);

            put_world(r, pts[k].px, pts[k].py, pts[k].ground);
            r->anim = cur1;
            sis_drive_project(r);

            assert(r->screen.w.col == want_col(pts[k].px, pts[k].py));
            assert(r->screen.w.row
                   == want_row(pts[k].px, pts[k].py, pts[k].ground));
            /* AND THE PAIR WAS PUBLISHED, which is half of what the
             * routine is for: $1339C writes these and $133BE reads them
             * back, so a port that kept them in locals would compute the
             * same screen position and tell the frame nothing. */
            assert(sis_pub_x == pts[k].px);
            assert(sis_pub_y == pts[k].py);
            /* AND THE FRAME IS NOW THE ONE SHOWN. */
            assert(r->anim_shown == cur1);
            /* AND NEITHER TAIL RAN, flavor 9 being neither 6 nor 3. */
            assert(n_1d06a == 0);
            assert(n_26b66 == 0);
        }

        /* O2: sis_camtotal MOVES THE ROW AND NOT THE COLUMN. The cell is the
         * scroll the whole frame shares; a port reading it into the
         * wrong half of the pair passes O1 entirely, since every case
         * there leaves it at zero. */
        {
            struct sis_drive_rec *r = stage(REC_AT, 9, 3);

            put_world(r, 64, 96, 32);
            sis_camtotal = 0x40;
            sis_drive_project(r);
            assert(r->screen.w.col == want_col(64, 96));
            assert(r->screen.w.row == want_row(64, 96, 32));
            sis_camtotal = 0;
        }

        /* THE FRAME CURSOR IS DEREFERENCED FROM HERE DOWN, which is
         * why these rows point it at $300 inside the staged image
         * rather than at a ROM address: $13360 reads the long AT the
         * cursor before it does anything else, and the staging leaves
         * that long zero, which is not the -1 end marker. O1 above can
         * use a ROM address because a draw_as of 0 never looks. */

        /* O3: A draw_as OF 1 REGISTERS AND STOPS. The pair at $400970
         * takes the frame and the record, and +$4E is not written at
         * all, which is the difference between a 1 and a 2. */
        {
            struct sis_drive_rec *r = stage(REC_AT, 9, 3);

            put_world(r, 64, 96, 32);
            r->anim = cur2;
            r->draw_as = 1;
            sis_drive_project(r);
            /* sis_draw_frame AT $400970, NOT sis_drawn_frame AT
             * $400978. The stop arm above clears both and the two sit
             * eight bytes apart, so a projection writing the wrong one
             * would leave $12F44's retraction looking at a stale cell. */
            /* THROUGH THE SAME DOOR THE ROUTINE WROTE IT. This cell
             * still holds a long, because upload.c reads it as a
             * drawreq pointer while drive.c writes a frame cursor into
             * it: one field, two shapes, which is Atari's own and not
             * ours to settle here. Typing the cell is what retires the
             * SIS_OFF. */
            assert(rd_be32(sis_draw_frame) == SIS_OFF(cur2));
            assert(rd_be32(sis_drawn_frame) == 0);
            assert(rd_be32(sis_draw_rec) == REC_AT);
            assert(r->screen.all == 0);
            assert(r->anim_shown == 0);
        }

        /* O4: A draw_as OF 2 REGISTERS AND GOES ON, in mode 1 and mode
         * 2 only. $1336C's test is what splits this from O3. */
        {
            static const uint8_t modes[] = { 1u, 2u };
            unsigned m;

            for (m = 0; m != sizeof modes / sizeof modes[0]; m++) {
                struct sis_drive_rec *r = stage(REC_AT, 9, 3);

                put_world(r, 64, 96, 32);
                r->anim = cur2;
                r->draw_as = 2;
                r->mode = modes[m];
                sis_drive_project(r);
                assert(rd_be32(sis_draw_rec) == REC_AT);
                assert(r->screen.w.col == want_col(64, 96));
                assert(r->anim_shown == cur2);
            }
        }

        /* O5: AND IN ANY OTHER MODE IT PROJECTS WITHOUT REGISTERING,
         * which is the arm $1337C's branch reaches past the pair. A port
         * that registered unconditionally passes O4 and fails here. */
        {
            static const uint8_t modes[] = { 0u, 3u, 4u, 0xFFu };
            unsigned m;

            for (m = 0; m != sizeof modes / sizeof modes[0]; m++) {
                struct sis_drive_rec *r = stage(REC_AT, 9, 3);

                put_world(r, 64, 96, 32);
                r->anim = cur2;
                r->draw_as = 2;
                r->mode = modes[m];
                sis_drive_project(r);
                assert(rd_be32(sis_draw_rec) == 0);
                assert(r->screen.w.col == want_col(64, 96));
                assert(r->anim_shown == cur2);
            }
        }

        /* O6: THE END MARKER STOPS EVERYTHING. $13360 reads the long AT
         * the frame cursor, not the cursor itself, and a -1 there means
         * the sequence has run out: no registration, no projection, and
         * +$42 left where it was. Only a draw_as of 1 or 2 looks. */
        {
            static const uint8_t draws[] = { 1u, 2u };
            unsigned d;

            for (d = 0; d != sizeof draws / sizeof draws[0]; d++) {
                struct sis_drive_rec *r = stage(REC_AT, 9, 3);

                put_world(r, 64, 96, 32);
                r->anim = ended;
                r->draw_as = draws[d];
                r->mode = 1;
                sis_drive_project(r);
                assert(rd_be32(sis_draw_rec) == 0);
                assert(r->screen.all == 0);
                assert(r->anim_shown == 0);
                assert(sis_pub_x == 0);
            }

            /* AND A draw_as OF 0 DOES NOT LOOK AT ALL, so the same -1
             * projects normally. */
            {
                struct sis_drive_rec *r = stage(REC_AT, 9, 3);

                put_world(r, 64, 96, 32);
                r->anim = ended;
                sis_drive_project(r);
                assert(r->screen.w.col == want_col(64, 96));
                assert(r->anim_shown == ended);
            }
        }

        /* O7: FLAVOR 6 HANDS ITS PROGRESS COUNT OVER, SIGNED. $133F0
         * reads +$25 as a byte and extends it twice, so $FF arrives as
         * -1 and not 255. */
        {
            static const struct {
                uint8_t n;
                int32_t want;
            } counts[] = {
                { 0u, 0 }, { 9u, 9 }, { 0x7Fu, 127 },
                { 0x80u, -128 }, { 0xFFu, -1 },
            };
            unsigned c;

            for (c = 0; c != sizeof counts / sizeof counts[0]; c++) {
                struct sis_drive_rec *r = stage(REC_AT, 6, 3);

                put_world(r, 64, 96, 32);
                r->anim = cur1;
                r->loop2_n = counts[c].n;
                sis_drive_project(r);
                assert(n_1d06a == 1);
                assert(seen_1d06a == counts[c].want);
                assert(n_26b66 == 0);
            }
        }

        /* O8: FLAVOR 3 TURNS ITS FRAME CURSOR INTO A CUE. The distance
         * from the sequence it came from, over eight, is the column into
         * sis_projcue; the answer is one of the four arms $26B66 has.
         *
         * THE DIVISOR IS EIGHT AND NOT FOUR, which is what a port
         * reading the pointer difference as an entry index would get
         * wrong: at a distance of 8 the column is 1, not 2 - which is
         * why the sweeps below run the whole arm rather than stopping at
         * one agreeing case.
         *
         * THESE SWEPT EIGHT COLUMNS WHEN sis_projcue WAS A FLAT [15],
         * and the eighth is what made that length look right. The table
         * is a [2][7]: $1DEC0 puts level 1's spawn list at $1DF26, so a
         * fifteenth entry was sis_spawn1's first byte, and $1342E never
         * reads it. Staging a column of 7 here proved only that the test
         * could reach past the arm. */
        {
            unsigned i;

            for (i = 0; i != SIS_PROJCUE_STEPS; i++) {
                struct sis_drive_rec *r = stage(REC_AT, 3, 3);

                put_world(r, 64, 96, 32);
                cuetab[(size_t)i * 2] = &sis_driveframes[0];
                r->anim_a = cuetab;
                r->anim = cuetab + (size_t)i * 2;
                sis_drive_project(r);
                assert(n_26b66 == 1);
                assert(seen_26b66 == (int32_t)(int8_t)sis_projcue[0][i]);
                assert(n_1d06a == 0);
            }

            /* AND THE $21192 SEQUENCE TAKES THE OTHER ARM, which is what
             * $13424's add of seven selects and nothing else reaches. */
            for (i = 0; i != SIS_PROJCUE_STEPS; i++) {
                struct sis_drive_rec *r = stage(REC_AT, 3, 3);

                put_world(r, 64, 96, 32);
                /* THE TABLE ITSELF, which the arm recognizes by identity.
                 * A drawreq row's first long is a frame and its second
                 * is the request, so a cursor over it steps two entries
                 * to the row: the cast is that reading, and typing a
                 * drawreq row as a struct is what would retire it. */
                r->anim_a = (const struct sis_frame *const *)sis_drawreq_21192;
                r->anim = r->anim_a + (size_t)i * 2;
                sis_drive_project(r);
                assert(n_26b66 == 1);
                assert(seen_26b66 == (int32_t)(int8_t)sis_projcue[1][i]);
            }

            /* AND THE PLATEAU SPANS THE ARM BOUNDARY: the rising arm
             * ends on the value the falling arm starts at, which is what
             * made the flat reading look like one table with a peak in
             * the middle. */
            assert(sis_projcue[0][SIS_PROJCUE_STEPS - 1] == sis_projcue[1][0]);

            /* AND THE ARMS ARE COMPLEMENTS at every column, summing to
             * the highest arm $26B66 answers to. A swapped pair of arms
             * keeps that sum, so it is checked beside the sweeps above
             * and not instead of them. */
            for (i = 0; i != SIS_PROJCUE_STEPS; i++) {
                assert(sis_projcue[0][i] + sis_projcue[1][i] == 3);
            }
        }

        /* O9: AND NO OTHER FLAVOR REACHES EITHER TAIL. The two arms are
         * separate `cmpi.b`s at $133E8 and $13402, so a port that wrote
         * them as one switch would still pass O7 and O8. */
        {
            static const uint8_t others[] = { 0u, 1u, 2u, 4u, 5u, 7u,
                                              9u, 0x0Bu, 0xFFu };
            unsigned f;

            for (f = 0; f != sizeof others / sizeof others[0]; f++) {
                struct sis_drive_rec *r = stage(REC_AT, others[f], 3);

                put_world(r, 64, 96, 32);
                r->anim = cur1;
                r->loop2_n = 9;
                sis_drive_project(r);
                assert(n_1d06a == 0);
                assert(n_26b66 == 0);
            }
        }
    }

    /* NEITHER NEIGHBOR WAS ENTERED. $12F44 reaches the list's remove
     * and nothing past it, so the post and the frame wait stay at zero
     * across every case above. */
    assert(n_26f3e == 0);
    assert(n_wait == 0);

    /* $12D46. THE SENTINEL, FROM BOTH SIDES. A -1 from the scan must
     * leave the record untouched, and an address must reach sub-op 0
     * with the CALLER's script: the ROM saves it in D2 across the
     * search, so a port reading it back from the scan's answer would
     * pass this only by accident. */
    {
        struct sis_drive_rec *r = stage(REC_AT, 0, 0);

        r->status = 0x5A;
        r->mode = 0x5B;
        r->script_park = 0xDEADBEEFu;
        free_rec = NULL;
        n_12d6e = 0;
        sis_drive_plant(0x1D854);
        assert(n_12d6e == 1);
        assert(r->status == 0x5A);
        assert(r->mode == 0x5B);
        assert(r->script_park == 0xDEADBEEFu);

        free_rec = r;
        n_12d6e = 0;
        sis_drive_plant(0x1D854);
        assert(n_12d6e == 1);
        assert(r->status == 1);
        assert(r->mode == 3);
        assert(r->script_park == 0x1D854u);
    }

    /* ---- P: $12FD0, the 25 drive steps and the record pass -------- */
    {
        int k;
        struct sis_drive_rec *over;

        /* EVERY RECORD IN MODE 4, which is the one arm of
         * sis_drive_step that writes a field and calls nothing: it
         * points the sequence at sis_animempty and asks for a publish
         * that a draw_as of 1 then declines. Flavor 0 keeps the three
         * cursor counters out of it. The poison is per record, so a
         * step that ran on the wrong one shows up as a record left
         * holding its own number. */
        for (k = 0; k < 25; k++) {
            sis_driverec[k].status = 1;
            sis_driverec[k].mode = 4;
            sis_driverec[k].draw_as = 1;
            sis_driverec[k].flavor = 0;
            sis_driverec[k].anim = &distinct[k];
        }

        /* THE RECORD AFTER THE LAST, staged the same way: sis_actorrec
         * begins where sis_driverec ends, so a loop running to 26 steps
         * these bytes as a drive record and the sentinel below moves.
         * That is one of the two edits this group exists to catch; the
         * other is a loop that stops at 24, which leaves record 24
         * holding its poison. */
        over = (struct sis_drive_rec *)(void *)&sis_actorrec[0];
        over->status = 1;
        over->mode = 4;
        over->draw_as = 1;
        over->flavor = 0;
        over->anim = &distinct[25];

        /* P1: TWENTY-FIVE STEPS, ONE RECORD APART. The count and the
         * stride are the whole of the third piece of this routine. */
        n_11ac2 = 0;
        sis_level = 0;
        sis_reccount[0] = 0;
        sis_drive_tick();
        assert(n_11ac2 == 0);
        for (k = 0; k < 25; k++) {
            assert(sis_driverec[k].anim == sis_animempty);
        }
        assert(over->anim == &distinct[25]);

        /* P2: the record pass runs when the count is set, and the
         * steps still run after it. */
        for (k = 0; k < 25; k++) {
            sis_driverec[k].anim = &distinct[k];
        }
        n_11ac2 = 0;
        sis_reccount[0] = 1;
        sis_drive_tick();
        assert(n_11ac2 == 1);
        for (k = 0; k < 25; k++) {
            assert(sis_driverec[k].anim == sis_animempty);
        }

        /* P3: and the level gate keeps the plant scan out with the
         * level at anything but 2, which is what P1 and P2 ran at.
         * sis_nslots is left alone here: a scan that ran would read
         * the slots, and nothing in this group stages them. */
        for (k = 0; k < 25; k++) {
            sis_driverec[k].anim = &distinct[k];
        }
        sis_reccount[0] = 0;
        sis_level = 2;
        sis_nslots = 0;
        sis_drive_tick();
        for (k = 0; k < 25; k++) {
            assert(sis_driverec[k].anim == sis_animempty);
        }
        assert(over->anim == &distinct[25]);
    }

    printf("test_drive: ok\n");
    return 0;
}
