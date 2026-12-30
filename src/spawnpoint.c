/* $17934: choose where a slot comes back.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "spawnpoint.h"

#include <stddef.h>
#include <stdint.h>

#include "heightfield.h"
#include "membus.h"
#include "memmap.h"
#include "players.h"
#include "playerstate.h"
#include "proximity.h"
#include "recmap.h"
/* For struct sis_respawn_pt and sis_respawntab, the candidate lists
 * this walks. */
#include "romdata.h"
#include "screenpos.h"
#include "region.h"
#include "sysctl.h"   /* sis_deadman, the hang a stalled clock takes */
#include "score.h"    /* sis_award, $251DE's last call */
#include "sndcue.h"   /* sis_sound_request, the fall's own cue */

/* The screen row a spawn point would put a marble on, which is the whole
 * of what the search ranks by.
 *
 * $17AB2-$17B0C and $17B94-$17C0A are the same twelve instructions
 * twice, so they are one function here. The published point is the
 * tile pair times eight plus four, which is the tile's center, and the
 * map's note on sis_respawn_x says the same of the value that ends up
 * there.
 *
 * THE SHIFT IS ARITHMETIC AND THE RESULT IS A WORD. `asr.l #16` on the
 * ground long followed by `move.w D1w,D0w` keeps the high word, and a
 * logical shift of the unsigned long agrees with it in exactly those
 * sixteen bits, which is why this does not need cpuops.
 *
 * The half-sum is computed as a LONG and subtracted as a word: $17B08
 * is `add.l` and $17B0A `asr.l #1`, but $17B0C is `sub.w`. For a tile
 * pair the long cannot overflow a word, so the width shows only in the
 * shape. */
static int16_t sis_spawn_row(const struct sis_respawn_pt *pt)
{
    int16_t row;
    int32_t half;

    sis_pub_x = (int16_t)((pt->tile_x * 8) + 4);
    sis_pub_y = (int16_t)((pt->tile_y * 8) + 4);
    sis_quantize();
    row = (int16_t)((int16_t)sis_camtotal + (int16_t)(uint16_t)(sis_ground(1) >> 16)
                    + 0x54);
    half = ((int32_t)sis_pub_y + (int32_t)sis_pub_x) >> 1;

    return (int16_t)(row - (int16_t)half);
}

/* Is `attr` one of the bytes in a $FF-terminated list? */
static int sis_spawn_listed(const uint8_t *list, uint8_t attr)
{
    const uint8_t *p;

    for (p = list; *p != 0xFFu; p++) {
        if (attr == *p) {
            return 1;
        }
    }

    return 0;
}

/* $17934 (FUN_00017934): pick the respawn point for a slot.
 *
 * Written from the disassembly ($17934-$17CB6, 289 instructions). The
 * three routines it calls are all ours, which is why substituting it
 * closes three frontier edges and opens none.
 *
 * IT RANKS BY SCREEN ROW INSIDE A BAND AROUND THE OTHER PLAYER. The
 * other slot's own row, clamped into sis_rowbound, sets the band, and
 * then every candidate that lands strictly inside it and has nobody
 * standing on it narrows the band further, so the LAST accepted
 * candidate is the one nearest the top of the remaining window rather
 * than the one nearest the other player. The band is asymmetric and its
 * shape is per level:
 *
 *   - level 4 reaches $40 above and $20 below,
 *   - every other level reaches $20 above and $40 below, widened to
 *     $A0 below when the other player is somewhere the band would
 *     otherwise strand them: region $0C on level 1, or a region past 8
 *     on level 2.
 *
 * $FF IS A REGION IN BOTH OF THOSE TESTS and is spelled separately,
 * because it is -1 as a signed byte and so fails `> 8` rather than
 * passing it. A port that read the byte unsigned would widen the band
 * on level 2 for the sentinel by accident and agree with this
 * everywhere else.
 *
 * THERE ARE TWO WALKS OVER THE SAME TABLE and they do not test the same
 * thing. The first runs only when the OTHER PLAYER'S region is in this
 * slot's per-level list, and inside it only candidates carrying that
 * same region are considered: it is the walk that puts a dead player
 * back next to a live one. The second runs only if the first settled
 * nothing, considers every candidate, and asks of each whether ITS OWN
 * attr is in the list. One list, two subjects.
 *
 * THE SECOND WALK ALSO KEEPS A FALLBACK, which is the first candidate
 * whose row is in [9, $E7] whatever the band says, and uses it if the
 * walk accepted nothing. That bound is the visible screen and not the
 * band, so the fallback is a point you can see rather than a point near
 * anybody.
 *
 * AND THE FALLBACK'S ATTR IS NOT ZERO WHEN NOTHING WAS CAPTURED. $17966
 * leaves the other slot's address in D3 and only $17C2A overwrites it,
 * so a walk that never reached the capture writes the LOW BYTE OF THAT
 * ADDRESS into sis_respawn_attr. The point written alongside it is
 * (0, 0), so the whole answer is already outside the board; this
 * reproduces the byte because the caller tests the attr against $FF and
 * a pointer's low byte is not $FF.
 *
 * FOUR BREAKS HERE CANNOT FAIL AND WERE WRITTEN TO CHECK THAT:
 *
 *   - Reading sis_camtotal's low half unsigned, or the ground's high word unsigned,
 *     changes nothing. THE WHOLE SUM IS A WORD, so a piece read as
 *     65024 and a piece read as -512 leave the same sixteen bits once
 *     the result is narrowed. What carries the sign is the width of the
 *     row, not the spelling of either read.
 *   - Testing the POINT rather than the attr to decide whether the
 *     second walk runs agrees everywhere. A candidate's x is its tile
 *     times eight plus four and so is never zero, and a first walk that
 *     accepted nothing leaves both cells as it found them.
 *   - Testing the ATTR rather than the point to decide whether the
 *     fallback is used agrees too, for a different reason: no candidate
 *     carrying attr $FF can ever be accepted, because being accepted
 *     means being in a list and $FF terminates one. The ROM spells the
 *     first of these with the attr and the second with the point and
 *     this follows it, but neither choice is doing work.
 *
 * THE RECORD IS READ AND NEVER WRITTEN, which is why it comes in const.
 * Only two bytes of it are touched at all, the index at +$19 and the
 * pointer itself, which $17CB8 takes to skip the slot being placed; the
 * answer goes into three cells and the caller is what moves it into the
 * record.
 *
 * The `andi.w #-1` at $17972 is a no-op and is left out. It masks a
 * word with $FFFF, which is how the compiler spelled a `& 0xFFFF` on a
 * value it had already narrowed, and nothing downstream reads the flags
 * it sets. */
void sis_respawn_pick(const struct sis_player_rec *rec)
{
    const struct sis_player_rec *mate;
    const uint8_t *list;
    /* THE ARRAY AND NOT ATARI'S SIX LONGS. sis_respawntab has been a C
     * array of pointers since romdata.py began carrying the lists; this
     * walked $1EF1A by hand all the same, which is the one spelling a
     * test could stage by writing the image and change nothing. */
    const struct sis_respawn_pt *entry;
    int16_t hi;
    int16_t lo;
    int matched;

    mate = SIS_AS_CONST(
        struct sis_player_rec,
        rd_be32(SIS_AT(SIS_EXTAB_T1_ADDR
                       + (uint32_t)((1 - (int32_t)(int8_t)rec->index) * 4))));

    hi = (int16_t)mate->trail[0].w.row;
    if (hi > (int16_t)rd_be16(SIS_AT(SIS_ROWBOUND_ADDR + 2))) {
        hi = (int16_t)rd_be16(SIS_AT(SIS_ROWBOUND_ADDR + 2));
    } else if (hi < (int16_t)rd_be16(SIS_AT(SIS_ROWBOUND_ADDR))) {
        hi = (int16_t)rd_be16(SIS_AT(SIS_ROWBOUND_ADDR));
    }

    if (sis_level == 4) {
        lo = (int16_t)(hi - 0x40);
        hi = (int16_t)(hi + 0x20);
    } else {
        lo = (int16_t)(hi - 0x20);
        if ((sis_level == 1
             && (mate->region == 0x0Cu || mate->region == 0xFFu))
            || (sis_level == 2
                && ((int8_t)mate->region > 8 || mate->region == 0xFFu))) {
            hi = (int16_t)(hi + 0xA0);
        } else {
            hi = (int16_t)(hi + 0x40);
        }
    }

    /* The list is chosen by the slot's own index and the level. Levels 0,
     * 1, 4 and 5 point both indexes at the same list and only 2 and 3
     * differ, which is visible in the tables rather than here. */
    list = SIS_AT(rd_be32(SIS_AT(
        (rec->index == 0 ? SIS_SPAWNATTR0_ADDR : SIS_SPAWNATTR1_ADDR)
        + (uint32_t)(uint16_t)(sis_level * 4))));

    matched = sis_spawn_listed(list, mate->region);

    sis_respawn_x = 0;
    sis_respawn_y = 0;
    sis_respawn_attr = 0xFFu;

    if (matched) {
        for (entry = sis_respawntab[(int16_t)sis_level];
             entry->tile_x != 0xFFu; entry++) {
            int16_t row;

            if (mate->region != entry->attr) {
                continue;
            }

            row = sis_spawn_row(entry);

            if (sis_prox(rec, (int32_t)sis_pub_x, (int32_t)sis_pub_y, 0x180)
                != 0) {
                continue;
            }
            if (row >= hi || row <= lo) {
                continue;
            }

            hi = row;
            sis_respawn_x = (uint32_t)(int32_t)sis_pub_x;
            sis_respawn_y = (uint32_t)(int32_t)sis_pub_y;
            sis_respawn_attr = entry->attr;
        }
    }

    if (sis_respawn_attr != 0xFFu) {
        return;
    }

    {
        int16_t fb_x = 0;
        int16_t fb_y = 0;
        /* See the note above: this is D3, which carries the other slot's
         * address until the capture overwrites it. */
        uint8_t fb_attr = (uint8_t)SIS_OFF(mate);

        for (entry = sis_respawntab[(int16_t)sis_level];
             entry->tile_x != 0xFFu; entry++) {
            int listed = sis_spawn_listed(list, entry->attr);
            int16_t row = sis_spawn_row(entry);

            if (fb_x == 0 && row < 0xE8 && row > 8) {
                fb_x = sis_pub_x;
                fb_y = sis_pub_y;
                fb_attr = entry->attr;
            }

            if (sis_prox(rec, (int32_t)sis_pub_x, (int32_t)sis_pub_y, 0x180)
                != 0) {
                continue;
            }
            if (row >= hi || row <= lo || !listed) {
                continue;
            }

            hi = row;
            sis_respawn_x = (uint32_t)(int32_t)sis_pub_x;
            sis_respawn_y = (uint32_t)(int32_t)sis_pub_y;
            sis_respawn_attr = entry->attr;
        }

        /* THE TEST IS ON THE POINT AND NOT THE ATTR. A candidate whose
         * attr is zero is a real entry, every list beginning with one,
         * so testing the attr here would throw away a walk that
         * succeeded. $17C8A is `tst.l` on sis_respawn_x. */
        if (sis_respawn_x == 0) {
            sis_respawn_x = (uint32_t)(int32_t)fb_x;
            sis_respawn_y = (uint32_t)(int32_t)fb_y;
            sis_respawn_attr = fb_attr;
        }
    }
}

/* $251DE, tagged for tools/audit.py (FUN_000251de).
 *
 * THE PLAYER SUPERVISOR, once a frame from $10FD4. It walks the live
 * slots, tallies the idle and the finished, puts back any that have
 * fallen off the screen, and decides from the two tallies whether the
 * game is over.
 *
 * THREE TALLIES AND ONLY TWO ARE READ. One counts a status of 0 or 2,
 * the other a status of 3, and the third is the walk's own index. A slot
 * that falls through every test is counted by neither of the first two,
 * which is why they cannot be derived from each other.
 *
 * WHAT A FALLEN MARBLE IS: THE SCREEN ROW, not the height. $25246 reads
 * the first trail entry's row word, and the test is not a window
 * however much it reads like one. The slot comes back when the row is
 * past $EC and the level is NOT 4, or when the row is above -8 and the
 * level IS 4: at level 4 a marble leaves through the TOP. A row of $100
 * on level 4 is left alone, and a row of 0 is left alone everywhere.
 *
 * AND ONLY WITH TWO PLAYERS. $2523E takes the respawn path no further
 * when the slot count is anything but 2, so a single player's fall is
 * somebody else's business.
 *
 * THE TIMER PAYS FIVE SECONDS FOR THE FALL and floors at one rather
 * than going negative: $25332 writes 1 and clears the tenths and sixths
 * with it, so the clock restarts from a whole second.
 *
 * THE GAME-OVER WORD HAS TWO PATHS AND THE SECOND NEEDS BOTH TALLIES.
 * The master word becomes 3 when the finished tally equals the slot
 * count, or when it is NON-ZERO and the idle tally is one less than the
 * count. Two idle slots and no finished one write nothing at all: the
 * `tst.b` at $25390 sits between the two tests and reads as part of the
 * first. A master word of 1 is left alone either way.
 *
 * $25246 AND $25260 MASK THE ROW WITH $FFFF BEFORE COMPARING IT. The
 * mask is a whole word wide and changes nothing; it is not written
 * here, and no vector could see it if it were. */
void sis_players_watch(void)
{
    const int16_t count = (int16_t)sis_nslots;
    struct sis_player_rec *p = &sis_slots[0];
    int8_t idle = 0;
    int8_t done = 0;
    int8_t i;

    sis_mark_regions();

    /* $25372 advances the pointer; the $E2 stride makes an index cost a
     * multiply every iteration. */
    for (i = 0; (int16_t)i != count; i = (int8_t)(i + 1), p++) {
        if (p->status == 0u) {
            idle = (int8_t)(idle + 1);
            continue;
        }

        if (p->timer.secs > 400)
            sis_deadman();
        sis_player_step(p);

        if (p->status == 2u) {
            idle = (int8_t)(idle + 1);
        } else if (p->status == 3u) {
            done = (int8_t)(done + 1);
        } else {
            const int16_t row = p->trail[0].w.row;

            if (count == 2
                && ((row > 0xEC && sis_level != 4u)
                    || (row < -8 && sis_level == 4u))
                && p->support_state != 2u
                && (p->mode == 0u || p->mode == 1u || p->mode == 5u)) {
                sis_respawn_pick(p);
                p->pos_x.all = sis_respawn_x << 16;
                p->pos_y.all = sis_respawn_y << 16;
                sis_tile_y = 0xFFFFu;
                sis_tile_x = 0xFFFFu;
                sis_query_point(p);
                p->ground.all = sis_ground(0);
                p->region = sis_respawn_attr;
                p->unk_08.all = 0;
                p->vel_y.all = 0;
                p->vel_x.all = 0;
                p->countdown = 0;
                p->drag = 0;
                p->support_state = 0;
                p->cls = 0;
                p->trail[2].all = 0;
                p->trail[1].all = 0;
                sis_screen_track(p, 0);
                p->timer.secs = (int16_t)(p->timer.secs - 5);
                if (p->timer.secs < 0) {
                    p->timer.secs = 1;
                    p->timer.tenths = 0;
                    p->timer.sixths = 0;
                }
                (void)sis_sound_request(0x3C);
                p->script_5A = 0;
                p->mode = 4;
                p->losses = (uint16_t)(p->losses + 1);
                p->countdown = 0x65;
                sis_award(p, 0x0F);
            }
        }
    }

    if (((int16_t)done == count
         || (done != 0 && (int32_t)(int16_t)idle == (int32_t)count - 1))
        && sis_master != 1u)
        sis_master = 3;
}
