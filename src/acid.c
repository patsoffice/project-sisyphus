/* The acid pools: $175C8, the overlap test against them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "acid.h"

#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "scriptdata.h" /* struct sis_spawn_entry */
#include "screenpos.h"
#include "sndcue.h"
#include "setup.h"

/* $175C8, tagged for tools/audit.py (FUN_000175c8).
 *
 * DID THE MARBLE FALL IN AN ACID POOL? One argument, the marble's
 * record, read off the frame at $175D0. The answer is a long and the
 * only caller, $123DA, tests it with `tst.l`.
 *
 * TWO LEVELS AND NO OTHERS. $175D4 and $175DE compare sis_level against
 * 2 and 5, and anything else returns zero without looking at a pool.
 * Those are the third and sixth levels, zero based.
 *
 * THE PROBE IS A SEVEN-WIDE SQUARE on the published point, not the point
 * itself: $175F4 takes three off each axis and $175F8 and $17606 put
 * the far edge six beyond. It reads sis_pub_x and sis_pub_y, which
 * $150D0 and the other projections write, so what is tested is where
 * the caller last PUT something and not where the record says it is.
 *
 * EACH POOL'S BOX COMES FROM ITS ANIMATION FRAME, through two
 * indirections ($1761A and $1761E), and a frame pointer of -1 means a
 * DEFAULT BOX of (-2,-2) by 12 by 12. The four bytes are the frame's
 * own leading run, signed, which struct sis_frame already names.
 *
 * THE OVERLAP TEST ONLY LOOKS AT THE PROBE'S OWN EDGES. An axis
 * overlaps if the near edge is inside the pool's span or the far edge
 * is, which MISSES A POOL ENTIRELY INSIDE THE PROBE. That is Atari's
 * test as written at $17660 through $17688 and not a simplification
 * here: with a 7-wide probe and pools 12 across the case cannot arise,
 * which is presumably why it was never a bug.
 *
 * WHAT IT DOES ON A HIT: respawn sub-op 9, sound $5E, the pool's index
 * into the marble's cls, and $1C into the pool's +$25. Then it stops;
 * no second pool is considered.
 *
 * THE ANSWER SHARES A REGISTER WITH THE RIGHT EDGE, which is the one
 * thing here a port cannot simply transcribe. D2 holds each pool's
 * right edge at $17650 and the hit flag at $1768A, and $176C4 returns
 * its LOW BYTE sign-extended. So a run that finds no pool does not
 * return zero: it returns the last live pool's right edge, truncated to
 * a byte, and the caller reads any nonzero as a hit. `edge` below is
 * that register, and it is written exactly where the ROM writes it.
 *
 * ITS ONE UNREACHABLE CORNER IS THE ZERO. If no pool is live at all,
 * the ROM never writes D2 in the loop and returns THE CALLER'S D2,
 * whatever $121B8 left there. No C expression means that. Zero is what
 * this returns, chosen and not transcribed, and it is the only value in
 * this routine that is ours rather than the ROM's. */
int32_t sis_acid_touch(struct sis_player_rec *rec)
{
    int16_t x0;
    int16_t x1;
    int16_t y0;
    int16_t y1;
    int16_t edge = 0;
    int i;

    /* $175D4-$175EA. */
    if (sis_level != 2 && sis_level != 5) {
        return 0;
    }

    /* $175EE-$17606. Word arithmetic throughout: the ROM keeps the far
     * edges in address registers, which add as longs, but every
     * comparison below is a `.w`, so the low word is all that is read. */
    x0 = (int16_t)(sis_pub_x - 3);
    x1 = (int16_t)(x0 + 6);
    y0 = (int16_t)(sis_pub_y - 3);
    y1 = (int16_t)(y0 + 6);

    for (i = 0; i != 7; i++) {
        struct sis_acid_rec *p = &sis_acidrec[i];
        uint32_t frame;
        int16_t ox;
        int16_t oy;
        int16_t ex;
        int16_t ey;
        int16_t left;
        int16_t right;
        int16_t top;
        int16_t bottom;

        /* $17612. */
        if (p->status == 0) {
            continue;
        }

        /* $1761A-$17646. */
        frame = rd_be32(SIS_AT(p->anim));
        if (frame == 0xFFFFFFFFu) {
            ox = -2;
            oy = -2;
            ex = 12;
            ey = 12;
        } else {
            const struct sis_frame *f = SIS_AS_CONST(struct sis_frame, frame);

            /* THE FOUR WIDENING CASTS ARE WRITTEN OUT, for the reason
             * sis_publish_enemy gives: clang-tidy's
             * bugprone-signed-char-misuse asks for an `unsigned char`
             * cast first, which is the one edit that breaks this. The
             * ROM widens all four with `ext.w` at $17634, $1763A,
             * $17640 and $17646, and a pool shifted left by -20 would
             * shift right by 236 instead. That edit is in the teeth
             * list for test_acid.c and group E fails on it. */
            ox = (int16_t)f->off_x;
            oy = (int16_t)f->off_y;
            ex = (int16_t)f->ext_x;
            ey = (int16_t)f->ext_y;
        }

        /* $17648-$1765E. */
        left = (int16_t)(p->pos_x.w.whole + ox);
        right = (int16_t)(ex + left);
        edge = right;
        top = (int16_t)(p->pos_y.w.whole + oy);
        bottom = (int16_t)(ey + top);

        /* $17660-$17670 and $17672-$17688. */
        if (!((left <= x0 && x0 <= right) || (left <= x1 && x1 <= right))) {
            continue;
        }
        if (!((top <= y0 && y0 <= bottom) || (top <= y1 && y1 <= bottom))) {
            continue;
        }

        /* $1768A-$176B4. */
        edge = 1;
        sis_rspawn(rec, 9);
        sis_sound_request(0x5E);
        rec->cls = p->index;
        p->anim_limit = 0x1C;
        break;
    }

    /* $176C4-$176C8. */
    return (int32_t)(int8_t)edge;
}

/* $1D1EC, tagged for tools/audit.py (FUN_0001d1ec).
 *
 * THE POOL'S WALK ALONG ITS CHAIN. It asks whether the pool has reached
 * the node under its cursor, and if it has, moves the cursor on. Then
 * it steps, which it does either way.
 *
 * THE TILE IS THE POSITION SHIFTED NINETEEN, arithmetically, which is
 * the same reading sis_nearest takes of a marble's. $1D1F8 and $1D202
 * are `asr.l` on the whole long and only the low word of each is
 * compared, against a node byte that $1D208 and $1D214 sign extend.
 *
 * BOTH COORDINATES HAVE TO MATCH. $1D20E leaves on the first mismatch
 * and $1D21C on the second, so a pool sitting on a node's column but
 * not its row does not advance.
 *
 * THE INDEX IS SIGNED AND THE CURSOR CAN GO BACKWARD. $1D226 extends
 * the third byte through word and long before $1D22A scales it by
 * four, so a node holding -2 moves the cursor eight bytes DOWN from
 * the list head rather than up from where it was. The advance is
 * absolute, from path_start, and never relative to the current
 * cursor. */
void sis_acid_walk(struct sis_acid_rec *rec)
{
    const int16_t tx = (int16_t)((int32_t)rec->pos_x.all >> 19);
    const int16_t ty = (int16_t)((int32_t)rec->pos_y.all >> 19);
    const struct sis_acid_node *const at =
        SIS_AS_CONST(struct sis_acid_node, rec->path);

    if (at->x == tx && at->y == ty) {
        rec->path = (sis_ptr)(rec->path_start
                              + (sis_ptr)((int32_t)at->next
                                          * (int32_t)sizeof(*at)));
    }

    sis_acid_move(rec);
}

/* $1D242, tagged for tools/audit.py (FUN_0001d242).
 *
 * ONE STEP TOWARD THE NODE, and the end of the acid chain: it calls
 * nothing. The pool moves on ONE axis at a time, eight units in the
 * sixteenth place, and this picks which.
 *
 * WHICH AXIS GOES FIRST DEPENDS ON WHETHER IT IS ALREADY MOVING. $1D274
 * tests the x velocity: a pool already carrying one settles its ROW
 * first, and a pool at rest settles its COLUMN first. Either way the
 * first axis that differs from the node wins and the other stays zero,
 * so exactly one of the two velocities is ever nonzero.
 *
 * THERE IS NO SEQUENCE FOR MOVING LEFT. Three of the four arms name a
 * direction - $1D2BA the positive row, $1D2C8 the negative row, $1D2D6
 * the positive column - and a NEGATIVE column falls through to the same
 * resting sequence an arrived pool gets. The map's cell names carry
 * this: there is a SIS_ACIDSEQ_XPOS and no XNEG. A pool stepping left
 * animates as though it were still.
 *
 * THE LIMIT IT LEAVES IS WHY $1725A CLAMPS. Every call writes 2, and
 * the scan below drops it to 1 when a live player shares this pool's
 * region and that region is 6. Nothing here can write a third value.
 *
 * THE SCAN TESTS THE REGION TWICE, which is not redundant: $1D32C asks
 * whether the player is in the pool's region, and $1D332 asks whether
 * that region is 6. A pool and a player together in region 5 do not
 * trip it. */
void sis_acid_move(struct sis_acid_rec *rec)
{
    const int16_t tx = (int16_t)((int32_t)rec->pos_x.all >> 19);
    const int16_t ty = (int16_t)((int32_t)rec->pos_y.all >> 19);
    const struct sis_acid_node *const at =
        SIS_AS_CONST(struct sis_acid_node, rec->path);
    const int8_t nx = at->x;
    const int8_t ny = at->y;
    int8_t sx = 0;
    int8_t sy = 0;
    uint8_t i;

    if (rec->vel_x.all != 0u) {
        if (ty > ny) {
            sy = -8;
        } else if (ty < ny) {
            sy = 8;
        } else if (tx > nx) {
            sx = -8;
        } else if (tx < nx) {
            sx = 8;
        }
    } else {
        if (tx > nx) {
            sx = -8;
        } else if (tx < nx) {
            sx = 8;
        } else if (ty > ny) {
            sy = -8;
        } else if (ty < ny) {
            sy = 8;
        }
    }

    if (sy > 0) {
        rec->anim_start = SIS_ACIDSEQ_YPOS_ADDR;
    } else if (sy < 0) {
        rec->anim_start = SIS_ACIDSEQ_YNEG_ADDR;
    } else if (sx > 0) {
        rec->anim_start = SIS_ACIDSEQ_XPOS_ADDR;
    } else {
        rec->anim_start = SIS_ACIDSEQ_REST_ADDR;
    }

    /* The step goes in the high word, and it is NEGATIVE half the time,
     * so the shift is done on the unsigned value: shifting a negative
     * signed left is undefined in C99 where $1D2F2's `asl.l` is simply
     * what the hardware does. Converting first and shifting after gives
     * the same bits the ROM leaves. */
    rec->vel_x.all = (uint32_t)(int32_t)sx << 16u;
    rec->vel_y.all = (uint32_t)(int32_t)sy << 16u;
    rec->anim = rec->anim_start;
    rec->tick = 0u;
    rec->anim_limit = 2u;

    for (i = 0; (uint16_t)i != sis_nslots; i++) {
        if (sis_slots[i].status == 1u
            && sis_slots[i].region == rec->region
            && sis_slots[i].region == 6u) {
            rec->anim_limit = 1u;
            return;
        }
    }
}

/* $1730C, tagged for tools/audit.py (FUN_0001730c).
 *
 * IS ANY LIVE ACID POOL ALREADY ON THIS PATH? $17346 asks before it
 * spawns, handing over the per-level spawn entry it is working from,
 * and takes a nonzero answer as "skip this one".
 *
 * BOTH CONDITIONS ON THE SAME RECORD. A pool answers only when it is
 * live at +$18 AND its path_start matches; a live pool on another
 * path, or a dead record that happens to hold the path, is not a
 * match. $1731C's `tst.b` and $17326's `cmp.l` are both inside the
 * loop body, so splitting the two across two records answers 0.
 *
 * IT STOPS AT THE FIRST MATCH. $1732E branches out of the walk, so
 * later records are not read at all.
 *
 * THE ENTRY'S PATH IS ITS MIDDLE LONG, `def`, which is the same four
 * bytes $17346 later copies into the record's own +$2C and +$30.
 *
 * THE ANSWER IS A SIGN-EXTENDED BYTE: $1733C through $17340 widen
 * D2's byte to a long, so a caller reading D0 as a long sees 0 or 1
 * and never a leftover high half. */
int32_t sis_acidheld(const struct sis_spawn_entry *ent)
{
    const sis_ptr want = (sis_ptr)rd_be32(ent->def);
    uint8_t i;

    for (i = 0; i != (uint8_t)SIS_ACIDREC_COUNT; i++) {
        if (sis_acidrec[i].status != 0u
            && sis_acidrec[i].path_start == want) {
            return 1;
        }
    }

    return 0;
}

/* $172C2, tagged for tools/audit.py (FUN_000172c2).
 *
 * FIND A FREE ACID SLOT for $17346 to spawn into, answering the
 * record's address or -1 when all seven are live.
 *
 * IT ANSWERS THE LAST FREE SLOT, NOT THE FIRST. There is no early
 * exit: $17302 runs the walk to all seven whatever it has found, so
 * a later free record overwrites an earlier one in D3. A port that
 * returned at the first match answers a different record on any
 * level with two free slots, and the spawn lands somewhere else.
 *
 * FREE MEANS status ZERO, which is the opposite sense from
 * sis_acidheld above: $172E2's `bne` SKIPS a record that is live.
 *
 * -1 AND NOT 0 is the empty answer, set once in D3 before the walk.
 *
 * The ROM recomputes the i * $42 index twice, once to test the
 * status and once to form the address, which is what the second
 * `ext.l`/`asl.l` pair at $172E4 is. The two are the same value and
 * nothing between them can change it. */
int32_t sis_acidfree(void)
{
    int32_t found = -1;
    uint8_t i;

    for (i = 0; i != (uint8_t)SIS_ACIDREC_COUNT; i++) {
        if (sis_acidrec[i].status == 0u) {
            found = (int32_t)SIS_OFF(&sis_acidrec[i]);
        }
    }

    return found;
}

/* $1725A, tagged for tools/audit.py (FUN_0001725a).
 *
 * ONE POOL'S ANIMATION TICK. An idle pool leaves before anything moves.
 * A live one bumps its counter and compares it against the limit; while
 * the limit is still ahead the only thing that happens is the packer at
 * the foot, which runs for every live pool either way.
 *
 * REACHING THE LIMIT DOES THREE THINGS IN ORDER, and the middle one is
 * the odd one. The counter clears, a limit ABOVE 2 is rewritten to 1 -
 * the very byte the compare just read - and the cursor advances one
 * long. So a pool whose limit starts at 3 or more ticks slowly exactly
 * once and every frame after that, which looks like a bug and is what
 * $1727A through $17282 do.
 *
 * THE COMPARISONS ARE SIGNED. $17274 is `bgt` and $17280 is `ble`, so a
 * limit with its top bit set orders BELOW 2 rather than above it, and
 * the clamp leaves it alone.
 *
 * THE TERMINATOR IS THE WHOLE LONG. Landing on $FFFFFFFF reloads the
 * cursor from anim_start, folds vel_x into pos_x and vel_y into pos_y,
 * and runs the mover; any other value and none of that happens. */
void sis_acid_step(struct sis_acid_rec *rec)
{
    if (rec->status == 0u) {
        return;
    }

    rec->tick = (uint8_t)(rec->tick + 1u);
    if ((int8_t)rec->anim_limit <= (int8_t)rec->tick) {
        rec->tick = 0u;
        if ((int8_t)rec->anim_limit > 2) {
            rec->anim_limit = 1u;
        }
        rec->anim += (sis_ptr)sizeof(uint32_t);
        if (rd_be32(SIS_AS_CONST(uint8_t, rec->anim)) == 0xFFFFFFFFu) {
            rec->anim = rec->anim_start;
            rec->pos_x.all += rec->vel_x.all;
            rec->pos_y.all += rec->vel_y.all;
            sis_acid_walk(rec);
        }
    }

    sis_project(rec);
}

/* $17230, tagged for tools/audit.py (FUN_00017230).
 *
 * STEP ALL SEVEN POOLS. One call site, in sis_frame_drive, and the
 * routine is the whole of a frame's acid work: it hands each record in
 * turn to $1725A and does nothing else. $1723E's `moveq #0x42,D0` is
 * the stride and $1724E's `cmpi.b #0x7,D2b` the count.
 *
 * NEITHER NUMBER IS WRITTEN HERE. The stride is sizeof and the count is
 * SIS_ACIDREC_COUNT, which recmap.h already ties to the cell's $1CE
 * length; sis_acid_touch above still spells its bound as a literal 7,
 * from before the array had a typed declaration. The two readings are
 * independent - the cell's length came from what sis_extab_t0e seeds at
 * $1F07A, the loop's bound from this compare - so a map edit that
 * disagreed with the ROM would change the number of calls, which is
 * exactly what diff_17230 counts.
 *
 * THE CALLEE IS OURS NOW TOO, so this walk no longer hands anything back
 * to the ROM: sis_acid_step above is a plain C call, and the frontier
 * moved down to that routine's own two callees.
 *
 * 0.99x, 1195 cycles against 1197, measured while the callee was still
 * Atari's. Nearly all of it was the callee's work on both sides, so the
 * figure said the loop around it costs what Atari's did and not that
 * the walk itself got faster. It is not worth re-measuring on its own
 * now: with both routines ours the pair is priced together, and
 * cycles_planted carries the step's figure. */
void sis_acid_step_all(void)
{
    int i;

    for (i = 0; i != SIS_ACIDREC_COUNT; i++) {
        sis_acid_step(&sis_acidrec[i]);
    }
}
