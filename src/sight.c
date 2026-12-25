/* $1281C: the shadow gate.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE BECAUSE $264AA FOLLOWS IT. The gate decides whether a
 * record casts a shadow and hands the ones that do to the sight builder
 * at $264AA, which is the next routine in this chain and will land
 * beside it. setup.c is $259B4's own work, bringing a slot to its
 * starting state, and this is not that however often $259B4 calls it.
 */

#include <stdint.h>

#include "sight.h"

#include "mobrec.h"
#include "players.h"
#include "romdata.h" /* sis_sightrow, the three step patterns */
#include "recmap.h" /* the typed cells: sis_slots */
#include "romcall.h"

/* $1281C, tagged for tools/audit.py (FUN_0001281c).
 *
 * Clear the record's shadow flag, decide from its screen y whether it
 * casts one at all, and if it does set the flag and hand the record to
 * the builder.
 *
 * THE WINDOW IS LOPSIDED AND BOTH ENDS ARE OFF BY ONE from the obvious
 * reading. $12830 compares a `moveq -0x10` against the word and takes
 * `bge` OUT, so -$10 itself fails and -$F passes; $12834's `cmpi.w
 * #0x100` with `bge` out puts $FF in and $100 out. Neither end is the
 * inclusive bound it looks like, and a port with one `>=` too many
 * still reads correctly in the middle of the range.
 *
 * THE FLAG IS INVERTED, and reading it as "is a player" is the natural
 * mistake. $12842 and $1284C compare the record against the two player
 * slots and $12856 clears D1 when it is NEITHER; $1285C then takes
 * `seq` on that and $1285E negates, so the long pushed at $12860 is 1
 * for a record that is NOT a player slot and 0 for one that is.
 *
 * $12828's `andi.w #-1` is not modeled: masking a word with $FFFF
 * changes nothing and only sets the flags, which the compare that
 * follows sets again.
 */
void sis_gate(struct sis_player_rec *rec)
{
    int16_t y;

    /* CLEARED BEFORE THE WINDOW IS READ, in that order: $12820 is the
     * first instruction after the frame read, so a record that fails
     * the window comes back clear whatever it held on entry. */
    rec->shadow = 0;

    y = rec->trail[0].w.row;
    if (y <= -0x10 || y >= 0x100)
        return;

    rec->shadow = 1;
    sis_rom_264aa(rec, rec != &sis_slots[0] && rec != &sis_slots[1]);
}


/* $264AA's prologue, tagged for tools/audit.py (FUN_000264aa).
 *
 * DELIBERATELY INCOMPLETE. Everything to $2670A is here and the column
 * walk from $26706 is not, so the function returns where the loop would
 * begin. Nothing calls it but the host tests.
 *
 * THE WINDOW STAYS IN LOCALS. Nine values fall out of this prologue and
 * the walk reads every one, which invites a struct to carry them across
 * the two halves; that struct is what this project already deleted once
 * as sis_sstate, a state record the ROM does not have. One routine is
 * one function, so the walk lands inside this one rather than beside it.
 *
 * WHAT A HOST TEST CAN SEE, therefore, is where the cursor ended up,
 * what the clear wrote, and which gate returned. The nine window values
 * are unobservable until the walk uses them, which is a real limit of
 * this half and not a claim that they are right. */
void sis_sight(struct sis_mob_head *rec, int16_t mode)
{
    struct sis_sight_tri *buf;
    int16_t nclear;
    int16_t span;
    int16_t ybound;
    int16_t ylow;
    int16_t col;
    int16_t hsplit;
    int16_t hjoint;
    const uint8_t *step;
    int32_t pos_x;
    int32_t pos_y;
    int16_t i;

    /* THE MODE CHOOSES THE BUFFER, and each lives in its own record. */
    if (mode < 2) {
        buf = ((struct sis_player_rec *)rec)->sight;
        nclear = 5;
    } else if (mode == 2) {
        buf = ((struct sis_actor_rec *)rec)->sight;
        nclear = 5;
    } else {
        buf = ((struct sis_f0f_rec *)rec)->sight;
        nclear = 3;
    }
    sis_sightcur = (uint16_t *)(void *)buf;

    /* ONE WORD PER TRIPLE, not three: $264F6 is `clr.w (A0)` followed by
     * `addq.l #6,A0`. AND THE CURSOR IS NOT MOVED, because the clear
     * walks a copy in A0 and never stores it back, so it still points at
     * the first triple when the walk starts appending. */
    for (i = 0; i < nclear; i++) {
        buf[i].first = 0;
    }

    /* MODE 0 ONLY, from $26500's `tst.w D3w`. Six conditions each send
     * the routine on, and failing all six clears the flag and returns:
     * the early-out is the fall-through, which is why this reads
     * inverted against the branches. */
    if (mode == 0) {
        struct sis_player_rec *p = (struct sis_player_rec *)rec;

        if (p->cls != 0 && p->unk_59 != 0xFFu && p->cls != 0x0Au
            && p->mode != 0x09u && p->mode != 0x0Bu && p->mode != 0x0Au) {
            p->shadow = 0;
            return;
        }
        /* THEN THREE MODES RETURN WITHOUT CLEARING IT, $26542 to $26556.
         * Clearing here too would be invisible on any record whose flag
         * is already zero, which is most of them. */
        if (p->mode == 0x04u || p->mode == 0x06u || p->mode == 0x0Au) {
            return;
        }
    }

    pos_x = (int32_t)rec->pos_x.all;
    pos_y = (int32_t)rec->pos_y.all;

    if (mode < 2) {
        /* $2656C READS THE FIRST TRAIL ENTRY AS ONE LONG and splits it:
         * the column out of the high word, the row out of the low. The
         * two `andi.w #-1` are masks with every bit set and move
         * nothing. */
        const struct sis_player_rec *p = (const struct sis_player_rec *)rec;

        col = p->trail[0].w.col;
        ylow = p->trail[0].w.row;
        span = 3;
        ybound = 0x0E;
        if (mode == 0
            && (p->mode == 0x01u || p->mode == 0x02u || p->mode == 0x05u
                || p->mode == 0x09u)) {
            span = 5;
            ybound = 0x20;
        }
    } else if (mode == 2) {
        /* TWO INDIRECTIONS TO A FRAME: $265BE reads the actor record's
         * anim, which is a `struct sis_frame **`, and then the frame it
         * points at. The four bytes this reads out of it are the frame's
         * leading run, which had no reader until now. */
        const struct sis_actor_rec *a = (const struct sis_actor_rec *)rec;
        /* THE INNER LONG IS READ BIG-ENDIAN, not as a native sis_ptr.
         * On the 68010 the two are the same load; on a host a native
         * read would byte-swap a pointer the board stores the other way
         * round, so a fixture staging one would have to stage it
         * backwards to agree. */
        const struct sis_frame *f =
            SIS_AS_CONST(struct sis_frame, rd_be32(SIS_AT(a->anim)));

        span = ((int8_t)f->res_00[2] > 2) ? 5 : 3;
        ybound = (int16_t)((int16_t)(int8_t)f->res_00[3] << 3);
        col = (int16_t)((int16_t)(int8_t)f->res_00[0]
                        + (int16_t)a->sight[0].first);
        /* $265E2 WRITES A BYTE INTO THE LOW HALF OF A WORD SLOT and then
         * sign-extends THAT BYTE, discarding whatever the high half
         * held, so this is one signed byte and not a word. */
        ylow = (int16_t)((int16_t)(int8_t)f->res_00[1]
                         + (int16_t)a->sight[0].unk_02);
    } else {
        const struct sis_f0f_rec *g = (const struct sis_f0f_rec *)rec;

        span = 3;
        ybound = 0x10;
        col = (int16_t)(g->sight[0].first + 3);
        ylow = (int16_t)(g->sight[0].unk_02 - 8);
    }

    ybound = (int16_t)(ybound + ylow);

    /* TWO ROUNDINGS OF ONE SUM, AND THE DIFFERENCE IS THE POINT. $26616
     * shifts each position right 19 and adds; $2663C adds first and
     * shifts the sum. They disagree exactly when the bits the shift
     * discards would have carried, and $26672 compares them to pick the
     * step pattern. Writing either one twice collapses three patterns to
     * one. */
    hsplit = (int16_t)((int16_t)(pos_y >> 19) + (int16_t)(pos_x >> 19)
                       - 0x15);
    hjoint = (int16_t)((int16_t)((pos_y + pos_x) >> 19) - 0x15);

    col = (int16_t)(col >> 3);
    if (mode == 2) {
        col = (int16_t)(col + ((span == 3) ? 1 : 2));
    }

    if (hsplit != hjoint) {
        step = &sis_sightrow[2][0];
    } else if ((((int32_t)col ^ (int32_t)hsplit) & 1) != 0) {
        step = &sis_sightrow[1][0];
    } else {
        step = &sis_sightrow[0][0];
    }

    /* A THREE-WIDE WINDOW STARTS ONE COLUMN BACK AND ONE STEP IN; a
     * five-wide one starts two back, at the pattern's head. */
    if (span == 3) {
        step++;
        col = (int16_t)(col - 1);
    } else {
        col = (int16_t)(col - 2);
    }

    /* CLAMPED AT BOTH ENDS, and the low end walks the pattern forward by
     * as many columns as it dropped rather than restarting it. */
    if (col < 0) {
        span = (int16_t)(span + col);
        step -= col;
        col = 0;
    } else if ((int32_t)span + (int32_t)col > 0x24) {
        span = (int16_t)(0x24 - col);
    }

    /* THE WALK FROM $26706 IS NOT WRITTEN. Everything above is the
     * window it takes; see sight.h. */
    (void)step;
    (void)span;
    (void)ybound;
    (void)hjoint;
    (void)col;
}
