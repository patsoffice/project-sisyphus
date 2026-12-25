/* The type $29 records: $186AC, which arms and disarms all 36.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "enemy.h"

#include "display_mob.h"
#include "heightfield.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "rng.h"
#include "romcall.h"

/* $186AC, tagged for tools/audit.py (FUN_000186ac).
 *
 * ARM OR DISARM ALL THIRTY-SIX TYPE $29 RECORDS. No arguments, no
 * answer. Level word 3 and nothing else ($186BE).
 *
 * IT IS A LATCH AND NOT A SWITCH. sis_ram_760 says whether the records
 * are armed, and the routine only does something when the board and the
 * latch DISAGREE: arm when a marble is in region 4 or 5 and the latch
 * is clear, disarm when no marble is and the latch is set. Called every
 * frame, it therefore does nothing almost every frame, and the two
 * `tst.b (A3)` at $18708 and $187CC are what make that true.
 *
 * THE SCAN ADVANCES WHETHER OR NOT THE SLOT IS LIVE. $186F0 adds $E2
 * outside the status test, which reads as obvious until you have seen
 * the shape where it does not: $12896's own slot walk advances INSIDE
 * its test and skips the rest of the array after one dead slot.
 *
 * THE RANDOM PICKS A PAIR OF TABLES, NOT A TABLE. $1871E draws one of
 * four and $18732 takes the matching long from sis_lvl3_sel0 into
 * sis_ram_764; the records are filled through that pointer, and then
 * $187BE OVERWRITES the cell with the matching long from
 * sis_lvl3_sel1. So the cell holds the first arm's table while the fill
 * runs and the second arm's table afterwards, which is what the rest of
 * the frame reads. A port that wrote only one of them would fill
 * correctly and leave the wrong table behind, or the reverse.
 *
 * THE FIRST 24 CODES COME FROM A TABLE AND THE REST THROUGH THE
 * POINTER. $1873C splits at $18, and the pointed-at table is indexed
 * from zero again, which is why the subtraction is there.
 *
 * $1BB28 IS CALLED BETWEEN TWO FIELDS, after the tile pair at +$4 and
 * +$5 and before the height at +$6. It reads the pair it was just
 * handed, so the order is not incidental; it also writes the published
 * cells, which the next record's fill does not depend on.
 *
 * DISARMING TELLS THE DISPLAY LIST ONLY ABOUT DETACHED RECORDS. $187DA
 * tests the code word against -1, which is what a detached tile holds,
 * and only those get $18F46. The clear that follows runs for all 36
 * either way, and it does NOT clear the index at +$0. */
void sis_enemy_arm(void)
{
    int8_t i;
    int8_t armed = 0;

    /* $186BE. */
    if (sis_level != 3) {
        return;
    }

    /* $186C8-$18706. */
    for (i = 0; (int16_t)i != (int16_t)sis_nslots; i++) {
        const struct sis_player_rec *s = &sis_slots[i];

        if (s->status == 1 && (s->region == 4 || s->region == 5)) {
            armed = 1;
        }
    }

    if (sis_ram_760 == 0 && armed) {
        /* $18714-$187C2. */
        int8_t pick = (int8_t)sis_rand(4);
        uint32_t sel = (uint32_t)((int16_t)pick << 2);

        sis_ram_764 = rd_be32(SIS_AT(SIS_LVL3_SEL0_ADDR + sel));

        for (i = 0; i != 0x24; i++) {
            struct sis_enemy_rec *e = &sis_enemyrec[i];

            e->index = (uint8_t)i;
            if (i < 0x18) {
                e->code = (int16_t)rd_be16(
                    SIS_AT(SIS_LVL3_WORD2_ADDR
                           + (uint32_t)((int16_t)i * 2)));
            } else {
                e->code = (int16_t)rd_be16(
                    SIS_AT(sis_ram_764
                           + (uint32_t)(((int32_t)i - 0x18) * 2)));
            }
            e->tile_x = (int8_t)*SIS_AT(SIS_LVL3_BYTE4_ADDR
                                        + (uint32_t)(int16_t)i);
            e->tile_y = (int8_t)*SIS_AT(SIS_LVL3_BYTE5_ADDR
                                        + (uint32_t)(int16_t)i);
            sis_publish_enemy(e);
            e->height = (int16_t)rd_be16(SIS_AT(SIS_LVL3_WORD6_ADDR
                                                + (uint32_t)((int16_t)i * 2)));
        }

        sis_ram_764 = rd_be32(SIS_AT(SIS_LVL3_SEL1_ADDR + sel));
        sis_ram_760 = 1;
    } else if (!armed && sis_ram_760 != 0) {
        /* $187D0-$18814. */
        for (i = 0; i != 0x24; i++) {
            struct sis_enemy_rec *e = &sis_enemyrec[i];

            if (e->code == -1) {
                sis_mob_remove(0x29, (int32_t)(int16_t)(int8_t)e->index);
            }
            e->height = 0;
            e->tile_y = 0;
            e->tile_x = 0;
            e->code = 0;
        }

        sis_ram_760 = 0;
    }
}
