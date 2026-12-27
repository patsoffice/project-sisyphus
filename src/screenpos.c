/* $1B9CC: where a record appears, and the last three places it was.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE, and not sight.c, which reserves itself for $1281C and
 * the $264AA chain that follows it. Not heightfield.c either, though
 * that is where sis_query_point lives and the two are a pair: one
 * publishes the queried point into sis_pub_x and sis_pub_y, this one
 * projects it. The split is provisional, as display_mob's was, and the
 * thing it is named for is what the code demonstrably computes rather
 * than a guess at what the game calls it.
 */

#include <stdint.h>

#include "screenpos.h"

#include "heightfield.h" /* sis_query_point, which is $1BAB2 */
#include "players.h"
#include "recmap.h" /* the typed cells: sis_pub_x, sis_pub_y, sis_tile_x,
                       sis_tile_y, sis_camtotal */

/* $1B9CC, tagged for tools/audit.py (FUN_0001b9cc).
 *
 * Query the ground under a record, work out where it lands on screen,
 * and push that onto the front of its three-entry history unless it is
 * already one of the two most recent.
 *
 * THE PROJECTION IS ISOMETRIC and the two halves are built differently.
 * $1BA34 makes the column as `sis_pub_y - sis_pub_x + $88`, a
 * DIFFERENCE of the two world axes; $1BA40 and $1BA5C make the row as
 * `sis_camtotal + ground + $54` less HALF THEIR SUM. A difference against
 * half a sum is the standard pair, and it is what says which half of the
 * packed long is which, with $12824's signed bracket of +$20 against
 * -$10 and $100 confirming the row from the other side.
 *
 * READ `ground` AND `cls` AFTER THE QUERY, NOT BEFORE. $1B9F2 is the
 * `jsr` and $1B9FC and $1B9FE are the two reads, in that order. Hoisting
 * them above the call is the natural thing to write and would be wrong
 * the moment the query touches the record; sis_query_point takes a
 * const pointer today, so the order currently costs nothing and is kept
 * because the ROM states it.
 *
 * HALF THE SUM IS AN `asr`, NOT A DIVIDE. $1BA5A is `asr.l #1`, which
 * rounds toward minus infinity, where C's `/ 2` rounds toward zero: the
 * two disagree for every odd negative sum. `>> 1` on a signed int is the
 * one instruction, the same choice heightfield.c's $1BB76 note already
 * records.
 *
 * AND IT IS A LONG SHIFT OF A WORD SUBTRAHEND. $1BA4C and $1BA50
 * sign-extend both axes to longs before adding, because two words sum to
 * seventeen bits; $1BA5C then subtracts only the low word of the result,
 * which is exact, since the shift brings those seventeen bits back
 * inside sixteen.
 */
void sis_screen_track(struct sis_player_rec *rec, int32_t refresh)
{
    union sis_screenpos now;
    int16_t bump;
    int16_t row;

    /* INVALIDATE THE TILE CACHE FIRST, so the query below recomputes it.
     * $1B9E4 and $1B9EA write -1 to sis_tile_y and then sis_tile_x,
     * which setup.c already spells as $FFFF against the same unsigned
     * cells. */
    if ((uint8_t)refresh != 0) {
        sis_tile_y = 0xFFFF;
        sis_tile_x = 0xFFFF;
    }

    sis_query_point(rec);

    bump = rec->ground.w.whole;

    /* THE NUDGE, on three classes and two further conditions. $1BA02
     * through $1BA18 accept $2F, $30 and $31 and nothing else; $1BA1A
     * then requires the published x to be ODD, as `btst.b #0,(0x1,A3)`
     * on the low byte of a big-endian word; and $1BA22 requires the
     * record's first long, taken as a magnitude, to EXCEED $4000.
     * All three have to hold for the two to be added. */
    if ((rec->cls == 0x2F || rec->cls == 0x30 || rec->cls == 0x31) &&
        (sis_pub_x & 1) != 0) {
        int32_t v = (int32_t)rec->vel_x.all;

        /* `neg.l` WRAPS AND C'S NEGATION DOES NOT. At $80000000 the
         * instruction yields $80000000 again, which then fails $1BA2A's
         * SIGNED `cmpi.l` and skips the nudge; writing `-v` on a signed
         * int is undefined there and GCC acts on it. Going through
         * unsigned reproduces the ROM for every input, and the compare
         * stays signed so the wrapped value still loses. */
        if (v < 0)
            v = (int32_t)(0u - (uint32_t)v);
        if (v > 0x4000)
            bump = (int16_t)(bump + 2);
    }

    now.w.col = (int16_t)(sis_pub_y - sis_pub_x + 0x88);
    row = (int16_t)((int16_t)sis_camtotal + bump + 0x54);
    now.w.row = (int16_t)(row - (int16_t)((sis_pub_x + sis_pub_y) >> 1));

    /* DROP A REPEAT, against the two most recent and not just the last.
     * $1BA7A and $1BA7E compare the whole long through a post-increment,
     * so a record that oscillates between two positions stops filling
     * the history with the pair. */
    if (now.all == rec->trail[0].all)
        return;
    if (now.all == rec->trail[1].all)
        return;

    /* SHIFT FROM THE BACK, which is what $1BA84's loop does running its
     * counter down from 2: trail[2] takes trail[1], then trail[1] takes
     * trail[0]. Going forward instead would copy the new front into
     * every slot. */
    rec->trail[2] = rec->trail[1];
    rec->trail[1] = rec->trail[0];
    rec->trail[0] = now;
}
