/* bump.c - $1BC88, marble against marble.
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stddef.h>
#include <stdint.h>

#include "bump.h"

#include "membus.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "romdata.h"
#include "marble.h"
#include "setup.h"
#include "sndcue.h"
#include "speed.h"   /* sis_retarget, $160D4, what a stun hands off to */

/* THE CAST THIS FILE MAKES, AND WHAT MAKES IT SAFE. $24AC6 names four
 * records of TWO different types: sis_slots[0] and [1] are player
 * records and sis_marbrec[0] and [1] are marble records. $1BC88 walks
 * all four through one address register and reads the same offsets on
 * each, so the port walks them through one pointer too.
 *
 * NOT A SHARED PREFIX TYPE. sis_rec_head was exactly that and
 * tools/memmap.py's NO_ROW note says why it is not coming back: it was
 * a C shape invented so five kinds could share a signature, not
 * anything Atari wrote. What stands in for it is the pair of asserts
 * below on every field this routine touches, which fail the build if
 * either type moves one.
 *
 * NAME THE EDIT THAT MAKES THEM FAIL: add a byte anywhere in the first
 * $59 bytes of either struct, or reorder a field. The two types diverge
 * after +$58, which is why +$6C is reached through a cast to the marble
 * type instead and is guarded on the record not being a player. */
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, vel_x)
              == offsetof(struct sis_marble_rec, vel_x));
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, vel_y)
              == offsetof(struct sis_marble_rec, vel_y));
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, pos_x)
              == offsetof(struct sis_marble_rec, pos_x));
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, pos_y)
              == offsetof(struct sis_marble_rec, pos_y));
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, ground)
              == offsetof(struct sis_marble_rec, ground));
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, status)
              == offsetof(struct sis_marble_rec, status));
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, mode)
              == offsetof(struct sis_marble_rec, mode));
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, support_state)
              == offsetof(struct sis_marble_rec, support_state));
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, drag)
              == offsetof(struct sis_marble_rec, drag));
SIS_LAYOUT_ASSERT(offsetof(struct sis_player_rec, cls)
              == offsetof(struct sis_marble_rec, cls));

/* AND THE TWO ARRAYS ARE WHERE THE ROM'S DIRECTORY SAYS. tools/romdata.py
 * checks the four longs at $24AC6 against these same addresses from the
 * other side, so this pair and that check are two independent readings
 * of one fact. */
SIS_CT_ASSERT(SIS_SLOTS_COUNT == 2);
SIS_CT_ASSERT(SIS_MARBREC_COUNT == 2);

/* AND THE SLOT STRIDE IS $E2, which this routine states twice. $1BDE0
 * and $1BDFC reach the second slot as `lea $E2(A1)` from the first
 * rather than from the directory, so the two records must be adjacent
 * and that far apart for the is-a-player test to answer at all. */
SIS_LAYOUT_ASSERT(sizeof(struct sis_player_rec) == 0xE2);

/* HOW CLOSE COUNTS, on each axis and then overall. $1BD0A through
 * $1BD54 bound the two tile differences to -7..7 and the ground
 * difference to -14..14, each as an inclusive signed word compare, and
 * $1BDA0 then wants the blended distance under $70. */
#define SIS_BUMP_SPAN 7
#define SIS_BUMP_SPAN_GND 14
#define SIS_BUMP_NEAR 0x70u

/* THE FOUR RECORDS, and how many of them a level tests. $1BCA0 counts
 * four on levels 1, 3 and 5 and two everywhere else, so the two marble
 * records only take part on the odd levels. */
#define SIS_BUMP_PAIRS_ODD 4
#define SIS_BUMP_PAIRS 2

/* WHAT A BUMPED NON-PLAYER TAKES. $1BF52 plants $96 in +$6C when it
 * holds -1, $1BF5C sets the mode and $1BF66 adds to the drag.
 *
 * THE MODE IS OVERWRITTEN BEFORE ANYTHING CAN READ IT. $160D4, called
 * on the next line, stores $23 in the same byte, so $24 is live for the
 * length of one call and no vector can see it: MEASURED, a port that
 * writes $25 here passes all 25. It is written because the ROM writes
 * it, and a reader of this code should know the value that survives is
 * $160D4's and not this one. */
#define SIS_BUMP_STUN 0x96
#define SIS_BUMP_MODE 0x24u
#define SIS_BUMP_DRAG 0x14u

/* THE TWO CUES: $32 when at least one of the pair is not a player, $37
 * when both are. */
#define SIS_BUMP_CUE_MIXED 0x32
#define SIS_BUMP_CUE_PLAYERS 0x37

/* THE BLENDED DISTANCE $1BD5C BUILDS, and $15D10 builds the same way:
 * sixteen times the larger axis plus three eighths of the smaller. The
 * ROM spells the eighths as `(v & $FFF) * 6` against a value already
 * multiplied by sixteen, which is the same number by a different route
 * and is kept because it is the instruction.
 *
 * IT IS UNSIGNED THROUGHOUT. $1BD8E compares with `bcc`, so a pair that
 * overflowed sixteen bits would wrap rather than saturate; both axes
 * are bounded to 7 above, so the product cannot reach that.
 *
 * THE MASK CANNOT BITE AND IS KEPT ANYWAY. `small` is one of the two
 * tile differences, which the caller has already bounded to -7..7, so
 * $0FFF never clears a bit that was set. MEASURED: dropping the mask
 * passes all 25 vectors, and the only input that could tell them apart
 * needs BOTH differences at or past $1000, which the window rejects two
 * tests earlier. It stays because it is the instruction at $1BD72 and
 * because a later change to the window would make it matter. */
static uint16_t bump_distance(uint16_t ax, uint16_t ay)
{
    uint16_t big = (uint16_t)(ax * 16u);
    uint16_t small = ay;

    if (big < (uint16_t)(ay * 16u)) {
        big = (uint16_t)(ay * 16u);
        small = ax;
    }
    return (uint16_t)(big + (uint16_t)((small & 0x0FFFu) * 6u));
}

/* WHICH OF THE FOUR A RECORD IS. The two player slots are compared BY
 * ADDRESS at $1BDB4 and $1BDCA, not by a field, so this answers the
 * same question the same way. */
static int bump_is_player(const struct sis_player_rec *rec)
{
    return rec == &sis_slots[0] || rec == &sis_slots[1];
}

/* THE PUSH ONE VELOCITY EARNS. $1BE0C reads the table with the INTEGER
 * PART of the velocity, which on this machine is the long's high word,
 * takes its absolute value first, and shifts the table byte twelve
 * places, or fourteen when exactly one of the pair is a player.
 *
 * THE BYTE IS SIGN-EXTENDED, by `ext.w` and `ext.l` at $1BE4E, and the
 * port says so even though it cannot matter: every entry in the table
 * is 8 through 13, so the high bit is never set. MEASURED, a port that
 * zero-extends passes every host case and every vector. It is written
 * this way because a retranscription that found a negative entry would
 * otherwise be read wrong and nothing would say so.
 *
 * THE ABSOLUTE VALUE IS OF THE WORD AND THE NEGATION OF THE LONG.
 * $1BE3C zero-extends the word into a long and negates that, then
 * indexes with D0's word: for a velocity of -3 that is $FFFF0003 and an
 * index of 3, which is the same answer negating the word gives. */
static int32_t bump_push(uint32_t vel, int mixed)
{
    int16_t whole = (int16_t)(vel >> 16);
    uint8_t idx;

    if (whole < 0) {
        whole = (int16_t)-whole;
    }
    idx = (uint8_t)whole;
    /* THE ROM HAS NO BOUND HERE and neither has the table: see
     * romdata.h for why the speed cap is the bound. Reading past an
     * eight-byte array in C is undefined where the 68010 would read the
     * words after it, so the port stops at the last entry and says so
     * rather than pretending Atari wrote a clamp. */
    if (idx >= SIS_BUMP_PUSH_COUNT) {
        idx = SIS_BUMP_PUSH_COUNT - 1u;
    }
    return (int32_t)(int16_t)(int8_t)sis_bump_push[idx]
           << (mixed ? SIS_BUMP_PUSH_SHIFT_MIXED : SIS_BUMP_PUSH_SHIFT);
}

/* $1BC88, tagged for tools/audit.py (FUN_0001bc88).
 *
 * MARBLE AGAINST MARBLE. The record's published position is tested
 * against the other three records' stored ones, and on a hit the two
 * trade velocities and are shoved apart.
 *
 * THE ANSWER IS WHETHER ANYTHING HIT, and the caller republishes on a
 * nonzero one. It is set on the FIRST hit and the loop carries on, so
 * a record can be bumped by more than one other in a frame and the
 * answer says only that at least one did.
 *
 * THE POSITION IS ROLLED BACK BEFORE THE SWAP. $1BDE2 restores the
 * record's three position longs from the cells $121B8 saved before the
 * frame's motion, so a collision undoes the move that caused it rather
 * than resolving an overlap.
 *
 * A PLAYER AND A NON-PLAYER ARE SHOVED HARDER. The shift is twelve when
 * the pair are alike and FOURTEEN when exactly one is a player, which is
 * four times as much; every one of the four pushes asks the same
 * question, so the two records in a mixed pair both take the larger
 * shift.
 *
 * ONLY A NON-PLAYER IS STUNNED, and both halves of the pair are tested
 * separately: a mixed pair stuns one of the two and leaves the player
 * with nothing but the swapped velocity and the shove. */
int32_t sis_marble_bump(struct sis_player_rec *rec)
{
    int16_t pub_x = sis_pub_x;
    int16_t pub_y = sis_pub_y;
    int16_t pub_gnd = sis_norm;
    int16_t pairs = (sis_level == 1u || sis_level == 3u || sis_level == 5u)
                        ? SIS_BUMP_PAIRS_ODD
                        : SIS_BUMP_PAIRS;
    int32_t answer = 0;
    int16_t i;

    for (i = 0; i != pairs; i++) {
        struct sis_player_rec *other =
            i < 2 ? &sis_slots[i]
                  : (struct sis_player_rec *)(void *)&sis_marbrec[i - 2];
        int16_t dx;
        int16_t dy;
        int16_t dgnd;
        uint16_t ax;
        uint16_t ay;
        int mine;
        int theirs;
        int mixed;
        int32_t push_x;
        int32_t push_y;
        uint32_t swap;

        if (other == rec || other->status != 1u) {
            continue;
        }
        dx = (int16_t)(pub_x - (int16_t)(other->pos_x.all >> 16));
        if (dx < -SIS_BUMP_SPAN || dx > SIS_BUMP_SPAN) {
            continue;
        }
        dy = (int16_t)(pub_y - (int16_t)(other->pos_y.all >> 16));
        if (dy < -SIS_BUMP_SPAN || dy > SIS_BUMP_SPAN) {
            continue;
        }
        dgnd = (int16_t)(pub_gnd - (int16_t)(other->ground.all >> 16));
        if (dgnd < -SIS_BUMP_SPAN_GND || dgnd > SIS_BUMP_SPAN_GND) {
            continue;
        }
        if (other->mode == 4u || other->mode == 2u || other->mode == 11u) {
            continue;
        }
        if (rec->cls == 10u) {
            continue;
        }

        ax = (uint16_t)(dx < 0 ? -dx : dx);
        ay = (uint16_t)(dy < 0 ? -dy : dy);
        if (bump_distance(ax, ay) >= SIS_BUMP_NEAR) {
            continue;
        }

        answer = 1;
        mine = bump_is_player(rec);
        theirs = bump_is_player(other);
        mixed = mine != theirs;

        rec->pos_x.all = sis_save_x;
        rec->pos_y.all = sis_save_y;
        rec->ground.all = sis_save_gnd;

        /* THE VELOCITIES ARE TRADED WHOLE, both longs, before either
         * push is computed: every push below reads a velocity the OTHER
         * record was carrying a moment ago. */
        swap = rec->vel_x.all;
        rec->vel_x.all = other->vel_x.all;
        other->vel_x.all = swap;
        swap = rec->vel_y.all;
        rec->vel_y.all = other->vel_y.all;
        other->vel_y.all = swap;

        /* THE SHOVE'S DIRECTION COMES FROM THE POSITIONS AND NOT THE
         * VELOCITIES, and from the ROLLED-BACK ones: $1BE22 compares
         * the other record's position against this one's AFTER the
         * restore above. Both records are pushed the same way, this one
         * away and the other one toward, which is what separates them. */
        push_x = bump_push(rec->vel_x.all, mixed);
        if (other->pos_x.all < rec->pos_x.all) {
            push_x = -push_x;
        }
        push_y = bump_push(rec->vel_y.all, mixed);
        if (other->pos_y.all < rec->pos_y.all) {
            push_y = -push_y;
        }
        rec->vel_x.all = (uint32_t)((int32_t)rec->vel_x.all - push_x);
        rec->vel_y.all = (uint32_t)((int32_t)rec->vel_y.all - push_y);

        push_x = bump_push(other->vel_x.all, mixed);
        if (other->pos_x.all < rec->pos_x.all) {
            push_x = -push_x;
        }
        push_y = bump_push(other->vel_y.all, mixed);
        if (other->pos_y.all < rec->pos_y.all) {
            push_y = -push_y;
        }
        other->vel_x.all = (uint32_t)((int32_t)other->vel_x.all + push_x);
        other->vel_y.all = (uint32_t)((int32_t)other->vel_y.all + push_y);

        /* THE STUN IS MARBLE-RECORD-ONLY AND THE TYPE SAYS SO. Both
         * arms are guarded on the record NOT being a player, so the
         * cast is to the type the record actually has; +$6C is a WORD
         * on the marble record and a byte on a slot, which is why it
         * cannot be reached through the shared prefix. */
        if (!mine) {
            struct sis_marble_rec *m = (struct sis_marble_rec *)(void *)rec;

            if (m->unk_6c == -1) {
                m->unk_6c = SIS_BUMP_STUN;
            }
            m->mode = SIS_BUMP_MODE;
            m->drag = (uint8_t)(m->drag + SIS_BUMP_DRAG);
            sis_retarget(m);
        }
        if (!theirs) {
            struct sis_marble_rec *m = (struct sis_marble_rec *)(void *)other;

            if (m->unk_6c == -1) {
                m->unk_6c = SIS_BUMP_STUN;
            }
            m->mode = SIS_BUMP_MODE;
            m->drag = (uint8_t)(m->drag + SIS_BUMP_DRAG);
            sis_retarget(m);
        }
        sis_sound_request(mixed || !mine ? SIS_BUMP_CUE_MIXED
                                         : SIS_BUMP_CUE_PLAYERS);

        /* THE SQUASH, AND IT IS THE OTHER RECORD THAT PAYS. It needs the
         * GROUND difference non-negative, so this record must be at or
         * above the one it hit, and this record's support state nonzero.
         * $1BFCA then kills a non-player outright and only asks the
         * sound driver to stop for a player. */
        if (dgnd >= 0 && rec->support_state != 0u) {
            if (!theirs) {
                struct sis_marble_rec *m =
                    (struct sis_marble_rec *)(void *)other;

                sis_marble_despawn(m, 1, 0);
                m->status = 2u;
            } else {
                sis_15884();
            }
            sis_rspawn(other, 2);
        }
    }
    return answer;
}
