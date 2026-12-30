/* roundover.c - $16A20, the sequence between two rounds.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "roundover.h"

#include <stdint.h>

#include "romcall.h" /* sis_rom_1ba, the BIOS playtime accounting */
#include "display_alpha.h" /* sis_alpha_clear_rows, $16E8E */
#include "display_mob.h"   /* sis_mob_remove, $18F46 */
#include "membus.h"
#include "memmap.h"
#include "pace.h"     /* sis_frame_hold, $28DB8 */
#include "players.h"
#include "recmap.h"
#include "setup.h"    /* sis_rspawn, $25BAE */
#include "sndcue.h"   /* sis_sound_request, $158AC; sis_15884 */
#include "text.h"     /* sis_print_string, $286B0 */

/* The five rows a panel occupies, and the two more a two-player game
 * adds above them. Row $1B is the one that changes three times during
 * the countdown while the other four stay put. */
#define ROW_PAIR_BLANK 0x16
#define ROW_PAIR_LABEL 0x17
#define ROW_TOP        0x18
#define ROW_UPPER      0x19
#define ROW_MID        0x1A
#define ROW_LOWER      0x1B
#define ROW_BOTTOM     0x1C

/* $16B7E and $16B86: the attribute word is the SLOT's, not the
 * column's, so slot 1 differs even in a game where it is the only one
 * playing. */
#define ATTR_SLOT0 0x2000
#define ATTR_SLOT1 0x2400

/* sis_overstr's five entries by what they say. The blank is the
 * spacing line and is pushed three times in every panel. */
#define STR_OUT_OF_TIME (SIS_OVERSTR_ADDR + 0x00u)
#define STR_GAME_OVER   (SIS_OVERSTR_ADDR + 0x04u)
#define STR_BLANK       (SIS_OVERSTR_ADDR + 0x08u)

/* $16B5E: `nslots + slot - 1`, computed as a long and then narrowed to
 * a word for the index. One player reaches entry 0, two reach 1 and 2,
 * and the three entries are the whole table. */
static uint8_t panel_col(uint8_t slot)
{
    const int32_t idx = (int32_t)(int16_t)sis_nslots + (int32_t)(int8_t)slot
                        - 1;

    return at_b(SIS_PANELCOL_ADDR + (uint32_t)(uint16_t)(int16_t)idx);
}

static int32_t slot_attr(uint8_t slot)
{
    /* $16B7A tests the LOOP COUNTER, so this is the slot and not the
     * column: two players put slot 0 at $2000 and slot 1 at $2400. */
    if (slot != 0u) {
        return ATTR_SLOT1;
    }
    return ATTR_SLOT0;
}

/* The side label, through one more indirection than it looks: $16BCC
 * reads sis_sidelabel[slot], and that long is a POINTER TO the
 * descriptor at sis_overstr + $0C or + $10 rather than the descriptor
 * itself. $286B0 then dereferences what it is handed, so what goes on
 * the stack is the long's value. */
static uint32_t side_label(uint8_t slot)
{
    return at_u32(SIS_SIDELABEL_ADDR + ((uint32_t)slot * 4u));
}

/* The panel shown for a player who is out: five lines, with two more
 * above them when there is another player to tell this one apart
 * from. */
static void paint_over(uint8_t slot, int32_t col, int32_t attr)
{
    if (sis_nslots == 2u) {
        sis_print_string(STR_BLANK, col, ROW_PAIR_BLANK, attr);
        sis_print_string(side_label(slot), col, ROW_PAIR_LABEL, attr);
    }
    sis_print_string(STR_BLANK, col, ROW_TOP, attr);
    sis_print_string(STR_OUT_OF_TIME, col, ROW_UPPER, attr);
    sis_print_string(STR_BLANK, col, ROW_MID, attr);
    sis_print_string(STR_GAME_OVER, col, ROW_LOWER, attr);
    sis_print_string(STR_BLANK, col, ROW_BOTTOM, attr);
}

/* And the countdown that starts the next round for the one who is
 * carrying on. The frame holds are the point of it: three words on the
 * same row, a second apart. */
static void paint_ready(struct sis_player_rec *rec, uint8_t slot,
                        int32_t col, int32_t attr)
{
    sis_print_string(STR_BLANK, col, ROW_TOP, attr);
    sis_print_string(side_label(slot), col, ROW_UPPER, attr);
    sis_print_string(STR_BLANK, col, ROW_MID, attr);
    sis_print_string(SIS_READYSTR_ADDR + 0x00u, col, ROW_LOWER, attr);
    sis_print_string(STR_BLANK, col, ROW_BOTTOM, attr);
    sis_frame_hold(0x3C);
    sis_print_string(SIS_READYSTR_ADDR + 0x04u, col, ROW_LOWER, attr);
    sis_frame_hold(0x3C);
    sis_print_string(SIS_READYSTR_ADDR + 0x08u, col, ROW_LOWER, attr);
    sis_frame_hold(0x3C);
    /* THE CLOCK COMES BACK HERE AND ONLY HERE. +$6D held it across the
     * whole interval; this is the one path that restores it, so a
     * player who does not reach this stays stopped. */
    rec->timer.sixths = (int8_t)rec->timer.res_3;
    sis_master = 0;
    sis_alpha_clear_rows(0x14);
}

/* $16A20 (FUN_00016a20): one round has ended and the next has not
 * started.
 *
 * FOUR PASSES OVER THE SLOTS AND THEY ARE NOT INTERCHANGEABLE. The
 * first only counts who is left, because everything after it is
 * qualified by that count; the second stops every clock and paints the
 * panels; the third counts the survivor in; the fourth decides what
 * becomes of the player who is out. The 180-frame hold sits BETWEEN
 * the second and the third, which is what makes the panels a thing the
 * player reads rather than a flicker.
 *
 * THE COUNT IS TESTED TWO DIFFERENT WAYS, and diff_16a20's j0 and j2
 * split them. Nonzero silences the level cue; exactly one is what the
 * countdown and the final pass need, so a three-player game - which
 * this machine cannot have - would silence the cue and show no
 * countdown. */
void sis_round_over(void)
{
    /* const because only its index is ever read: the record the final
     * pass acts on is found again by status, not kept from here. */
    const struct sis_player_rec *last = &sis_slots[0];
    uint8_t survivors = 0u;
    uint8_t slot;
    int32_t who;

    for (slot = 0u; (int16_t)(int8_t)slot != (int16_t)sis_nslots; ++slot) {
        const struct sis_player_rec *const rec = &sis_slots[slot];

        if (rec->status == 1u || rec->status == 3u) {
            ++survivors;
            /* $16A56 keeps the LAST match, not the first: A0 is
             * overwritten on every hit and read once the loop ends. */
            last = rec;
        }
    }

    if (survivors == 0u) {
        who = 0;
    } else {
        who = (int32_t)(int16_t)(int8_t)last->index + 1;
    }
    sis_rom_1ba(who);

    if (survivors == 0u) {
        /* LEVELS 3 AND 4 ARE NOT IN THE TABLE and play a PAIR of cues
         * each, in orders that differ from one another. Everything
         * else reads sis_levelcue at the level itself - entry N for
         * level N, one past where the bonus panel's reader starts. */
        if (sis_level == 3u) {
            sis_sound_request(0x0F);
            sis_sound_request(0x11);
        } else if (sis_level == 4u) {
            sis_sound_request(0x17);
            sis_sound_request(0x15);
        } else {
            sis_sound_request((int32_t)at_u32(SIS_LEVELCUE_ADDR
                                              + ((uint32_t)sis_level * 4u)));
        }
    }
    sis_sound_request(0x3F);

    for (slot = 0u; (int16_t)(int8_t)slot != (int16_t)sis_nslots; ++slot) {
        struct sis_player_rec *const rec = &sis_slots[slot];

        /* EVERY SLOT'S CLOCK STOPS, whatever its status, and the old
         * value goes one deep so the survivor can have it back. */
        rec->timer.res_3 = (uint8_t)rec->timer.sixths;
        rec->timer.sixths = -1;

        if (rec->status == 2u) {
            if (sis_level == 4u) {
                ++sis_ram_654[0];
            } else if (sis_level == 5u) {
                ++sis_ram_654[2];
            }
            sis_15884();
            /* TWO EQUALITIES, NOT TWO BIT TESTS: $11 does not fire the
             * first and $20 does not fire the second. */
            if (rec->support_state == 2u) {
                sis_sound_request(0x46);
            }
            if (rec->cls == 0x10u) {
                sis_sound_request(0x44);
            }
            paint_over(slot, (int32_t)(int16_t)(int8_t)panel_col(slot),
                       slot_attr(slot));
        }
    }

    sis_frame_hold(0xB4);
    sis_alpha_clear_rows(0x14);

    for (slot = 0u; (int16_t)(int8_t)slot != (int16_t)sis_nslots; ++slot) {
        struct sis_player_rec *const rec = &sis_slots[slot];

        if (rec->status == 1u && survivors == 1u) {
            paint_ready(rec, slot,
                        (int32_t)(int16_t)(int8_t)panel_col(slot),
                        slot_attr(slot));
        }
        /* STATUS 3 CLEARS THE MASTER WORD WITHOUT THE COUNTDOWN, which
         * is the difference between carrying on and having never
         * stopped. Not an else: a status of 1 took the arm above. */
        if (rec->status == 3u) {
            sis_master = 0;
        }
    }

    /* THE LAST PASS IS TWO PLAYERS WITH ONE LEFT AND NOTHING ELSE. It
     * decides what becomes of the one who is out: a record with nothing
     * else going on is handed to $25BAE to carry on, and anything else
     * is dropped where it stands. */
    if (sis_nslots == 2u && survivors == 1u) {
        for (slot = 0u; (int16_t)(int8_t)slot != (int16_t)sis_nslots;
             ++slot) {
            struct sis_player_rec *const rec = &sis_slots[slot];

            if (rec->status != 2u) {
                continue;
            }
            if (rec->mode == 0u
                && (rec->cls == 0u || rec->cls == 0x10u)
                && rec->support_state == 0u) {
                sis_rspawn(rec, 2);
            } else {
                rec->status = 0u;
                sis_mob_remove(1, (int32_t)(int16_t)(int8_t)rec->index);
            }
        }
    }
}
