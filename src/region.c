/* $13966: what fires when a marble enters a new region of a level.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See region.h for the event, the argument and why this is its own file.
 */

#include <stdint.h>

#include "region.h"

#include "enemy.h"
#include "mobrec.h"
#include "players.h"
#include "membus.h"
#include "recmap.h"
#include "romcall.h"
#include "script.h"
#include "sndcue.h"
#include "romdata.h"
#include "scriptdata.h"
#include "cpuops.h"
#include "drive.h"
#include "palette.h"
#include "score.h"

/* $13966, tagged for tools/audit.py (FUN_00013966).
 *
 * ONE EVENT, NOT THREE JOBS. On level 4 it asks for one of two sounds;
 * on level 3, one of two others, and then it calls $186AC and walks the
 * drive records starting scripts. Those look like separate work until
 * the caller is read: $1365C only reaches here when the region byte
 * CHANGED, so everything below is one answer to one question, which is
 * what this region sets off when a marble arrives in it. Any other level
 * and it does nothing, which is most of the calls it gets.
 *
 * THE SAME FLAG BIT GUARDS A DIFFERENT CUE PER LEVEL. Bit 0 of
 * sis_snd_once covers sound $15 on level 4 and $0F on level 3, bit 1
 * covers $16 and $12. That is why the cell is one byte of flags rather
 * than one bit per sound: the bits are per level slot, and a level only
 * ever uses its own pair.
 *
 * THE TWO LEVEL TESTS ARE SEQUENTIAL AND NOT AN ELSE. $1397C tests 4 and
 * both of its arms branch to $139BE, which tests 3; the level word
 * cannot be both, so the shape is invisible in behavior and is written
 * the ROM's way here because the cycle gate can see it.
 */
void sis_region_entered(const struct sis_player_rec *rec)
{
    uint8_t attr = rec->region;
    uint8_t i;
    int32_t ix;

    if (sis_level == 4) {
        if (attr == 0x05u && (sis_snd_once & 1u) == 0) {
            sis_sound_request(0x15);
            sis_snd_once |= 1u;
        } else if (attr == 0x06u && (sis_snd_once & 2u) == 0) {
            sis_sound_request(0x16);
            sis_snd_once |= 2u;
        }
    }

    if (sis_level != 3) {
        return;
    }

    if (attr == 0x14u && (sis_snd_once & 1u) == 0) {
        sis_sound_request(0x0F);
        sis_snd_once |= 1u;
    } else if ((attr == 0x07u || attr == 0x06u)
               && (sis_snd_once & 2u) == 0) {
        /* THE ONLY ARM THAT ARMS THE DELAY. $13A0C writes $3C here and
         * nothing else in the ROM arms this cell, so sound $13 a second
         * later is this cue's tail: $117B2 counts it down and fires. */
        sis_sound_request(0x12);
        sis_snd_once |= 2u;
        sis_snd_delay = 0x3C;
    }

    /* UNCONDITIONAL ON LEVEL 3, both arms above having converged at
     * $13A16, and it runs even when neither cue fired. */
    sis_enemy_arm();

    for (i = 0; i != SIS_DRIVEREC_COUNT; i++) {
        struct sis_drive_rec *d = &sis_driverec[i];

        /* THREE GATES, AND THE THIRD IS THE PAIRING. $13A3A compares the
         * record's spawn attribute against the marble's, so a drive
         * record only answers the marble it belongs to. */
        if (d->status != 1u || d->mode != 4u || d->region != attr) {
            continue;
        }

        /* TWO IFS AND NOT AN ELSE, because $13A46 falls through to the
         * second test rather than skipping it. A flavor cannot be both
         * $0B and $0D, so nothing observable turns on it; the shape is
         * the ROM's. */
        if (d->flavor == 0x0Bu) {
            d->script_pc = SIS_OFF(sis_script_scr0b);
        }
        if (d->flavor == 0x0Du) {
            d->script_pc = SIS_OFF(sis_script_scr0d);
        }

        /* THE INDEX IS SIGNED AND USUALLY LANDS OUTSIDE THE TABLE.
         * $13A64 and $13A66 sign-extend before the subtract, and every
         * attribute the board carries here is well below $1E, so the
         * long read is a module tag or a pointer from sis_respawntab
         * rather than a cue. THAT IS ATARI'S BUG AND THIS IS ATARI'S
         * EXPRESSION: a 256-long array used to stand in for the six
         * entries so that no index left it, at the price of carrying
         * eighteen other cells' bytes twice. See romdata.h. */
        ix = (int32_t)(int8_t)attr - SIS_CUE_ORIGIN;
        if (ix >= 0 && ix < (int32_t)SIS_CLASSCUE_COUNT) {
            sis_sound_request((int32_t)sis_classcue[ix]);
        }
        sis_script_run(d);
    }
}

/* THE REGION BYTE THAT MEANS THE MARBLE LEFT THE COURSE. $1379A tests
 * for it after the write, and a live record carrying it in ONE of its
 * two region bytes is a finish line rather than a terminator: eight of
 * the cartridge's 92 do. */
#define SIS_REGION_OFF 0xFFu

/* THE MODE A FALLEN MARBLE TAKES, and the countdown it waits out. */
#define SIS_REGION_FALL_MODE 6u
#define SIS_REGION_FALL_WAIT 0x1Eu

/* WHERE A LEVEL 0 MARBLE GOES WHEN IT LEAVES FROM REGION 3 OR 4: the
 * origin, rather than the table. $1380E and $13816 test the region it
 * was in BEFORE the crossing, not the one it just took. */
#define SIS_REGION_L0_HOME_A 3
#define SIS_REGION_L0_HOME_B 4

/* THE TWO ARMS LEVEL 3'S REGION 4 REACHES, and the flavors that pick
 * them. $138CC and $138DE compare a drive record's flavor against
 * these and plant a script entry.
 *
 * NOT THE SAME TWO SCRIPTS THIS FILE PLANTS ABOVE. The pair here is
 * sis_script_kill0b and sis_script_kill0d, the arm that dies; $13A46
 * plants sis_script_scr0b and sis_script_scr0d for the same two
 * flavors, and all four live in the one script rooted at $1D70E. Both
 * pairs were spelled as cartridge addresses until the stream became
 * an object, this one twice over: src/playerstate.c carried its own
 * copy of the same two numbers. */
#define SIS_REGION_FLAVOR_B 0x0Bu
#define SIS_REGION_FLAVOR_D 0x0Du
#define SIS_REGION_LEVEL3_MARK 4u

/* THE PALETTE SET $26B66 IS ASKED FOR, as $137C8 builds it: the player
 * index, plus two if the level is past the first, plus four. */
#define SIS_REGION_SET_BASE 4
#define SIS_REGION_SET_LATER 2

/* THE AWARD $285B0 IS ASKED FOR: twice the level, plus three. */
#define SIS_REGION_AWARD_BASE 3

/* Read a position cell the way $13680 and $13704 do. THE ROM LOADS
 * sis_tile_x AND sis_tile_y WITH `movea.w`, WHICH SIGN-EXTENDS, and
 * then compares with signed branches. Both cells are unsigned words in
 * the map and $121FC plants $FFFF in them, so the sign is not
 * academic: an unsigned read of that value compares as 65535 where the
 * 68010 compares as -1, and $13786's direction test goes the other
 * way. */
static int16_t tile_now_x(void)
{
    return (int16_t)sis_tile_x;
}

static int16_t tile_now_y(void)
{
    return (int16_t)sis_tile_y;
}

/* THE FINISH ARM. The marble has crossed into the region that is not a
 * region: hand out the set, pay the award, park the position and cue. */
static void region_left_course(struct sis_player_rec *rec, int8_t was)
{
    int32_t ix;

    /* THE PAIR IS ONE-SHOT ACROSS BOTH PLAYERS. $4003A4 holds the index
     * of whoever took it and $FF means nobody has; a record whose status
     * is 2 is barred whatever the latch says. */
    if ((int8_t)sis_ram_3a4[0] == -1 && rec->status != 2u) {
        sis_ram_3a4[0] = rec->index;
        sis_palette_push((int16_t)((int16_t)(int8_t)rec->index
                                   + (sis_level > 0u ? SIS_REGION_SET_LATER : 0)
                                   + SIS_REGION_SET_BASE));
        sis_award(rec, (int32_t)(int16_t)sis_level * 2 + SIS_REGION_AWARD_BASE);
    }

    /* $137F2 AND $137F8: the stop byte's one-deep history, which reads
     * as a clock now that the record carries one. The old value is kept
     * in the byte the timer reserves for its owner, and then the clock
     * is stopped. */
    rec->timer.res_3 = (uint8_t)rec->timer.sixths;
    rec->timer.sixths = -1;
    sis_15884();
    rec->mode = SIS_REGION_FALL_MODE;

    /* LEVEL 0 SENDS THE MARBLE TO THE ORIGIN FROM TWO OF ITS REGIONS and
     * to the table from the rest. The region tested is the one the
     * marble HELD, saved at $136AA before the walk overwrote it. */
    if (sis_level == 0u
        && (was == SIS_REGION_L0_HOME_A || was == SIS_REGION_L0_HOME_B)) {
        rec->vel_y.all = 0u;
        rec->vel_x.all = 0u;
    } else {
        /* THE TILE GOES IN THE HIGH WORD, which is an `asl.l #16` over a
         * sign-extended byte. Taking the unsigned word first is what the
         * register holds after `ext.l`, and shifting a negative value
         * left is undefined in C. */
        uint16_t sx = (uint16_t)(int16_t)(int8_t)sis_crossing_spawn_x[sis_level];
        uint16_t sy = (uint16_t)(int16_t)(int8_t)sis_crossing_spawn_y[sis_level];

        rec->vel_x.all = (uint32_t)sx << 16;
        rec->vel_y.all = (uint32_t)sy << 16;
    }

    rec->countdown = SIS_REGION_FALL_WAIT;
    /* A PLAYER INDEX AND NO ORIGIN. $13868 subtracts nothing, and the
     * table has the two entries that implies. This is the only one of
     * the three cue reads seen in range on the board. */
    ix = (int32_t)(int8_t)rec->index;
    if (ix >= 0 && ix < (int32_t)SIS_PLAYERCUE_COUNT) {
        sis_sound_request((int32_t)sis_playercue[ix]);
    }
}

/* LEVEL 3'S REGION 4 REACHES INTO THE DRIVE RECORDS. Every live one is
 * poked: mode 4 is handed to $12F44, and mode 2 with one of two flavors
 * takes a fresh script and a cue. */
static void region_level3_mark(void)
{
    uint8_t i;
    int32_t ix;

    for (i = 0u; i != SIS_DRIVEREC_COUNT; i++) {
        struct sis_drive_rec *d = &sis_driverec[i];

        if (d->status != 1u) {
            continue;
        }
        if (d->mode == 4u) {
            sis_drive_op(d, 1, 0);
        } else if (d->mode == 2u) {
            if (d->flavor == SIS_REGION_FLAVOR_B) {
                d->script_pc = SIS_OFF(sis_script_kill0b);
            } else if (d->flavor == SIS_REGION_FLAVOR_D) {
                d->script_pc = SIS_OFF(sis_script_kill0d);
            }
            /* THE SECOND TEST IS NOT AN `else` ON THE FIRST. $138EE asks
             * the flavor again, so a record whose flavor is neither
             * value falls through both and is left alone, and one whose
             * flavor matches takes the cue AND the script. */
            if (d->flavor == SIS_REGION_FLAVOR_D
                || d->flavor == SIS_REGION_FLAVOR_B) {
                ix = (int32_t)(int8_t)d->region - SIS_CUE_ORIGIN;
                if (ix >= 0 && ix < (int32_t)SIS_REGIONCUE_COUNT) {
                    sis_sound_request((int32_t)sis_regioncue[ix]);
                }
                sis_script_run(d);
            }
        }
    }
}

/* $1365C, tagged for tools/audit.py (FUN_0001365c).
 *
 * THE MARBLE HAS MOVED BETWEEN TILES: FIND WHICH BOUNDARY IT LEFT.
 * $13694 compares the tile the marble is on now against the tile it was
 * on before the frame's motion, and nothing happens unless they differ.
 *
 * EACH RECORD IS A LINE OF TILES, whose shape romdata.h has. What
 * matters here is that a record fires when the PREVIOUS tile was
 * somewhere on the line and the CURRENT tile is not: the marble was
 * standing on the boundary and has stepped off it, and the side it
 * stepped to is what names the new region.
 *
 * THE TEST IS `on_prev AND NOT on_now`, which $1376E builds out of an
 * `seq`, a `neg.b` and an `and.l` rather than a branch. Reading it the
 * other way round, as crossing ONTO the line, inverts the whole routine
 * and is the mistake the cells invite: $40069A is the PREVIOUS tile,
 * written at $1220C from the position saved before the move, and
 * $400696 is where the marble ended up.
 *
 * THE WALK STOPS ON A RECORD WHOSE BOTH REGION BYTES ARE $FF, and
 * $1394A tests for that at the BOTTOM: the terminator goes through the
 * crossing test like every other record. It cannot fire, its x byte
 * being -1 and its limit -1, so its span is empty.
 *
 * ONLY THE FIRST RECORD THAT FIRES COUNTS. Every arm ends in a return,
 * so a marble that steps off two boundaries at once takes the region of
 * whichever comes first in the level's list.
 *
 * THREE OF THIS ROUTINE'S PARTS CANNOT BE BROKEN OBSERVABLY, and all
 * three are kept because they are what the 68010 does:
 *
 *   - THE EARLY RETURN AT $136A6. Deleting it changes nothing, because
 *     with the two tiles equal every cell is on_now exactly when it is
 *     on_prev, so `on_prev AND NOT on_now` is false for every record of
 *     every list. It is a shortcut and not a guard.
 *   - THE CURRENT-TILE HALF OF EACH GATE ($136F6 and $13704). Firing
 *     requires the PREVIOUS tile to lie on the line, which already
 *     implies the gate's other half, so the current-tile test can admit
 *     records that then fail the crossing test and can never exclude
 *     one that would have passed it.
 *   - TESTING THE TERMINATOR AT THE BOTTOM rather than the top, for the
 *     reason above: its span is empty.
 *
 * All three were broken deliberately and all three passed 1,174
 * vectors. MEASURED. */
void sis_region_update(struct sis_player_rec *rec)
{
    const struct sis_crossing *line;
    int8_t was;

    if (tile_now_x() == sis_prev_tile_x && tile_now_y() == sis_prev_tile_y) {
        return;
    }

    was = (int8_t)rec->region;

    for (line = sis_crossing[sis_level];; line++) {
        int16_t x = (int16_t)line->x;
        int16_t y = (int16_t)line->y;
        int16_t limit = (int16_t)line->limit;
        int along_x = x < 0;
        int16_t at;
        int on_now = 0;
        int on_prev = 0;

        /* BOTH BYTES ARE NEGATED, and in the cartridge only one of the
         * two negations can matter: no record has both bytes negative.
         * romdata.py checks that, so dropping either agrees with Atari
         * on all 92 records today and on nothing added later.
         *
         * IT IS A SIXTEEN-BIT NEGATION AND absl_l CANNOT SPELL IT.
         * $136C2 tests the WORD and $136C6 negates a long the two
         * instructions before it ZERO-extended, so the long `neg.l`
         * runs on is positive and only its low word is taken back out
         * at $136D2. absl_l tests the LONG's sign, which for a
         * zero-extended negative word is clear, so it returns the value
         * untouched: the first vector of diff_1365c caught exactly that
         * and read 90 where Atari reads 0. MEASURED.
         *
         * No overflow is reachable: both bytes widen from int8_t, so
         * the -32768 case `-x` cannot represent does not arise. */
        if (y < 0) {
            y = (int16_t)-y;
        }
        if (along_x) {
            /* X IS KNOWN NEGATIVE HERE, along_x being that very test.
             * The ROM asks twice as well, $136D8 setting the flag and
             * $136DE testing the same word again, but a guard whose
             * condition cannot be false is a guard that cannot fail:
             * cppcheck says so and it is right. */
            x = (int16_t)-x;
            if (y != tile_now_y() && y != sis_prev_tile_y) {
                goto next;
            }
            at = x;
        } else {
            if (x != tile_now_x() && x != sis_prev_tile_x) {
                goto next;
            }
            at = y;
        }

        for (; at <= limit; at++) {
            /* THE CASTS ARE FOR clang-tidy AND NOT FOR THE VALUES. Both
             * arms of each ternary are already int16_t and the promotion
             * to int is C's, not a widening this code asked for; every
             * value in play came from an int8_t. */
            int16_t cx = (int16_t)(along_x ? at : x);
            int16_t cy = (int16_t)(along_x ? y : at);

            if (cx == tile_now_x() && cy == tile_now_y()) {
                on_now = 1;
            }
            if (cx == sis_prev_tile_x && cy == sis_prev_tile_y) {
                on_prev = 1;
            }
        }

        if (!on_prev || on_now) {
            goto next;
        }

        /* WHICH SIDE THE MARBLE LANDED ON. The comparison is against the
         * line's own fixed coordinate and the boundary tile itself
         * counts as below: $13782 is `ble` and $13788 is `bgt`. */
        if (along_x ? tile_now_y() <= y : tile_now_x() <= x) {
            rec->region = line->below;
        } else {
            rec->region = line->above;
        }

        if (rec->region == SIS_REGION_OFF) {
            region_left_course(rec, was);
        } else if (rec->region == SIS_REGION_LEVEL3_MARK && sis_level == 3u) {
            region_level3_mark();
        }

        if (was != (int8_t)rec->region) {
            sis_region_entered(rec);
        }
        return;

next:
        if (line->below == SIS_CROSSING_TERMINATOR
            && line->above == SIS_CROSSING_TERMINATOR) {
            return;
        }
    }
}

/* $1BBAA, tagged for tools/audit.py (FUN_0001bbaa).
 *
 * MARK EVERY LIVE MARBLE WHEN ONE OF THEM IS IN A LISTED REGION, at
 * most once a level and only on a level that drew the right number.
 * One call site, in sis_spawn_seek, which runs it before its own walk.
 *
 * WHAT IS KNOWN AND WHAT IS NOT. Every gate below was read off the
 * instructions and every one is pinned by diff_1bbaa. What the mark
 * MEANS is not known: +$CB has no reader anywhere in the cartridge
 * that has been found, and players.h has called it unk_CB since before
 * this routine was read. So the port is named for what it does to the
 * records and the map cells for their part in the comparison, not for
 * a guess at the feature.
 *
 * THREE GATES BEFORE THE WALK, in this order and all three cheap:
 *
 *   $1BBC0  sis_markarm must be SET. $10FAE sets it at level setup and
 *           $1BC32 below clears it, so the whole body runs on at most
 *           one frame per level.
 *   $1BBDA  sis_markodds[level] must be STRICTLY ABOVE sis_markroll,
 *           compared unsigned. The roll is the low byte of
 *           sis_rand($100) that $10FBE stored beside the latch, so this
 *           is a per-level chance: $C8 in 256 on level 2 down to $64 in
 *           256 on level 6, and ZERO on level 1, whose threshold byte
 *           is 0 and which therefore never passes.
 *   $1BBE4  the level's region list must be non-empty. Level 1's is a
 *           bare $FF, so that level is shut twice over.
 *
 * THE POINTER IS TAKEN BEFORE THE FIRST GATE. $1BBB4 through $1BBBC
 * read the level and index sis_markregtab before $1BBC0 tests the
 * latch, so the table read happens on every call including the ones
 * that return immediately. It is kept in that order because a port
 * that moved it below the latch would read the table one frame later
 * than the ROM does, which an instrument watching reads would see.
 *
 * THE TIMER WINDOW IS OPEN AT BOTH ENDS. $1BC20 compares 7 against the
 * clock with `ble` and $1BC28 compares 2 with `bge`, so the clock must
 * be STRICTLY between 2 and 7: a 3, 4, 5 or 6 passes and a 2 or a 7
 * does not. Reading either as inclusive is the obvious wrong port and
 * diff_1bbaa's two bound vectors are a pair for exactly that.
 *
 * TWO THINGS HERE CANNOT BE OBSERVED THROUGH STATE, and both were
 * teeth-tested rather than assumed. $1BC0A sets the flag and branches
 * back to the list test rather than out, so a match does not stop the
 * scan; and $1BBE4's empty-list gate returns before the outer walk
 * begins. Adding a `break` to the scan, and deleting that gate
 * outright, BOTH PASS diff_1bbaa's twenty-one cases, and they have to:
 * the flag is a boolean and an empty list leaves it clear for every
 * slot, so neither edit can change a byte. They are written the ROM's
 * way because the ROM's reads are what a read-watch would see, and the
 * honest statement is that no state comparison can fail on either
 * rather than that one does.
 *
 * THE SCANNED RECORD IS READ-ONLY AND THE SWEEP IS WHAT WRITES, which
 * the const says: nothing is stored through the record this loop is
 * looking at. See the next paragraph for why that is not a slip.
 *
 * WHEN IT FIRES IT MARKS EVERY LIVE SLOT, not the one that matched:
 * $1BC38 restarts from the base and $1BC4A writes +$CB on each record
 * whose status is 1. The matching marble gets its own mark from that
 * sweep like any other.
 *
 * 1.03x, 239 cycles against 231, planted from the stock set's own
 * snapshot and so costing whichever gate that state closes first
 * rather than the firing path. */
void sis_mark_regions(void)
{
    const uint8_t *list;
    int8_t s;

    /* $1BBB4-$1BBBC. Before the gates, as the ROM has it. */
    list = SIS_AS_CONST(uint8_t,
                        rd_be32(SIS_AT(SIS_MARKREGTAB_ADDR
                                       + (uint32_t)(uint16_t)
                                         (uint16_t)(sis_level * 4u))));

    /* $1BBC0, $1BBDA and $1BBE4. */
    if (sis_markarm[0] == 0u) {
        return;
    }
    if (at_b(SIS_MARKODDS_ADDR + (uint32_t)(uint16_t)sis_level)
        <= sis_markroll[0]) {
        return;
    }
    if (list[0] == 0xFFu) {
        return;
    }

    for (s = 0; (int16_t)s != (int16_t)sis_nslots; s = (int8_t)(s + 1)) {
        const struct sis_player_rec *rec = &sis_slots[s];
        uint8_t found = 0;
        unsigned k;

        /* $1BBFC-$1BC0C. The whole list, match or not. */
        for (k = 0; list[k] != 0xFFu; k++) {
            if (rec->region == list[k]) {
                found = 1;
            }
        }

        /* $1BC0E-$1BC30. */
        if (rec->status != 1u || rec->mode != 0u) {
            continue;
        }
        if (rec->timer.secs >= 7 || rec->timer.secs <= 2) {
            continue;
        }
        if (found == 0u) {
            continue;
        }

        /* $1BC32-$1BC66: spend the latch and mark every live slot. */
        sis_markarm[0] = 0u;
        {
            int8_t t;

            for (t = 0; (int16_t)t != (int16_t)sis_nslots;
                 t = (int8_t)(t + 1)) {
                if (sis_slots[t].status == 1u) {
                    sis_slots[t].unk_CB = 1u;
                }
            }
        }
    }
}
