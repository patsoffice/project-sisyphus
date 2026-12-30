/* The type $04 actors: $14966, the chase, and $1493C, the walk over
 * all four of them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "actor.h"
#include "sequence.h"

#include "cpuops.h"
#include "heightfield.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "romdata.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "setup.h"   /* sis_rspawn, which mode 5 hands the marble to */
#include "sight.h"
#include "sndcue.h"  /* sis_sound_request and sis_15884 */

/* $14966, tagged for tools/audit.py (FUN_00014966).
 *
 * ONE ACTOR, ONE FRAME. Three blocks, each with its own gate, and a
 * dead record at +$18 leaves before any of them.
 *
 * THE FIRST BLOCK PACES AN ANIMATION the way $25FC2 paces a player's:
 * +$24 counts the frames a step has had and +$25 is how many it gets.
 * Under the limit only a mode of 2 steps the machine; at or over it the
 * counter clears and the sequence pointer advances by the SIGNED step
 * at +$26 scaled by four. Landing on a terminator, or back on the home
 * pointer, rewinds and always steps the machine; a positive step that
 * rewound also folds the velocity into the position, but only for a
 * mode of 0 or 3.
 *
 * THE SECOND BLOCK IS THE CHASE, for modes 1, 5 and 6, gated on the
 * phase counter at +$27 being inside 6 to $25. It writes the record's
 * ground from a hop table and the live arc, finds a target through
 * sis_extab_t1, and either steers toward it or stops dead.
 *
 * THE MATCH WANTS FIVE THINGS of the target, and failing ANY of them
 * CLEARS the velocity rather than leaving it: live, the same region as
 * the actor, a clear +$36, a ground equal to the arc just measured, and
 * a mode of 0, 1, 5 or 7. The difference between a failed match and a
 * skipped chase is exactly this clear, which is why the gate above
 * leaves the velocity alone.
 *
 * THE SCORE IS OCTAGONAL AND DONE IN WORD OPS: max plus three eighths
 * of the min, on deltas shifted right twelve. $15670 does the same
 * shape in long ops and $15148 in signed ones, so there is no shared
 * helper and this comment is why.
 *
 * THE MAGNITUDES ARE TRUNCATED TO WORDS AND COMPARED UNSIGNED. $14B00
 * keeps the low word of |dx| >> 12, so a delta of $10000000 reads as a
 * magnitude of zero, and $14B14 is `bls`. Both matter: the truncation
 * is what makes the divide below reachable at all.
 *
 * THE DIVIDE CAN OVERFLOW, and the 68010 then leaves its DESTINATION
 * alone, so the caller reads the low word of the dividend where a
 * truncating divide hands back the quotient's. cpuops.h's divs_w is
 * that instruction and was written for this line; J14 of
 * diff_14966.rhai asked the board what happens and got $F80000.
 *
 * A ZERO SCORE DOES NOT ZERO THE VELOCITY. $14B3E clears the quotients
 * and falls into the blend, so each long becomes seed plus ((0 - seed)
 * >> 5). A port that returned early there passes the failed-match
 * vector and plays wrong.
 *
 * THREE BREAKS HERE CANNOT FAIL AND WERE WRITTEN TO CHECK THAT. The
 * two redundant-looking casts, `(int8_t)` on +$26 and on the hop byte,
 * are no-ops: the field is already int8_t and the hop byte is already
 * uint8_t, so widening either "unsigned" changes nothing and the casts
 * document the ROM's ext rather than carrying the signedness. What
 * carries it is the DECLARATION. The third is the chase window: read
 * unsigned it is shut for every value outside 6 to $25 just as it is
 * read signed, because $26 through $FF all fail the upper test.
 *
 * THE MOVE IS PROVISIONAL. The two position longs are saved to
 * sis_save_x and sis_save_y, the velocity is added, the point is
 * republished, and the arc is asked for again: if it changed, both
 * longs go back. So an actor cannot walk off its own height. */
void sis_actor_tick(struct sis_actor_rec *rec)
{
    /* $1496E. */
    if (rec->status == 0) {
        return;
    }

    /* $14976. */
    rec->tick = (uint8_t)(rec->tick + 1);
    if ((int8_t)rec->rate > (int8_t)rec->tick) {
        if (rec->mode == 2) {
            sis_actor_state(rec);
        }
    } else {
        rec->tick = 0;
        rec->anim += (uint32_t)((int32_t)(int8_t)rec->step * 4);

        if (rd_be32(SIS_AT(rec->anim)) == 0xFFFFFFFFu
            || rec->anim_home == rec->anim) {
            rec->anim = rec->anim_home;
            if ((int8_t)rec->step > 0
                && (rec->mode == 0 || rec->mode == 3)) {
                rec->pos_x.all += rec->vel_x.all;
                rec->pos_y.all += rec->vel_y.all;
            }
            sis_actor_state(rec);
        } else if (rec->mode == 2) {
            sis_actor_state(rec);
        }
    }

    /* $14A0A. */
    if (rec->mode == 1 || rec->mode == 5 || rec->mode == 6) {
        if ((int8_t)rec->phase > 5 && (int8_t)rec->phase < 0x26) {
            const struct sis_player_rec *me =
                (const struct sis_player_rec *)(const void *)rec;
            const struct sis_player_rec *t;
            uint32_t arc;
            int8_t hop;

            sis_publish_point(me);
            arc = sis_ground(1);

            hop = (int8_t)*SIS_AT(SIS_ACTHOP_ADDR
                                  + (uint32_t)(int16_t)(int8_t)
                                    (rec->phase - 6));
            rec->ground.all = (uint32_t)(((int32_t)hop << 16)
                                         + (int32_t)arc);

            t = SIS_AS_CONST(struct sis_player_rec,
                             rd_be32(SIS_AT(SIS_EXTAB_T1_ADDR
                                            + (uint32_t)((int32_t)
                                                         rec->target * 4))));

            if (t->status == 1
                && rec->region == t->region
                && t->support_state == 0
                && arc == t->ground.all
                && (t->mode == 0 || t->mode == 1 || t->mode == 5
                    || t->mode == 7)) {
                int32_t dx = (int32_t)t->pos_x.all - (int32_t)rec->pos_x.all;
                int32_t dy = (int32_t)t->pos_y.all - (int32_t)rec->pos_y.all;
                uint16_t mx;
                uint16_t my;
                uint16_t score;
                int16_t qx;
                int16_t qy;
                int32_t tx;
                int32_t ty;

                rec->vel_x.all = (uint32_t)(dx >> 4);
                rec->vel_y.all = (uint32_t)(dy >> 4);

                mx = (uint16_t)((dx < 0 ? -dx : dx) >> 12);
                my = (uint16_t)((dy < 0 ? -dy : dy) >> 12);

                if (mx > my) {
                    score = (uint16_t)(mx + 3u * (uint16_t)(my >> 3));
                } else {
                    score = (uint16_t)(my + 3u * (uint16_t)(mx >> 3));
                }

                if (score == 0) {
                    qx = 0;
                    qy = 0;
                } else {
                    qx = divs_w(dx, (int16_t)score);
                    qy = divs_w(dy, (int16_t)score);
                }

                tx = muls_w(0x800, qx) >> 4;
                ty = muls_w(0x800, qy) >> 4;

                rec->vel_x.all += (uint32_t)
                    ((tx - (int32_t)rec->vel_x.all) >> 5);
                rec->vel_y.all += (uint32_t)
                    ((ty - (int32_t)rec->vel_y.all) >> 5);
            } else {
                rec->vel_x.all = 0;
                rec->vel_y.all = 0;
            }

            sis_save_x = rec->pos_x.all;
            sis_save_y = rec->pos_y.all;
            rec->pos_x.all += rec->vel_x.all;
            rec->pos_y.all += rec->vel_y.all;
            sis_publish_point(me);
            if (arc != sis_ground(1)) {
                rec->pos_x.all = sis_save_x;
                rec->pos_y.all = sis_save_y;
            }
        }

        rec->phase = (uint8_t)(rec->phase + 1);
    }

    sis_actor_sight(rec);
}

/* $1493C, tagged for tools/audit.py (FUN_0001493c).
 *
 * THE DRIVER ABOVE THE TICK, and all of it: four records from $401302
 * on a $60 stride, each handed to $14966 in turn. No gate, no early
 * exit, no answer. The status test every record needs is the tick's
 * own first act, so this walks dead records too and that is the ROM's
 * arrangement rather than an oversight here.
 *
 * The count and the stride are the ROM's literals, `cmpi.b #4` against
 * a byte counter and `moveq #$60`, and they are the map's row for
 * sis_actorrec as well, so the walk is the typed array.
 */
void sis_actor_tick_all(void)
{
    uint8_t i;

    for (i = 0; i < SIS_ACTORREC_COUNT; i++) {
        sis_actor_tick(&sis_actorrec[i]);
    }
}


/* HOW FAR THE CHASE WILL LOOK, in the units its own metric reports.
 * $1535A and $15362 reject an axis over $100 cells BEFORE the metric is
 * computed, $15386 catches the target under $70, and $153B2 gives up on
 * steering at $C0 and above. The three are not one threshold read three
 * ways: between $70 and $BF the actor steers, and at $C0 it marks itself
 * and does not. */
#define SIS_ACTOR_REACH_AXIS 0x100
#define SIS_ACTOR_REACH_CATCH 0x70
#define SIS_ACTOR_REACH_STEER 0xC0

/* THE NEXT STOP, which both arms of the walk compute the same way:
 * $15204 and $1524E are the same five instructions. The index comes from
 * the stop the cursor is ON and the base from the path, so a step is
 * never relative to where the cursor already is. */
static sis_ptr sis_actor_next(const struct sis_actor_rec *rec)
{
    const struct sis_waypoint *at =
        SIS_AS_CONST(struct sis_waypoint, rec->path_at);

    return rec->path + (uint32_t)((int32_t)at->next * 4);
}

/* $14BCE, tagged for tools/audit.py (FUN_00014bce).
 *
 * THE FREE RECORD THE PLACER PLANTS INTO: walk the four actor records and
 * answer one whose status byte is clear, or NULL.
 *
 * IT ANSWERS THE LAST FREE ONE, NOT THE FIRST. $14BE4 overwrites the
 * answer on every clear record it meets rather than breaking out, so a
 * call with all four free returns record 3 and a call with records 1 and
 * 3 free returns record 3. diff_14bce.rhai pins all four cases.
 *
 * THE ROM WALKS A POINTER TABLE and this walks the array. $1F006 holds
 * four longs, $401302 $401362 $4013C2 $401422, which is exactly
 * sis_actorrec at its stride of $60. THAT EQUALITY IS WHAT THE
 * DIFFERENTIAL CHECKS: every vector stages the status bytes THROUGH the
 * ROM's table and reads the answer from our C, so a table that named
 * anything else, or a record base or stride that moved, fails the row
 * rather than passing quietly. Nothing here needs the table itself.
 *
 * THE -1 LIVES IN THE SHIM AND NOT HERE, and that is not a matter of
 * taste. The ROM answers an address in D0 and -1 for none, so the first
 * port of this returned sis_ptr and $14C46 turned it back into a record
 * with SIS_AS. THAT ROUND TRIP IS THE IDENTITY ON THE BOARD AND NOT ON A
 * HOST: sis_actorrec is a real C array in memmap.c rather than a window
 * into the image, so SIS_OFF subtracts two unrelated pointers and SIS_AS
 * of the result addresses something else entirely. Group R placed
 * nothing and read four untouched records. rom3.c puts the ROM's shape
 * back on the way out, which is the one place that owns it. */
struct sis_actor_rec *sis_actor_free(void)
{
    struct sis_actor_rec *found = NULL;
    uint8_t i;

    for (i = 0; i != SIS_ACTORREC_COUNT; i++) {
        if (sis_actorrec[i].status == 0u) {
            found = &sis_actorrec[i];
        }
    }
    return found;
}

/* $14C0C, tagged for tools/audit.py (FUN_00014c0c).
 *
 * IS THIS LIST ENTRY ALREADY OUT? Walk the four actor records and answer
 * 1 at the first that is both live and standing on the entry's own path.
 *
 * BOTH TESTS HAVE TO HOLD ON ONE RECORD. $14C20 skips a dead record
 * before reading its path at all, so a live record on another path and a
 * dead record on this one together answer 0. diff_14c0c.rhai's split
 * vector is that case and nothing else reaches it.
 *
 * IT COMPARES +$4E AND NOT +$4A. The path's base is what identifies the
 * entry; the cursor moves as the actor walks, so a record halfway along
 * would stop matching and the entry would come out twice.
 *
 * IT ANSWERS A FULL LONG. $14C3C sign-extends the byte twice over before
 * the rts, which is what makes the caller's `tst.l` well defined rather
 * than a read of whatever D0's high half held.
 *
 * THIS ONE TAKES THE ARRAY BASE DIRECTLY, where its sibling $14BCE goes
 * through the $1F006 pointer table: $14C14 is `movea.l #$401302,A1`. The
 * two were written against the same four records by different hands. */
int32_t sis_actor_held(const struct sis_actor_spawn *entry)
{
    uint8_t i;

    for (i = 0; i != SIS_ACTORREC_COUNT; i++) {
        if (sis_actorrec[i].status != 0u
            && sis_actorrec[i].path == entry->path) {
            return 1;
        }
    }
    return 0;
}

/* $14C46, tagged for tools/audit.py (FUN_00014c46).
 *
 * THE ACTORS THE COURSE SCROLLS IN AND OUT. Given the band the scroll
 * just left and the one it reached, it walks this level's spawn list
 * placing an actor for every entry the move crossed into, then sweeps
 * the four records removing any whose own band the move crossed out of.
 *
 * THE BAND PAIR IS TWO EDGES. $14C6A spawns when the new band equals
 * EITHER edge and the old one was outside both, so an entry fires on the
 * way past either end rather than on entering a span. The record keeps
 * both edges in +$52 and +$54 and the sweep at $14D8C reads them back:
 * removal needs the edge the record came in on, which the entry is no
 * longer around to supply.
 *
 * THE ALLOCATOR IS ASKED BEFORE THE ENTRY IS TESTED, which is why the
 * order here is not the obvious one. $14C56 calls $14BCE at the top of
 * every iteration and BREAKS OUT of the whole walk on -1.
 *
 * THAT ORDER COSTS CYCLES AND CHANGES NO STATE, and this comment used to
 * claim otherwise ("testing the entry first would place more actors").
 * It would not. Once the table is full nothing is placed whichever way
 * round the two run, and breaking and continuing also agree: the later
 * entries would each ask and each be refused. The only consequence is
 * one call per entry that need not happen. Group R asserted the ordering
 * off $14C0C's stub counter until $14C0C became real C; nothing reads it
 * now, and nothing can.
 *
 * THE LISTS ARE C ARRAYS. tools/romdata.py transcribes the $2257A
 * directory and the six lists behind it, checking every chain address
 * against the region mobrec.h bounded; the chains themselves stay in ROM
 * because +$4E holds one at runtime. romdata.h carries the argument.
 *
 * THREE OF THE SIX LEVELS HAVE NO ENTRIES AT ALL: the transcription
 * counts 0, 3, 2, 0, 0 and 4. Level 0 opening with a terminator is what
 * diff_14c46.rhai's r0 reads. */
void sis_actor_spawn(int32_t from, int32_t to)
{
    const struct sis_actor_spawn *e = sis_actspawn[sis_level];
    unsigned k;

    for (; e->band_lo != -1; e++) {
        struct sis_actor_rec *rec = sis_actor_free();
        const struct sis_waypoint *first;
        uint8_t i;

        if (rec == NULL) {
            break;
        }
        if (sis_actor_held(e) != 0
            || (to != e->band_lo && to != e->band_hi)
            || (from >= e->band_lo && e->band_hi >= from)) {
            continue;
        }

        first = SIS_AS_CONST(struct sis_waypoint, e->path);

        rec->path_at = e->path;
        rec->path = e->path;
        rec->region = e->region;
        rec->band_lo = (int16_t)e->band_lo;
        rec->band_hi = (int16_t)e->band_hi;

        /* $14CA6: the chain's FIRST stop places the record, a whole tile
         * per cell and half a tile into it. */
        rec->pos_x.all = (uint32_t)((int32_t)first->cell_x * 0x80000
                                    + 0x40000);
        rec->pos_y.all = (uint32_t)((int32_t)first->cell_y * 0x80000
                                    + 0x40000);

        /* The bird record's position triple sits where the player
         * record's does, which SIS_MOB_HEAD_AGREES(sis_actor_rec)
         * asserts; birds.c reaches this entry the same way. */
        sis_publish_point((const struct sis_player_rec *)(const void *)rec);
        rec->ground.all = sis_ground(1);

        rec->vel_y.all = 0;
        rec->vel_x.all = 0;
        rec->status = 1u;
        rec->mode = 0u;
        rec->screen.all = 0;
        for (i = 0; i != 5u; i++) {
            rec->sight[i].first = 0;
        }
        rec->anim_home = SIS_OFF(sis_anim_rest);
        rec->anim = SIS_OFF(sis_anim_rest);
        rec->step = 1;
        rec->tick = 0u;
        rec->rate = 2u;

        sis_actor_sight(rec);
        sis_mob_add(4, (int32_t)(int8_t)rec->index);
    }

    /* $14D7A: AND THE RECORDS THE SCROLL HAS LEFT BEHIND. The status
     * test is against ZERO and not against 1, so a record in any live
     * state is a candidate. */
    for (k = 0; k != SIS_ACTORREC_COUNT; k++) {
        struct sis_actor_rec *o = &sis_actorrec[k];

        if (o->status != 0u
            && ((from == o->band_lo && to < o->band_lo)
                || (from == o->band_hi && o->band_hi < to))) {
            o->status = 0u;
            sis_mob_remove(4, (int32_t)(int8_t)o->index);
        }
    }
}

/* $15FE6, tagged for tools/audit.py (FUN_00015fe6).
 *
 * IS PLAYER B AHEAD OF PLAYER A? The answer is 1 when B leads and 0
 * otherwise, which includes every tie and every case where either player
 * is not live.
 *
 * THE ARGUMENT ORDER IS THE ROM'S AND IT IS BACKWARDS FROM THE NAME.
 * $15FEA takes the first argument into A1 and the second into A0, and
 * every comparison below is B against A, so the answer is about the
 * SECOND. $1577C asks it as (slot 1, slot 0), which reads as "is slot 0
 * ahead of slot 1".
 *
 * LIVE MEANS EXACTLY 1. $15FF4 and $15FFC are `cmpi.b #1`, not `tst.b`,
 * so a player mid-respawn at 2 is not a candidate and the answer is 0
 * whichever way it would otherwise have gone.
 *
 * THE REGION DECIDES FIRST AND THE SMALLER ONE LEADS, compared as a
 * SIGNED byte: $16046's `bge` after a `cmp.b` makes $FF read as -1 and
 * beat a 2. The differential pins that both ways round, because an
 * unsigned compare agrees with a signed one on every region the game
 * actually uses.
 *
 * WITHIN ONE REGION IT IS THE CELL SUM, and the smaller leads. Each
 * position long is shifted right 19 as a SIGNED long, truncated to a
 * word, and the two words are added as words at $16022 and $16038 and
 * compared as words at $1603A.
 *
 * THAT WORD WIDTH IS UNOBSERVABLE AND IS WRITTEN AS THE ROM WROTE IT
 * ANYWAY. $7FFFFFFF >> 19 is $FFF and $80000000 >> 19 is -$1000, so a
 * term never leaves 13 bits and a pair never leaves [-8192, 8190]: the
 * truncations and the word add agree with a long add on every input the
 * instruction can be given. A vector for the wrap was written, failed
 * because no position can reach it, and was removed; breaking the port
 * to a long add passes the whole row. The uint16_t spelling is here so
 * the arithmetic is defined rather than because a host could differ.
 *
 * ITS HOME IS THIS FILE BECAUSE $15670 IS ITS LIVE CALLER. The other
 * call site is $15EB6 inside $15E24, which is the same target search for
 * a different creature on a $E2 stride and is not ported; when it lands,
 * this moves with it rather than either file growing a copy. */
int32_t sis_player_ahead(const struct sis_player_rec *a,
                         const struct sis_player_rec *b)
{
    int16_t asum;
    int16_t bsum;

    if (a->status != 1u || b->status != 1u) {
        return 0;
    }
    if ((int8_t)b->region != (int8_t)a->region) {
        return (int8_t)b->region < (int8_t)a->region ? 1 : 0;
    }
    asum = (int16_t)(uint16_t)
        ((uint16_t)(int16_t)((int32_t)a->pos_y.all >> 19)
         + (uint16_t)(int16_t)((int32_t)a->pos_x.all >> 19));
    bsum = (int16_t)(uint16_t)
        ((uint16_t)(int16_t)((int32_t)b->pos_y.all >> 19)
         + (uint16_t)(int16_t)((int32_t)b->pos_x.all >> 19));
    return bsum < asum ? 1 : 0;
}

/* $15670, tagged for tools/audit.py (FUN_00015670).
 *
 * WHICH PLAYER THIS ACTOR CHASES. It walks the live player slots keeping
 * the LAST that passes five tests, drops a candidate another actor has
 * already claimed, writes the survivor's index into +$56, and takes mode
 * 1 if the two are in a band of distance.
 *
 * THE COUNT AND THE COUNTER ARE ONE CELL, which is the fact the whole
 * routine turns on. $15688 reads the BYTE at $400397 into the candidate
 * counter and $1575C compares the loop against the WORD at $400396:
 * $400397 is that word's own low byte, so the two start equal by
 * construction rather than by agreement. The "found nothing" test at
 * $15766 is counter == count, and the counter moves only where a
 * candidate is recorded, so A1 can be null exactly when the routine is
 * about to return. That is what keeps $15790 from reading through zero,
 * and it is a property of the two cells being one, not of a check.
 *
 * THE DEAD BLOCK AT $15794 IS NOT PORTED. It clears D0, recomputes
 * $15FE6's whole comparison into it across sixteen instructions, and
 * $15804 then overwrites D0 with the first position long. Nothing can
 * observe it. Writing it out would be writing out a computation whose
 * result the next instruction discards, which no vector could tell from
 * its absence; saying so here is the only honest treatment.
 *
 * AND "THE LAST CANDIDATE WINS" CANNOT BE READ, which came out of
 * breaking it deliberately and watching both gates pass. The loop
 * overwrites `won` on every unclaimed candidate, so with two of them it
 * ends holding the second; keeping the FIRST instead changes nothing,
 * because two unclaimed candidates is exactly the condition that sends
 * the routine to $15FE6, and the tie-break then overwrites `won`
 * whichever one the walk left there. With one candidate the two readings
 * agree trivially, and the board has two player slots, so there is no
 * third case. The assignment is written as the ROM writes it and no
 * check covers it.
 *
 * THE METRIC IS NOT $14DEC'S, though both are octagonal. This one shifts
 * each delta right TWELVE and scores max + 3 * (min >> 3) in words,
 * where $14DEC shifts right nineteen and scores 16 * max + 6 * min. The
 * constants are not shared and neither is the helper. */
static uint32_t target_absl(uint32_t v)
{
    return ((int32_t)v < 0) ? (uint32_t)(0u - v) : v;
}

/* $15814 and $1582C: the delta between two positions, as the low word of
 * its absolute value shifted right twelve ARITHMETICALLY. The shift is
 * of a value already made positive, so the arithmetic part only shows
 * on $80000000. */
static uint16_t target_cell(uint32_t a, uint32_t b)
{
    return (uint16_t)((int32_t)target_absl(a - b) >> 12);
}

void sis_actor_target(struct sis_actor_rec *rec)
{
    const struct sis_player_rec *won = 0;
    int8_t left = (int8_t)sis_nslots;
    int8_t s = 0;
    uint16_t dx;
    uint16_t dy;
    int32_t dist;

    while ((int16_t)s != (int16_t)sis_nslots) {
        const struct sis_player_rec *p = &sis_slots[s];
        uint32_t ax = target_absl(p->vel_x.all);
        uint32_t ay = target_absl(p->vel_y.all);
        int taken = 0;
        unsigned k;

        /* $156B6 through $156FC, in the ROM's order, because each test
         * reads a field the one before it has not proven anything about.
         * The velocity sum is a SIGNED long compare, so a pair whose
         * absolute values overflow into the sign fails it. */
        if (p->status != 1u
            || rec->region != p->region
            || (int32_t)(ay + ax) <= 0xC000
            || p->support_state == 2u
            || (p->mode != 0u && p->mode != 1u && p->mode != 5u)) {
            s = (int8_t)(s + 1);
            continue;
        }

        /* $1570A: AND NOT ONE ANOTHER'S. The actor skips ITSELF by
         * address, not by index, and a claim counts only from a live
         * actor in mode 1 whose own target is this player's index. */
        for (k = 0; k != SIS_ACTORREC_COUNT; k++) {
            const struct sis_actor_rec *o = &sis_actorrec[k];

            if (o != rec && o->status == 1u && o->mode == 1u
                && o->target == (int16_t)(int8_t)p->index) {
                taken = 1;
            }
        }

        if (!taken) {
            left = (int8_t)(left - 1);
            won = p;
        }
        s = (int8_t)(s + 1);
    }

    if ((int16_t)left == (int16_t)sis_nslots) {
        return;
    }

    /* $1576C: TWO PLAYERS AND NEITHER CLAIMED is the one case where the
     * walk's "last candidate wins" is overruled, and $15FE6 orders the
     * pair instead. An answer of 1 means slot 0 is ahead, and the actor
     * then takes slot 1. */
    if (sis_nslots == 2u && left == 0) {
        won = (sis_player_ahead(&sis_slots[1], &sis_slots[0]) == 0)
                  ? &sis_slots[0]
                  : &sis_slots[1];
    }

    dx = target_cell(won->pos_x.all, rec->pos_x.all);
    dy = target_cell(won->pos_y.all, rec->pos_y.all);
    if (dx > dy) {
        dist = (int32_t)(uint32_t)dx + (int16_t)(dy >> 3) * 3;
    } else {
        dist = (int32_t)(uint32_t)dy + (int16_t)(dx >> 3) * 3;
    }

    /* $1585A WRITES THE TARGET BEFORE THE BAND IS TESTED, so an actor
     * too close or too far still records who it would have chased. */
    rec->target = (int16_t)(int8_t)won->index;

    if (dist > 0x180 && dist < 0x280) {
        rec->mode = 1u;
        sis_actor_sequence(rec);
    }
}

/* $25E7C, tagged for tools/audit.py (FUN_00025e7c).
 *
 * DRAG ON A VELOCITY PAIR, BY SPEED. It folds +$00 and +$04 into one
 * octagonal magnitude, reads a per-speed amount off the curve at
 * $1EEF8, and rescales both axes by the fraction left after that amount
 * is taken off. The mode decides how much: once, four times, five times
 * down one axis and once down the other, or a quarter added.
 *
 * IT LIVES HERE BECAUSE $15148 IS THE CALLER THIS PORT HAS. The other
 * is $121B8, which is Atari's and reaches it with a record its own
 * caller chose; both agree on the two longs this reads, which is all it
 * touches. romcall.h had already settled on the actor record for the
 * shim and nothing here argues with that, but the routine is a velocity
 * helper rather than an actor's, and a better home may turn up when
 * $121B8's chain is ported.
 *
 * EVERY WIDTH IN IT IS DELIBERATE, and this is the routine where that
 * sentence earns its place:
 *
 *   - the two absolute values are LONG negations, so $80000000 stays
 *     itself, and the magnitude is a long throughout.
 *   - the smaller axis is shifted right three and then TRUNCATED TO A
 *     WORD before the multiply by three, because $25EA6 is a `move.w`
 *     into the register `mulu.w` then reads. A long multiply here would
 *     disagree on any velocity over $80000.
 *   - the interpolation's difference is a WORD subtract and `muls.w`
 *     reads it signed, and the product is shifted right three
 *     ARITHMETICALLY. THE WORD PART OF THAT IS NOT OBSERVABLE: every
 *     entry of Atari's curve is between $200 and $5000, so no pair of
 *     adjacent entries can make a difference that wraps sixteen bits,
 *     and writing it as a long subtract passes both gates. It is
 *     written as the ROM writes it because a curve that did wrap would
 *     need it, not because a check catches it.
 *   - the divide is `divu.w`, and the 68010 leaves the destination
 *     ALONE on overflow rather than answering. So a quotient over
 *     $FFFF means the factor is the low word of the DIVIDEND, which is
 *     the one piece of this a C `/` gets wrong on its own.
 *   - the final scale reads the velocity's low word after an arithmetic
 *     shift of eight, multiplies it signed by the word factor, and
 *     shifts the long product right six.
 *
 * THE MAGNITUDE IS FLOORED AT $100 before the modes, which is also what
 * keeps the divisor from being zero: `(mag >> 8)` is at least 1. It can
 * still be zero as a WORD if the magnitude reaches $1000000, where the
 * 68010 would take a divide-by-zero trap; the velocities this game
 * produces are 16.16 and stay far below that, and no guard is written
 * here because a guard would answer where the board traps. */
/* $25F88 AND $25F9C, both `divu.w`, which cpuops.h already spells. The
 * shift by six is the ROM's own and goes in the dividend.
 *
 * IT COST 1.57x TO WRITE THIS WITH A C DIVIDE. GCC cannot narrow a
 * 32-over-32 `/` to the instruction, so it called __udivsi3 twice a
 * call; divu_w brought the routine to 0.95x. cpuops.h has the argument
 * at length, and this is the second caller to need it. */
static uint16_t drag_div(uint32_t num, uint32_t mag)
{
    return divu_w(num << 6, (uint16_t)(mag >> 8));
}

void sis_actor_drag(struct sis_actor_rec *rec, int32_t mode)
{
    uint32_t ax = absl_l(rec->vel_x.all);
    uint32_t ay = absl_l(rec->vel_y.all);
    uint32_t mag;
    int32_t amount;
    uint32_t forx;
    uint32_t fory;
    uint16_t fx;
    uint16_t fy;
    uint16_t band;
    uint16_t frac;
    int16_t here;
    int16_t there;

    /* $25E9E: `bls`, so equal axes take the second arm. Both answer the
     * same there, the two expressions differing only in which axis is
     * shifted, so no vector can hold them apart. */
    if (ax > ay) {
        mag = ax + (uint32_t)((uint16_t)(ay >> 3) * 3u);
    } else {
        mag = ay + (uint32_t)((uint16_t)(ax >> 3) * 3u);
    }

    band = (uint16_t)((mag >> 15) & 0x0Fu);
    frac = (uint16_t)((mag >> 12) & 7u);
    here = (int16_t)sis_drag[band];
    there = (int16_t)sis_drag[band + 1u];
    amount = (int32_t)here
             + (((int32_t)(int16_t)(there - here) * (int32_t)(int16_t)frac)
                >> 3);

    /* $25F08: and the floor goes on BEFORE the modes read it. */
    if (mag < 0x100u) {
        mag = 0x100u;
    }

    if (mode == 2) {
        uint32_t four = (uint32_t)amount << 2;

        forx = (four >= mag) ? 0u : mag - four;
        fory = forx;
    } else if (mode == 3) {
        uint32_t one = (uint32_t)amount;
        uint32_t five = one + (one << 2);

        /* $25F42 FILLS THE Y FACTOR FIRST and $25F56 the x, which is the
         * one mode where the two differ: y loses the amount once and x
         * loses it five times. */
        fory = (one >= mag) ? 0u : mag - one;
        forx = (five >= mag) ? 0u : mag - five;
    } else if (mode == 4) {
        /* $25F68: an ARITHMETIC shift, and no floor at zero: this mode
         * adds rather than subtracts. */
        forx = (uint32_t)((int32_t)mag + (amount >> 2));
        fory = forx;
    } else {
        uint32_t one = (uint32_t)amount;

        forx = (one >= mag) ? 0u : mag - one;
        fory = forx;
    }

    fx = drag_div(forx, mag);
    fy = (mode == 3) ? drag_div(fory, mag) : fx;

    rec->vel_x.all = (uint32_t)(
        ((int32_t)(int16_t)((int32_t)rec->vel_x.all >> 8) * (int32_t)(int16_t)fx)
        >> 6);
    rec->vel_y.all = (uint32_t)(
        ((int32_t)(int16_t)((int32_t)rec->vel_y.all >> 8) * (int32_t)(int16_t)fy)
        >> 6);
}

/* $14DEC, tagged for tools/audit.py (FUN_00014dec).
 *
 * THE NEAREST STOP ON THE PATH. It walks the chain at +$4E, measures
 * every stop against the cell the actor is standing in, and points +$4A
 * at the closest. $15148's mode 5 and 6 arm is the only caller, and it
 * calls this after putting the actor back in the middle of its cell, so
 * the search runs on a cell and not on a position.
 *
 * THE METRIC IS THE OCTAGONAL ONE $1973C USES, the larger axis at full
 * weight and the smaller at three eighths: `max * 16 + min * 6`, which
 * is a straight line to within about six percent and costs two shifts.
 * The ROM reaches the 6 as `(n << 4) >> 3` times 3, all in WORD ops, so
 * the arithmetic here is 16 bit and wraps where the ROM wraps.
 *
 * THE CELL IS THE POSITION SHIFTED RIGHT NINETEEN: three to drop the
 * 16.16 fraction's low byte and sixteen for the fraction itself, which
 * leaves eight-pixel tiles. ARITHMETIC, on the long, so an actor in a
 * negative cell shifts to a negative cell and not to a huge one.
 *
 * AND NOW THE PART WORTH THE REST OF THIS COMMENT. $14E88 ends with
 * `move.l D6,(0x4a,A0)` and NOTHING IN THE ROUTINE EVER SETS D6 except
 * $14E82, inside the arm that found a closer stop. Its `movem` saves D6
 * and its one caller does not set it either, so when no stop wins, +$4A
 * receives whatever register the frame happened to be carrying.
 *
 * THIS PORT LEAVES +$4A ALONE INSTEAD, and that is a divergence rather
 * than a transcription. It is confined to an arm Atari's data cannot
 * reach, and the argument is in two halves:
 *
 *   - A STOP THAT LOSES TO $400 WOULD HAVE TO BE 64 TILES AWAY, the
 *     threshold being 1024 and the larger axis weighing 16. The grid is
 *     16 by 16, so every stop on every chain beats it and the first one
 *     examined always wins.
 *   - WHICH LEAVES THE EMPTY CHAIN, a base whose first stop is already
 *     the $FF $FF terminator. mobrec.h's note on sis_waypoint records
 *     where the chains live and how they end: the six per-level lists
 *     at $2257A name bases inside $2260A through $22705, and every base
 *     they name is a real stop.
 *
 * AND THE WALK IS LONGER THAN A CHAIN IS, which came out of measuring
 * the cycle row and is the sharper half of that argument. THE SEARCH IS
 * BOUNDED BY AN $FF BYTE AND THE `next` CHAIN IS NOT: Atari
 * concatenated the stops in ROM with no terminator between chains, so a
 * walk from $22642, the base mobrec.h read off the board, runs 45 stops
 * to the first $FF $FF at $226F6 and scores every one of them. It can
 * answer with a stop belonging to another chain entirely. Whatever that
 * is worth as design, it means a base inside the region has 45 chances
 * to beat the threshold rather than six.
 *
 * So no call can tell the two apart, and diff_14dec.rhai cannot carry a
 * vector for it: planting an empty chain on both machines would compare
 * our nothing against Atari's leftover register and fail on a
 * difference that is not a port bug. test_actor.c asserts the choice
 * directly instead, as OURS. */

/* THE WORD ABSOLUTE VALUE $14DEC SPELLS OUT TWICE, at $14E30 and
 * $14E4E. The ROM zero-extends the word into a long and negates the
 * LONG, which for every value but $8000 is a 16-bit negation and for
 * $8000 leaves it alone, exactly as this does. A local rather than
 * $1976E's sis_absw: that is a routine of its own with its own callers,
 * and this is four instructions Atari wrote inline. */
static uint16_t stop_absw(int16_t v)
{
    return v < 0 ? (uint16_t)(0u - (uint32_t)(uint16_t)v) : (uint16_t)v;
}

void sis_actor_nearstop(struct sis_actor_rec *rec)
{
    const struct sis_waypoint *at =
        SIS_AS_CONST(struct sis_waypoint, rec->path);
    uint32_t best = 0x400u;
    sis_ptr won = 0;
    int found = 0;
    int16_t cx = (int16_t)((int32_t)rec->pos_x.all >> 19);
    int16_t cy = (int16_t)((int32_t)rec->pos_y.all >> 19);

    /* $14E12 and $14E1A: EITHER byte being -1 ends the chain. */
    while (at->cell_x != -1 && at->cell_y != -1) {
        uint16_t ax = (uint16_t)(stop_absw((int16_t)(cx - at->cell_x)) << 4);
        uint16_t ay = (uint16_t)(stop_absw((int16_t)(cy - at->cell_y)) << 4);
        uint16_t dist;

        /* $14E5E is `bls`, so the axes being EQUAL takes the second arm.
         * Both arms answer the same there, which is why this is not a
         * witness any vector can hold. */
        if (ax > ay) {
            dist = (uint16_t)((uint16_t)((uint16_t)(ay >> 3) * 3u) + ax);
        } else {
            dist = (uint16_t)((uint16_t)((uint16_t)(ax >> 3) * 3u) + ay);
        }

        /* $14E7C is `bcc`, an UNSIGNED compare, and it keeps the FIRST
         * of equals: a stop has to be strictly closer to take the lead. */
        if (dist < best) {
            best = dist;
            won = (sis_ptr)SIS_OFF(at);
            found = 1;
        }
        at++;
    }

    if (found) {
        rec->path_at = won;
    }
}

/* $15148, tagged for tools/audit.py (FUN_00015148).
 *
 * THE ACTOR'S STATE MACHINE: seven modes, a jump table, and a different
 * routine under each. $14966 reaches it from three places and none of
 * them is visible from here, every one being a bare `jsr` with the
 * record pushed.
 *
 * THE RANGE CHECK IS THE DEFAULT ARM. $15160 and $1516C bound the mode
 * at 0 and 6 before the `jmp`, so a record carrying anything else
 * returns having done nothing at all - not even the $15460 that every
 * one of the seven arms ends with. Mode 7, which mode 1's catch arm
 * writes into its TARGET, is outside the table.
 *
 * A CELL IS EIGHT PIXELS. $1519C shifts the position long right by 19,
 * which is the sixteen bits of fraction and three more.
 *
 * MODES 0 AND 3, THE WALK: compare the actor's cell against the stop it
 * is heading for and against the path's first stop, and step the cursor
 * when either matches. Reaching the FIRST stop also rewinds the
 * sequence, which is the only arm that touches the animation.
 *
 * MODE 1, THE CHASE, ends at mode 6 whatever it decides, because the
 * steering path falls through into $153DA's store rather than jumping
 * past it. The one way out is the catch at $1538A, which puts the TARGET
 * into mode 7 and this record into mode 5.
 *
 * MODES 5 AND 6 SNAP TO THE CELL CENTER and go to mode 3. The snap is
 * `and $FFF80000` then `add $40000`: clear everything below the cell and
 * add half of one, so an actor that was anywhere in the cell ends at its
 * middle. Only mode 5 collects the marble. */
void sis_actor_state(struct sis_actor_rec *rec)
{
    const struct sis_player_rec *me =
        (const struct sis_player_rec *)(const void *)rec;
    struct sis_player_rec *target;
    const struct sis_waypoint *at;
    int16_t cx;
    int16_t cy;

    switch (rec->mode) {
    case 0:
    case 3:
        cx = (int16_t)((int32_t)rec->pos_x.all >> 19);
        cy = (int16_t)((int32_t)rec->pos_y.all >> 19);
        at = SIS_AS_CONST(struct sis_waypoint, rec->path);

        if ((int16_t)at->cell_x == cx && (int16_t)at->cell_y == cy
            && rec->anim_home != SIS_OFF(sis_anim_rest)) {
            /* $151D2: THE REWIND. A mode 3 becomes a mode 0 here and in
             * the arm below, so the two differ only in what they do
             * about the sequence. */
            if (rec->mode == 3) {
                rec->mode = 0;
            }

            rec->anim_home = SIS_OFF(sis_anim_rest);
            rec->vel_y.all = 0;
            rec->vel_x.all = 0;
            rec->step = 1;
            rec->anim = rec->anim_home;
            rec->tick = 0;
            rec->rate = 2;
            rec->path_at = sis_actor_next(rec);
        } else {
            at = SIS_AS_CONST(struct sis_waypoint, rec->path_at);

            if ((int16_t)at->cell_x == cx && (int16_t)at->cell_y == cy) {
                if (rec->mode == 3) {
                    rec->mode = 0;
                }
                rec->path_at = sis_actor_next(rec);
            }
            sis_actor_sequence(rec);
        }

        /* $15266: and the walk's tail runs only for a mode 0, which
         * either arm above may have just produced. */
        if (rec->mode == 0) {
            sis_actor_target(rec);
        }
        break;

    case 1:
        target = SIS_AS(struct sis_player_rec,
                        rd_be32(SIS_AT(SIS_EXTAB_T1_ADDR
                                       + (uint32_t)((int32_t)rec->target
                                                    * 4))));
        {
            int32_t dx = (int32_t)target->pos_x.all - (int32_t)rec->pos_x.all;
            int32_t dy = (int32_t)target->pos_y.all - (int32_t)rec->pos_y.all;
            uint16_t ax = (uint16_t)((dx < 0 ? -dx : dx) >> 12);
            uint16_t ay = (uint16_t)((dy < 0 ? -dy : dy) >> 12);
            uint16_t reach;

            if (ax > SIS_ACTOR_REACH_AXIS || ay > SIS_ACTOR_REACH_AXIS) {
                rec->mode = 6;
                sis_actor_sequence(rec);
                break;
            }

            /* THE SAME OCTAGONAL METRIC THE CREATURES USE. The ROM
             * spells this one signed, `asr.w` and `muls.w` against
             * $1979C's `lsr.w` and `mulu.w`, and both axes being
             * absolute values the two agree on every input, so the port
             * is unsigned like the chase's. */
            reach = ax > ay
                ? (uint16_t)((uint16_t)((uint16_t)(ay >> 3) * 3u) + ax)
                : (uint16_t)((uint16_t)((uint16_t)(ax >> 3) * 3u) + ay);

            if (reach < SIS_ACTOR_REACH_CATCH) {
                /* $1538A: THE CATCH. The marble is moved onto the
                 * actor rather than the other way round. */
                target->pos_x.all = rec->pos_x.all;
                target->pos_y.all = rec->pos_y.all;
                target->mode = 7;
                rec->mode = 5;
                sis_sound_request(0x33);
            } else {
                if (reach < SIS_ACTOR_REACH_STEER) {
                    int16_t qx = divs_w(dx, (int16_t)reach);
                    int16_t qy = divs_w(dy, (int16_t)reach);

                    /* THE VELOCITY GOES ON THE TARGET, not on the
                     * actor: $153CE and $153D6 write through A0. The
                     * actor is dragging the marble toward itself. */
                    target->vel_x.all = (uint32_t)(muls_w(0x400, qx) >> 4);
                    target->vel_y.all = (uint32_t)(muls_w(0x400, qy) >> 4);
                }

                /* AND MODE 6 EITHER WAY. $153B6 jumps straight here and
                 * the steering above falls into it. */
                rec->mode = 6;
            }

            sis_actor_sequence(rec);
        }
        break;

    case 2:
        sis_actor_drag(rec, 2);
        if (rec->vel_x.all == 0 && rec->vel_y.all == 0) {
            rec->mode = 4;
        } else {
            uint32_t px = rec->pos_x.all;
            uint32_t py = rec->pos_y.all;
            uint32_t arc = rec->ground.all;

            rec->pos_x.all += rec->vel_x.all;
            rec->pos_y.all += rec->vel_y.all;
            sis_publish_point(me);
            rec->ground.all = sis_ground(1);

            /* $152D4: A STEP THAT CHANGES THE GROUND IS UNDONE, and
             * which way it changed picks the mode: lower is mode 4 and
             * higher is mode 1. The comparison is of the WHOLE long,
             * which carries the hop arc above the height. */
            if (arc != rec->ground.all) {
                rec->mode = (uint8_t)((int32_t)rec->ground.all
                                      < (int32_t)arc ? 4 : 1);
                rec->pos_x.all = px;
                rec->pos_y.all = py;
                rec->ground.all = arc;
            }
        }
        sis_actor_sequence(rec);
        break;

    case 4:
        rec->mode = 1;
        sis_actor_sequence(rec);
        break;

    case 5:
    case 6:
        rec->pos_x.all = (rec->pos_x.all & 0xFFF80000u) + 0x40000u;
        rec->pos_y.all = (rec->pos_y.all & 0xFFF80000u) + 0x40000u;

        if (rec->mode == 5) {
            target = SIS_AS(struct sis_player_rec,
                            rd_be32(SIS_AT(SIS_EXTAB_T1_ADDR
                                           + (uint32_t)((int32_t)rec->target
                                                        * 4))));
            sis_15884();
            target->countdown = 0x65;
            sis_rspawn(target, 4);
        }

        rec->mode = 3;
        sis_actor_nearstop(rec);
        sis_actor_sequence(rec);
        break;

    default:
        /* $15166 and $15172: outside 0 to 6, nothing happens. */
        break;
    }
}

/* Does either end of the marble's span fall inside the record's? The ROM
 * asks it that way round three times over, and the asymmetry matters: a
 * record's span is 17 units wide against the marble's 7, so a marble
 * entirely inside a record counts and a record entirely inside a marble
 * would not. $14F54, $14F76 and $14F90 are the three. */
static int span_hit(int16_t m_lo, int16_t m_hi, int16_t r_lo, int16_t r_hi)
{
    return (r_lo <= m_lo && m_lo <= r_hi) || (r_lo <= m_hi && m_hi <= r_hi);
}

/* $14E92, tagged for tools/audit.py (FUN_00014e92).
 *
 * HAS AN ACTOR CAUGHT THE MARBLE? Four records at sis_actorrec, each
 * boxed against the marble's published position, and the first overlap
 * ends the scan. A catch knocks the actor into mode 2 carrying the
 * marble's velocity, sends the marble back to sis_save_x and sis_save_y
 * with no velocity at all, and plants a death animation.
 *
 * THE LEVEL GATE RETURNS 5 AND THAT IS NOT A MISTAKE OF THIS PORT.
 * $14EB4 branches past the whole body on a level that is not 1, 2 or 5,
 * and the branch leaves D0 holding the 5 that $14EB0 loaded for the
 * comparison. D0 is not in the movem list, so the 5 is the answer, and
 * the caller at $123C6 acts on any nonzero. Reproduced, not corrected.
 *
 * THE BOX COMES FROM THE CURRENT ANIMATION FRAME, through the pointer
 * to a pointer at the record's +$58: four signed bytes, an offset pair
 * added to the position and an extent pair added to that. A record whose
 * frame pointer reads -1 is boxed at -4 for 8 instead, which is the one
 * place this routine makes a box up rather than reading one.
 *
 * THE MISS ANSWER IS THE LAST LIVE RECORD'S GROUND BYTE, which is what
 * D2 is left holding: $14F4C loads the ground word for the box test and
 * $150C2 sign-extends its low byte as the answer. A scan where no record
 * is live writes D2 at all, and the ROM then answers with whatever the
 * CALLER left there. That is not expressible and the zero below stands
 * in for it; every call in the oracle's window has a live record. */
int32_t sis_caught(struct sis_player_rec *marble)
{
    const int16_t level = (int16_t)sis_level;
    struct sis_actor_rec *rec = &sis_actorrec[0];
    const int16_t mx_lo = (int16_t)(sis_pub_x - 3);
    const int16_t mx_hi = (int16_t)(mx_lo + 6);
    const int16_t my_lo = (int16_t)(sis_pub_y - 3);
    const int16_t my_hi = (int16_t)(my_lo + 6);
    const int16_t mz_lo = sis_norm;
    const int16_t mz_hi = (int16_t)(mz_lo + 0xE);
    int16_t answer = 0;
    int8_t i;

    if (level != 1 && level != 2 && level != 5) {
        return 5;
    }

    for (i = 0; i != 4; i++, rec++) {
        int16_t off_x;
        int16_t off_y;
        int16_t ext_x;
        int16_t ext_y;
        int16_t x_lo;
        int16_t y_lo;
        int16_t z_lo;
        int aimed;

        if (rec->status == 0u) {
            continue;
        }

        {
            const uint32_t frame = rd_be32(SIS_AT(rec->anim));

            if (frame == 0xFFFFFFFFu) {
                off_x = -4;
                off_y = -4;
                ext_x = 8;
                ext_y = 8;
            } else {
                const struct sis_frame *f = SIS_AS_CONST(struct sis_frame,
                                                         frame);

                /* WRITTEN OUT, as sis_acid_pools and sis_publish_enemy
                 * write them and for the same reason: clang-tidy's
                 * bugprone-signed-char-misuse asks for an `unsigned
                 * char` cast first, and that is the one edit that
                 * breaks this. The ROM widens all four with `ext.w`,
                 * at $14F12, $14F18, $14F1E and $14F24, so a box
                 * hanging left of its anchor would hang 252 units
                 * right instead. The teeth test's "the frame bytes
                 * are read unsigned" mutation is that edit. */
                off_x = (int16_t)f->off_x;
                off_y = (int16_t)f->off_y;
                ext_x = (int16_t)f->ext_x;
                ext_y = (int16_t)f->ext_y;
            }
        }

        x_lo = (int16_t)(rec->pos_x.w.whole + off_x);
        y_lo = (int16_t)(rec->pos_y.w.whole + off_y);
        z_lo = rec->ground.w.whole;
        answer = (int16_t)(int8_t)z_lo;

        /* THE Z TEST COMES FIRST AND IS THE CHEAP ONE: the record's own
         * extent is a constant $10 there, where x and y take theirs from
         * the frame. */
        if (!span_hit(mz_lo, mz_hi, z_lo, (int16_t)(z_lo + 0x10))
            || !span_hit(mx_lo, mx_hi, x_lo, (int16_t)(x_lo + ext_x))
            || !span_hit(my_lo, my_hi, y_lo, (int16_t)(y_lo + ext_y))) {
            continue;
        }

        answer = 1;

        /* $14FAE: a record that was idle starts its knocked sequence and
         * takes a copy of the velocity that hit it, in both the live
         * field and the backup mobrec.h describes. */
        if (rec->mode == 0u || rec->mode == 3u) {
            rec->mode = 2;
            sis_actor_sequence(rec);
            rec->vel_x.all = marble->vel_x.all;
            rec->catch_vel_x.all = marble->vel_x.all;
            rec->vel_y.all = marble->vel_y.all;
            rec->catch_vel_y.all = marble->vel_y.all;
        }

        /* $14FE2 to $1501C, which is four compares and two exits for one
         * question: a record already AIMED at this marble and in mode 1
         * or 6 does not take it. Every other overlap does.
         *
         * AND $14FEC's MODE 5 CANNOT CHANGE THE ANSWER. Follow both
         * ways through: a mode 5 record whose target matches falls to
         * $1500C, which exits on mode 1 and mode 6 only, so it takes
         * the marble; one whose target differs is sent straight to the
         * kill. Deleting the compare sends every mode 5 record to
         * $1500C, where it takes the marble just the same. The branch
         * is kept because the ROM has it, and the teeth test for this
         * routine records it as the one mutation that is EQUIVALENT
         * rather than uncaught: no vector can tell the two apart,
         * because no behavior differs. */
        aimed = 1;
        if (rec->mode == 1u || rec->mode == 5u || rec->mode == 6u) {
            aimed = ((int16_t)(int8_t)marble->index == rec->target);
        }
        if (aimed && (rec->mode == 1u || rec->mode == 6u)) {
            break;
        }

        if (marble->mode != 5u && rec->mode != 5u) {
            rec->target = (int16_t)(int8_t)marble->index;
        }

        marble->pos_x.all = sis_save_x;
        marble->pos_y.all = sis_save_y;
        marble->vel_y.all = 0;
        marble->vel_x.all = 0;

        if (marble->mode == 1u) {
            marble->anim_tick = 0;
            marble->anim_rate = 2;
            marble->script_5A = SIS_ANIM_LONG_ADDR;
        } else if (marble->mode != 5u) {
            sis_sound_request(0x39);
            marble->anim_tick = 0;
            marble->anim_rate = 2;
            marble->script_5A = SIS_ANIM_CAUGHT_ADDR;
        }

        if (marble->mode != 5u && marble->mode != 7u) {
            marble->mode = 5;
            marble->drag = 0x32;
        }

        break;
    }

    return (int32_t)answer;
}
