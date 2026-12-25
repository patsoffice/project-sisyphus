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

#include "display_mob.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "pace.h"
#include "recmap.h"
#include "romcall.h"

/* THE TWO CALLS display_mob.c MAKES AND THIS FILE DOES NOT WANT. Neither
 * is reachable from $12F44: the post and the frame wait belong to
 * $18E6C's neighbors in that file, and linking the file is what drags
 * them in. They count rather than assert, so a case that reached one
 * through the remove would be visible rather than silent. */
static int n_26f3e;
static int n_wait;

void sis_rom_26f3e(void)
{
    n_26f3e++;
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

static struct sis_drive_rec *rec_at(uint32_t off)
{
    return (struct sis_drive_rec *)(void *)&image[off];
}

/* A live record of the given flavor, with one motion object in the list
 * carrying its (flavor, index) pair and one belonging to another record,
 * so a remove that matched too widely would show. */
static struct sis_drive_rec *stage(uint32_t off, uint8_t flavor,
                                   uint8_t index)
{
    struct sis_drive_rec *r;

    memset(image, 0, sizeof image);
    sis_host_image = image;
    memset(sis_olist, 0, sizeof(sis_olist));
    memset(sis_dlist, 0xFF, sizeof(sis_dlist));
    wr_be32(sis_draw_rec, 0);
    wr_be32(sis_drawn_frame, 0);
    sis_reccount[0] = 5;

    r = rec_at(off);
    r->status = 1;
    r->mode = 3;
    r->flavor = flavor;
    r->res_19 = index;

    sis_olist[0].kind = flavor;
    sis_olist[0].index = index;
    sis_olist[1].kind = 0x29;
    sis_olist[1].index = 4;
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_dlist[2] = 0xFF;
    return r;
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
        assert(rd_be32(r->res_3A) == 0x0001DE9Eu);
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

        r->res_1C[2] = 1;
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
        r->res_1C[2] = 2;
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
            assert(rd_be32(r->res_3A) == 0);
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
            assert(rd_be32(r->res_3A) == 0x0001DE9Eu);
            assert(r->status == 1);
        }
    }

    /* NEITHER NEIGHBOR WAS ENTERED. $12F44 reaches the list's remove
     * and nothing past it, so the post and the frame wait stay at zero
     * across every case above. */
    assert(n_26f3e == 0);
    assert(n_wait == 0);

    printf("test_drive: ok\n");
    return 0;
}
