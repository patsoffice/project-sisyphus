/* $11452, the setup state machine at sis_attract_page.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A FILE OF ITS OWN, for the reason src/roll.c and src/drivetab.c have
 * theirs: this routine calls eight ports that four host tests link and
 * stub between them, so putting it beside any one of them would make
 * that test link a routine it stubs. Nothing links this file but the
 * cartridge.
 */

#include "attractseq.h"

#include <stddef.h>
#include <stdint.h>

#include "attract.h"
#include "bios.h"
#include "blank.h"
#include "credits.h"
#include "memmap.h"
#include "display_tiles.h" /* $17044 */
#include "membus.h"
#include "players.h"
#include "palette.h"
#include "recmap.h"
#include "rng.h"
#include "romcall.h"
#include "round.h"   /* sis_round_start, the $10504 driver */
#include "score.h"
#include "textdesc.h"
#include "setup.h"
#include "sndcue.h"
#include "pace.h"

/* The credits page's two blit requests. bios_stage_blit wants a record
 * to write each into; they are file-local because what a board
 * differential can see is the descriptor chains' effect on the alpha
 * layer, not the request. */
static struct bios_audit attract_audit;
#ifndef __m68k__ /* host witness only: see bios.h */
static struct bios_blit credits_a;
static struct bios_blit credits_b;
#endif

/* $11452, tagged for tools/audit.py (FUN_00011452).
 *
 * ONE PASS OF THE SETUP STATE MACHINE: a prologue, a four-way dispatch
 * on sis_attract_page, and a tail that always runs.
 *
 * THE DISPATCH IS A JUMP TABLE WITH TWO BOUNDS. $11498 leaves for the
 * tail on a negative state and $114A4 on one above 3, and the prologue
 * has already run by then: an out-of-range state is not a no-op, it is
 * the audit call, the $FF, and $11654.
 *
 * ONE CALL CAN RUN TWO STATES. State 0's eighth pass fills both slots,
 * forces the state to 3, clears the count and BRANCHES BACK to the
 * dispatch at $11488, so the same call then runs the whole of state 3.
 * The loop can only go round once, because state 3 does not write the
 * state.
 *
 * THE PASS TEST IS A SIGNED BYTE COMPARE AND INCLUSIVE. $114DC is
 * `cmpi.b #7` and $114E2 a `ble`, so a count that reaches exactly 7
 * still takes the under path and only 8 tips it over.
 *
 * STATE 2'S CUE INDEX REACHES FOUR ENTRIES, not three. $13A98 advances
 * once per bit of its bound and masks with that many bits, so
 * sis_rand(3) answers 0 through 3 and the window is sis_levelcue's
 * entry 6 and the three after it. The map note on that cell records
 * the three readers the length is the union of.
 *
 * NO PLANTED COST ROW, AND THE GATE IS WHY. check-cycles-planted was
 * given one and reported "a planted call did not reach the sentinel
 * (rom -1, ours -1)": $11654, which every path tail-calls, does not
 * return with interrupts masked, and neither do $11428 and $28DEA on
 * the other arms. A row that cannot finish is a broken measurement, so
 * it was removed rather than left failing.
 *
 * COSTED BY HAND INSTEAD, entry to the tail call, booted to frame 370
 * with the state armed to 1:
 *
 *   ROM    203 cycles to the audit call, 1757 to the tail
 *   ours  1329 cycles to the audit call, 2981 to the tail
 *
 * 1.70x, and 1126 of the 1224 is spent before the BIOS runs at all:
 * bios_stage_audit fills a nine-long record and bios_perform pushes
 * seven arguments and saves ten registers, where $11468 has seven
 * `clr.l -(SP)` and a `jsr`. That is the shim's price on every BIOS
 * caller and it is widest here because this is the widest call; the
 * routine's own arms are within 202 cycles of the ROM's.
 */
void sis_attract_step(void)
{
    static const uint32_t no_args[BIOS_AUDIT_ARGS] = { 0, 0, 0, 0,
                                                       0, 0, 0 };

    /* The prologue: seven zero longs to the audit routine, then the
     * palette cycle's pre-state. */
    bios_stage_audit(&attract_audit, no_args);
    *SIS_AT(SIS_PALCYC_PRE_ADDR) = 0xFFu;

    for (;;) {
        const int16_t state = at_s16(SIS_ATTRACT_PAGE_ADDR);

        /* THE NEGATIVE BOUND STAYS, and cppcheck is wrong about it:
         * it models at_s16 as never answering below zero, where the
         * function reads an int16_t out of work RAM and $11498 is a
         * `blt` that Atari put there. Deleting the test to quiet the
         * linter would delete an arm the differential has a vector
         * for, and a teeth run that dropped this very condition was
         * caught by it. */
        /* cppcheck-suppress knownConditionTrueFalse */
        if (state < 0 || state > 3) {
            break;
        }

        if (state == 1) {
            at_put16(SIS_CHASETIMER_ADDR, 1u);
            break;
        }

        if (state == 2) {
            sis_screen_blank();
            sis_lvlpal_load(0);
            sis_palette_push(0x13);

            at_put16(SIS_YSCROLL_ADDR, 0u);
            at_put16(SIS_YSCROLL_LIVE_ADDR, 0u);
            *SIS_AT(SIS_SCROLL_ARMED_ADDR) = 0u;
            *SIS_AT(SIS_ROW_REQUEST_ADDR) = 0u;
            *SIS_AT(SIS_SCROLL_STEP_ADDR) = 0u;

            sis_frame_wait();
            sis_attract_spawn(3, -2);
            sis_scores_show(-1);
            sis_title_stamp();
            at_put16(SIS_CHASETIMER_ADDR, 300u);

            if (*SIS_AT(SIS_ATTRACT_JINGLE_ADDR) != 0u) {
                const int16_t pick = sis_rand(3);

                /* Entries 6 to 9, which is the $18 the ROM adds:
                 * four cues past the per-race six, picked at
                 * random. */
                sis_sound_request((int32_t)sis_levelcue[6 + pick]);
                *SIS_AT(SIS_ATTRACT_JINGLE_ADDR) = 0u;
            }
            break;
        }

        if (state == 3) {
            sis_lvlpal_load(0);
            bios_stage_blit(&credits_a, BIOS_BLIT_WORDS,
                            SIS_OFF(&sis_creditdesc[0]), 0x3000u);
            bios_stage_blit(&credits_b, BIOS_BLIT_WORDS,
                            SIS_OFF(&sis_creditdesc[1]), 0x3400u);
            at_put16(SIS_CHASETIMER_ADDR, 200u);

            if ((at_s16(SIS_RAM_3DC_ADDR) & 0x4000) != 0) {
                *SIS_AT(SIS_ATTRACT_JINGLE_ADDR) = 1u;
            }
            break;
        }

        /* State 0. */
        sis_sound_request(1);
        *SIS_AT(SIS_ATTRACT_COUNT_ADDR) = 0u;
        sis_screen_blank();

        *SIS_AT(SIS_RAM_3E4_ADDR) = (uint8_t)(*SIS_AT(SIS_RAM_3E4_ADDR) + 1u);

        if ((int8_t)*SIS_AT(SIS_RAM_3E4_ADDR) > 7) {
            uint8_t i = 0;

            /* THREE BYTES AND NOT FOUR, high to low. $1464A writes the
             * same three the same way, and the fourth is the NUL both
             * rely on already being there: $11B18 copies the field out
             * with a loop that stops on it, so a reset writing four
             * would be writing the terminator it needs. What is checked
             * is the three offsets, the stride, and that the fourth
             * byte and the rest of the slot do not move. */
            do {
                sis_slots[i].initials[2] = 0x41u;
                sis_slots[i].initials[1] = 0x41u;
                sis_slots[i].initials[0] = 0x41u;
                i++;
            } while (i != 2u);

            at_put16(SIS_ATTRACT_PAGE_ADDR, 3u);
            *SIS_AT(SIS_RAM_3E4_ADDR) = 0u;
            continue;
        }

        at_put16(SIS_CHASETIMER_ADDR, 0u);
        at_put16(SIS_LEVEL_ADDR, (uint16_t)(at_u16(SIS_LEVEL_ADDR) ^ 1u));
        /* THE CURSOR IS A TYPED VARIABLE and the table is a C array,
         * so this is one assignment. The cast drops const the way
         * sis_roll_chase's own advance does: sis_chasecur is declared
         * non-const by the record map and the scripts are in ROM. */
        sis_chasecur = (struct sis_chase_step *)
            sis_chasetab[at_s16(SIS_LEVEL_ADDR)];
        at_put16(SIS_NSLOTS_ADDR, 1u);

        sis_game_start();
        sis_level_enter();

        if (at_s16(SIS_MASTER_ADDR) == 1) {
            sis_round_start();
        }
        break;
    }

    sis_credits_page();
}
