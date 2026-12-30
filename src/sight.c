/* $264AA: the sight builder.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THE GATE THAT CALLS THIS IS IN shadow.c, and it is the one that moved.
 * $1281C used to have this file, from when $264AA was still Atari's and
 * all our code here was the gate; now that the builder is ported it is
 * what the name describes, and a file called sight.c holding only a
 * caller of the sight routine was the wrong way round.
 *
 * THEY ARE APART AND NOT MERELY NAMED APART, for the reason region.c is
 * its own file: test_setup links the gate to exercise $1281C and stubs
 * this, which is how it checks the boolean $1281C derives. Linked
 * together, every group in that file would have to stage a level header,
 * 36 column bitmaps and a height probe before asserting anything about
 * $259B4, and the records it stages are not game states: the scan row
 * below comes from a record's position, so an arbitrary one starts the
 * scan past the end of its own bitmap and $26AE2's unbounded byte walk
 * runs off the image.
 */
#include <stddef.h>
#include <stdint.h>

#include "heightfield.h"
#include "membus.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "romdata.h"
#include "sight.h"

/* ONE WORD THROUGH THE CURSOR, AND THE CURSOR MOVES. Every append in
 * $264AA is `move.w D,(A0)+` followed by `move.l A0,(A3)`, so the stored
 * cursor advances two bytes a word and crosses from one triple into the
 * next: the walk emits three words per column it reports and the triples
 * are a consequence of that, not a bound on it. */
static void sis_sight_emit(uint16_t w)
{
    /* BIG-ENDIAN THROUGH THE CURSOR, because the triples it fills are
     * declared SIS_BE and a native store would disagree with every field
     * that reads them back. On the 68010 this is the same `move.w`;
     * only a host can tell the two apart, which is why nothing on the
     * board would have caught a native store here. */
    wr_be16((uint8_t *)sis_sightcur, w);
    sis_sightcur++;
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
    const uint8_t *bits;
    int32_t pos_x;
    int32_t pos_y;
    int16_t i;
    int16_t c;
    uint16_t found;
    int16_t base;

    /* THE MODE CHOOSES THE BUFFER, and each lives in its own record. */
    if (mode < 2) {
        buf = ((struct sis_player_rec *)rec)->sight;
        nclear = 5;
    } else if (mode == 2) {
        buf = ((struct sis_actor_rec *)rec)->sight;
        nclear = 5;
    } else {
        buf = ((struct sis_bird_rec *)rec)->sight;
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

        span = (f->unk_02 > 2) ? 5 : 3;
        ybound = (int16_t)((int16_t)f->unk_03 << 3);
        /* THE PAIR IS THE RECORD'S SCREEN POSITION, +$28 and +$2A, which
         * $265C4 reaches with one `lea $28(a4),a0` and then walks with a
         * post-increment. READING sight[0] INSTEAD IS FOUR BYTES OFF and
         * is what this port did until the $1493C row caught it: the
         * triples begin where the pair ends, so the wrong read lands on
         * the buffer this routine is about to fill and the column comes
         * out of last frame's shape word. */
        col = (int16_t)((int16_t)f->base_x + (int16_t)a->screen.w.col);
        /* $265E2 WRITES A BYTE INTO THE LOW HALF OF A WORD SLOT and then
         * sign-extends THAT BYTE, discarding whatever the high half
         * held, so this is one signed byte and not a word. */
        ylow = (int16_t)((int16_t)f->base_y + (int16_t)a->screen.w.row);
    } else {
        const struct sis_bird_rec *g = (const struct sis_bird_rec *)rec;

        span = 3;
        ybound = 0x10;
        /* THE SAME PAIR, SIX BYTES EARLIER in this record: $26600 is
         * `lea $20(a1),a0`, and $199D6 is what writes it. */
        col = (int16_t)(g->screen.w.col + 3);
        ylow = (int16_t)(g->screen.w.row - 8);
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

    /* THE SCROLL BASE the two height answers are measured against, and
     * the one place this file reads the level header's origin.
     *
     * THROUGH THE FIELD, NOT PAST THE RESERVED ARRAY. This read was
     * `rd_be16(&sis_lvlrec->res_04[0x0C])` - res_04 begins at +$04, so
     * index $0C is +$10, which is `origin` and has been named since
     * $144E4 was ported. The subscript was twelve bytes into an eight
     * byte array once +$0C was named too, and -Warray-bounds caught it
     * in the host build; it was reaching the right word by arithmetic
     * on the wrong field the whole time. */
    base = (int16_t)((int16_t)sis_camtotal - (int16_t)rd_be16(sis_lvlrec->origin));
    found = 0;
    /* SIS_RAM_45C SHIFTS THE WHOLE TABLE, in bytes and not in columns:
     * $266E2 sign-extends the word and $266F4 adds it to the pointer
     * after the column has already been scaled. IT READS ZERO EVERYWHERE
     * THIS PORT HAS BEEN WATCHED, which is exactly why it is written out
     * rather than dropped: a port without it agrees with this one on
     * every window reachable today. */
    bits = (const uint8_t *)sis_lvlrec
           + offsetof(struct sis_level_header, colbits)
           + (ptrdiff_t)col * 4 + sis_ram_45c;

    for (c = col; c < (int16_t)(col + span); c++, step++) {
        const uint8_t *p;
        const uint8_t *q;
        uint16_t mask;
        uint16_t bit;
        int16_t row;
        int16_t h;
        int16_t h2;
        int16_t adj;
        int emitted = 0;

        /* THE ROW THIS COLUMN STARTS AT, the step pattern's byte added to
         * the split height and floored at zero. */
        row = (int16_t)(hsplit + (int16_t)*step);
        if (row < 0) {
            row = 0;
        }

        /* THE TERRAIN LIST FIRST, and only for the two player modes.
         * sis_sightcol is NULL where the ROM's directory word is zero,
         * which is the same skip without the second indirection. */
        if (mode < 2) {
            const struct sis_sight_ent *e = sis_sightcol[c][sis_level];

            for (; e != NULL && e->row != SIS_SIGHT_END; e++) {
                int16_t at;

                if ((int16_t)e->row < row) {
                    continue;
                }
                /* PAST THE ENTRY'S REACH ENDS THE LIST, it does not skip
                 * the entry: $26948 branches out of the loop. */
                if (row < (int16_t)(e->row - e->span)) {
                    break;
                }

                at = (int16_t)(base + e->dy);

                if ((int16_t)e->code >= 0 && (int16_t)e->code <= 7) {
                    if ((int32_t)ylow - (int32_t)e->code <= (int32_t)at) {
                        goto blocked;
                    }
                } else if (e->code == 8) {
                    if (ybound <= at) {
                        goto next_column;
                    }
                } else if ((int16_t)e->code < 0) {
                    if (e->code == 0xFFFEu) {
                        /* THE ONLY ARM THAT READS THE RECORD'S GROUND,
                         * and it reads the HIGH WORD: $26A18 shifts the
                         * long right 16 before comparing. */
                        if (e->value
                            <= (int16_t)(rec->ground.all >> 16)) {
                            goto next_column;
                        }
                        goto blocked;
                    }
                    if (row == (int16_t)e->row
                        && hjoint == (int16_t)e->row) {
                        goto next_column;
                    }
                } else if (ybound < at) {
                    /* ABOVE 8 IS A JUMP, not a value: the low byte of
                     * the code becomes the row the bitmap scan starts
                     * from, and the list stops being consulted. */
                    row = (int16_t)(e->code & 0xFFu);
                    break;
                }

                sis_sight_emit((uint16_t)e->value);
                sis_sight_emit((uint16_t)((uint16_t)c << 3));
                sis_sight_emit((uint16_t)at);
                goto next_column;
            }
        }

        /* THE FIRST SET ROW AT OR AFTER `row`, out of this column's bits.
         * sis_firstbit masks off the rows already behind the scan. */
        p = SIS_AS_CONST(uint8_t,
                         rd_be32(bits + (ptrdiff_t)(c - col) * 4));
        q = p + (row >> 3);
        mask = (uint16_t)(*q & sis_firstbit[row & 7]);
        row = (int16_t)(row & ~7);
        if (mask == 0) {
            const uint8_t *r = q;

            /* UNBOUNDED BY DESIGN: $26AE2 walks forward until a byte is
             * nonzero with no limit, so the data has to guarantee one.
             * A clamp here would be a guess about terrain this routine
             * trusts. */
            do {
                r++;
            } while (*r == 0);
            mask = (uint16_t)(int16_t)(int8_t)*r;
            row = (int16_t)(row + (int16_t)((r - q) * 8));
        }
        for (bit = 1; (bit & mask) == 0; bit = (uint16_t)(bit << 1)) {
            row++;
        }

        /* THE PARITY THE HEIGHT PROBE READS, which is why the two calls
         * below cannot be reordered or hoisted. */
        sis_probebias = (uint32_t)((int32_t)(row ^ c) & 1);
        adj = (int16_t)((int16_t)(row * 4) - (int16_t)sis_camtotal);
        h = (int16_t)(sis_height(row, c, 0) - adj);

        if ((int32_t)ybound + 0x10 < (int32_t)h) {
            goto blocked;
        }
        if ((int32_t)ylow - 0x10 > (int32_t)h) {
            goto next_column;
        }

        sis_probebias ^= 1u;
        adj = (int16_t)(adj + 4);
        h2 = (int16_t)(sis_height(row + 1, c, 2) - adj);

        if (ylow >= h2 && ylow >= h) {
            goto next_column;
        }
        if (ybound <= h2 && ybound <= h) {
            goto blocked;
        }

        /* THE SLOPE, as a shape and an offset off whichever of the two
         * answers is lower. The parity decides which answer is which, and
         * the $8000 marks the order rather than being part of the shape:
         * $26A5C adds it rather than or-ing it, which differ if a shape
         * ever has its top bit set. */
        {
            int odd = (sis_probebias != 0u);
            int16_t a = (int16_t)(odd ? h : h2);
            int16_t b = (int16_t)(odd ? h2 : h);
            int16_t d = (int16_t)((b < a) ? (a - b) : (b - a));
            int16_t lo = (int16_t)((b < a) ? b : a);

            sis_sight_emit((uint16_t)(sis_sightshape[d]
                                      + ((b < a) ? 0x8000u : 0u)));
            sis_sight_emit((uint16_t)((uint16_t)c << 3));
            sis_sight_emit((uint16_t)(lo + sis_sightdy[d]));
        }
        goto next_column;

blocked:
        /* THE COLUMN IS BLOCKED: mark it found and emit the flat shape.
         * The bit is indexed from the window's first column, not from
         * zero, which is what makes the all-found test below work after
         * the clamp moved `col`. */
        found = (uint16_t)(found | (uint16_t)(1u << (unsigned)(c - col)));
        sis_sight_emit(SIS_SIGHTSHAPE_STEEP);
        sis_sight_emit((uint16_t)((uint16_t)c << 3));
        sis_sight_emit((uint16_t)(ybound - 0x2F));
        emitted = 1;

next_column:
        (void)emitted;
    }

    /* EVERY COLUMN BLOCKED CLEARS THE SHADOW, and so does the middle
     * three of a five-wide window on mode 0 alone. A span clamped to
     * zero satisfies the first test with no columns walked at all, which
     * is the ROM's own arithmetic and not an edge this port invented. */
    if (mode < 2) {
        struct sis_player_rec *p = (struct sis_player_rec *)rec;

        /* ONE TEST RATHER THAN A CHAIN: the two conditions are not
         * alternatives with different outcomes, they are two ways for
         * the same thing to be true, and both end in the same store. */
        if ((int32_t)(int16_t)found == (1L << (unsigned)span) - 1
            || (mode == 0 && span == 5 && (found & 0x0Eu) == 0x0Eu)) {
            p->shadow = 0;
        }
    }
}

/* $150D0, tagged for tools/audit.py (FUN_000150d0).
 *
 * PROJECT AN ACTOR AND ASK FOR ITS SIGHT LIST. One argument, the record,
 * read off the frame at $150D4. No answer.
 *
 * THE PROJECTION IS ISOMETRIC and the two axes come apart cleanly:
 * $150F0 takes y less x for the column and $1510A takes their mean,
 * which the height and the scroll then move, for the row. A board turned
 * 45 degrees is what makes y-x one axis and y+x the other.
 *
 * IT PUBLISHES x AND y, into sis_pub_x and sis_pub_y rather than into
 * locals: $150E8 and $150EE store the two words to $400690 and
 * $400692. THE PUBLISH IS THE POINT, not the reading back. The cells
 * are how the rest of the frame sees where this actor was put, and a
 * port that kept the two axes in registers would leave them stale,
 * which group P1 catches.
 *
 * READING THEM BACK THROUGH THE CELLS, AS BELOW, IS FIDELITY AND NOT A
 * CHECKABLE FACT, which is worth saying because it looks like one.
 * Nothing runs between the stores and the reads, so a port that used
 * the record's own words instead cannot be told apart by any input:
 * that break was written, run, and ACCEPTED by every group here, which
 * is the only honest reason to call it equivalent rather than right.
 *
 * THE MEAN IS TAKEN AS A LONG, which is the one place the widths matter:
 * $1510C and $15110 sign-extend both words before $15112 adds them, so
 * the sum cannot wrap, and $15114's `asr.l` then halves it with the sign
 * kept. Adding them as words would wrap at $8000 and halve the wrong
 * number. */
void sis_actor_sight(struct sis_actor_rec *rec)
{
    int16_t col;
    int16_t row;

    /* $150E4-$150EE. Both are the WHOLE part: the ROM reads the word at
     * +$0C and +$10, which is the half of the fixed-point pair above
     * the point. */
    sis_pub_x = rec->pos_x.w.whole;
    sis_pub_y = rec->pos_y.w.whole;

    /* $150F0-$150F4. */
    col = (int16_t)((int16_t)(sis_pub_y - sis_pub_x) + 0x88);

    /* $150F8-$15116. The row starts at the scroll plus the actor's
     * ground height, then the mean of the two axes comes off it. */
    row = (int16_t)((int16_t)sis_camtotal + rec->ground.w.whole);
    row = (int16_t)(row + 0x54);
    row = (int16_t)(row
                    - (int16_t)(((int32_t)sis_pub_y + (int32_t)sis_pub_x) >> 1));

    /* $15118-$15130. */
    rec->screen.w.col = col;
    rec->screen.w.row = row;

    /* $15134-$1513A. MODE 2, which is what makes the builder read the
     * animation frame for its window and clear five triples rather than
     * three. */
    sis_sight((struct sis_mob_head *)rec, 2);
}
