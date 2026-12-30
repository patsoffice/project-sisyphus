/* round.c - $10504, the round driver.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THE LONGEST ROUTINE IN THE CARTRIDGE THIS PORT HAS TAKEN, 2762 bytes
 * over 81 call sites, and the reason it reads as four stretches rather
 * than one is that only the first and last run in a one-player game. The
 * bonus payout is gated on two players having both been alive at the
 * previous tail, and the continue offer on two players with one of them
 * now out; everything between the two gates is dead in attract and dead
 * in both recorded sessions.
 *
 * WHAT NO BOARD ORACLE REACHES, and so what tests/test_round.c is for:
 * attract enters this once per pass, on level 0 with one slot, and the
 * two movies are single-player games. That path covers the clears, the
 * scroll-in and the tail. The bonus countdown, every descriptor the
 * level index picks, the continue screen's five message forks and the
 * credit spend are reached by the host groups alone.
 *
 * THE FRAME WAITS ARE WHY NEITHER PLANTED GATE CARRIES A ROW. src/pace.h
 * says it plainly: check-effects and check-cycles-planted both plant
 * with interrupts off, and $28DEA then spins on a cell the VBLANK
 * handler would have set, so a row here hangs the gate rather than
 * failing it. tests/phosphor/diff_10504.rhai boots a machine first and
 * plants with interrupts ON, which is the only way in.
 *
 * TWO CELLS ARE READ THAT NOTHING HERE NAMES WELL. sis_snd_timer is the
 * credit count in twelfths and its own map note says the name is the
 * unsettled part; this routine is the third independent reader to treat
 * 12 as the unit, which is what settles the unit even though the name
 * stays. sis_ram_3a4 is a player index with -1 for none, written by
 * $10456 and by this routine's own tail.
 */
#include "round.h"

#include "cpuops.h"   /* asl_l and divs_w */
#include "display_alpha.h" /* sis_alpha_clear_rows, $16E8E */
#include "display_list.h" /* sis_display_build, $26F3E */
#include "display_mob.h"  /* sis_mob_pageflip, $26E14 */
#include "upload.h"   /* sis_upload, $1344C; sis_paint_rows, $16F6C */
#include "drive.h"    /* sis_drive_tick, $12FD0 */
#include "input.h"    /* struct sis_dbnc, for the edge byte */
#include "membus.h"
#include "memmap.h"
#include "pace.h"     /* sis_frame_wait and sis_frame_hold */
#include "palette.h"  /* sis_palette_clear and sis_lvlpal_load */
#include "players.h"
#include "recmap.h"
#include "textdesc.h"
#include "rlink.h"    /* sis_rlink_seed, $11AC2 */
#include "rng.h"      /* sis_rand, $13A98 */
#include "romcall.h"  /* $16E8E, the one callee still Atari's */
#include "score.h"    /* sis_score_upload and sis_glyph_print */
#include "scroll.h"   /* sis_scroll_cross, $144E4 */
#include "setup.h"    /* sis_records_free and sis_setup */
#include "sndcue.h"   /* sis_sound_request, $158AC */
#include "text.h"     /* sis_print_string, sis_border_draw and
                         sis_timer_show */

#ifndef __m68k__ /* host witness only: see bios.h */
struct bios_blit sis_round_blits;
#endif

/* THE BIOS SLICE THIS ROUTINE CHARGES AGAINST, and the first one built
 * anywhere in src/: src/bios.h declared struct bios_state and modeled
 * all six services on it with nothing yet calling them. Every field is
 * a map cell, and the one that is not a cell of its own is said so at
 * sis_bios_stamp - the accounting flag byte is $401F81, which the BIOS
 * overlays on the high score record's unwritten pad. */
static const struct bios_state sis_round_bios = {
    SIS_BIOS_HICTL_ADDR,          /* $401FFC */
    SIS_BIOS_CREDITS_ADDR + 3u,   /* $401FF7, spent first */
    SIS_BIOS_CREDITS_ADDR + 1u,   /* $401FF5, spent after it */
    SIS_BIOS_TICKS_ADDR,          /* $401FF8 */
    SIS_BIOS_STAMP_ADDR,          /* $401F82 */
    SIS_BIOS_HIREC_ADDR + 7u      /* $401F81 */
};

/* Eleven call sites ask the word blitter for a descriptor at a bank, so
 * the pair is spelled once. BIOS_BLIT_WORDS is the LOGICAL id and not
 * the trampoline: src/bios.c says what passing the thunk here cost. */
static void reg(uint32_t desc, uint16_t bank)
{
    bios_stage_blit(&sis_round_blits, BIOS_BLIT_WORDS, desc, bank);
}

/* $10D4A, $10E46 and the third copy inside the wait loop all pick the
 * same two cues the same way, and the test is NOT "can the player
 * afford it": a credit count of -1 is free play, which takes the same
 * arm as having enough. */
static void jingle(int16_t shortfall)
{
    if (shortfall >= 0 || sis_snd_timer == -1) {
        sis_sound_request(0x67);
    } else {
        sis_sound_request(0x65);
    }
}

/* $10D36 and $10D90, the same four instructions twice: a 16-bit signed
 * product of the credit count and the price, divided by twelve, less
 * what a continue costs.
 *
 * divs_w AND NOT `/`, because the quotient need not fit: the 68010
 * leaves the destination alone and sets V on overflow, so the caller
 * reads the low word of the DIVIDEND. `make audit` fails on the
 * software divide a 32-bit `/` would compile to in any case. */
static int16_t shortfall_of(int16_t price, int16_t cost)
{
    int32_t prod = (int32_t)sis_snd_timer * (int32_t)price;

    return (int16_t)(divs_w(prod, 12) - cost);
}

/* $10504, tagged for tools/audit.py (FUN_00010504). */
void sis_round_start(void)
{
    int16_t i;

    sis_palette_clear();
    sis_border_draw();
    sis_records_free();

    /* $10530. The clears, in the ROM's own order. D0 is cleared as a
     * byte, extended to a word for the two scroll cells and cleared
     * again, which is why the two halves are not one run. */
    sis_reccount[0] = 0;
    sis_score_request[0] = 0;
    sis_yscroll = 0;
    sis_yscroll_live = 0;
    sis_scroll_armed[0] = 0;
    sis_row_request[0] = 0;
    sis_scroll_step[0] = 0;
    /* The three draw cells by NAME and not through SIS_AT, because
     * src/drive.c reaches them that way: on a host build the image and
     * the named cell are different storage, and the two files have to
     * agree on which. */
    wr_be32(sis_drawn_frame, 0);
    wr_be32(sis_draw_rec, 0);
    wr_be32(sis_draw_frame, 0);
    /* $10578 points the display queue's head at its own first byte,
     * which is how src/boot.c spells an empty queue too. */
    at_put32(SIS_DISPQ_ADDR, SIS_DISPQ_ADDR + 4u);
    sis_ram_75e[0] = 1;
    sis_planter_gate[0] = 0;
    sis_ram_45c = 0;
    sis_ram_760 = 0;
    sis_palcyc_phase = 0;
    sis_palcyc_pre = -1;
    sis_snd_delay = -1;
    sis_snd_once = 0;

    /* $105BA: level 2 is the one that needs its link table seeded. */
    if (sis_level == 2u) {
        sis_rlink_seed();
    }

    /* $105C4. THE COURSE COMES IN FROM THE OTHER SIDE ON LEVEL 4, which
     * is the whole of the fork: both arms call $144E4 with the camera
     * total as the destination and $19 away from it as the origin, and
     * only the sign differs.
     *
     * IT IS $144E4 AND NOT $12DFA. sis_scroll_cross takes the two raw
     * camera positions, divides each into a band index, returns early
     * when the band did not change, and only then calls four spawners,
     * of which sis_drive_scroll is the last. Calling that one directly
     * skips the marble and actor spawns and hands the drive walk raw
     * positions where it wants bands: attract then reaches $12D6E at
     * frame 756 instead of 371, which is how this was caught. */
    if (sis_level == 4u) {
        sis_scroll_cross(sis_camtotal + 0x19, sis_camtotal);
    } else {
        sis_scroll_cross(sis_camtotal - 0x19, sis_camtotal);
    }

    sis_drive_tick();
    sis_frame_latch = 1;
    sis_frame_wait();
    sis_upload();

    /* $1061A. The attract demo starts the camera 240 rows above the
     * course and scrolls down into it; a real game does not. The pair
     * is written from ONE register, so both cells take -$F0. */
    if (sis_level == 0u && sis_master != 1) {
        sis_yscroll = (uint16_t)(int16_t)-0xF0;
        sis_yscroll_live = (uint16_t)(int16_t)-0xF0;
    }

    sis_paint_rows();
    sis_setup();
    /* $10644: twice, and src/display_list.c's note on $26F3E rebuilding
     * every other frame is why that is not a mistake. */
    sis_display_build();
    sis_display_build();
    sis_frame_latch = 1;
    sis_frame_wait();

    if (sis_level == 0u && sis_master != 1) {
        sis_mob_pageflip((int32_t)(int16_t)sis_yscroll);
    }

    sis_frame_latch = 1;
    sis_frame_wait();

    /* $1068C. Two labels per player: slot 0's at banks $1C00 and $2000,
     * slot 1's at $1C00 and $2400, and slot 1's pair only on two
     * players. */
    reg(SIS_OFF(&sis_scorelabel[0]), 0x1C00u);
    reg(SIS_OFF(&sis_scorelabel[1]), 0x2000u);
    if (sis_nslots == 2u) {
        reg(SIS_OFF(&sis_scorelabel[2]), 0x1C00u);
        reg(SIS_OFF(&sis_scorelabel[3]), 0x2400u);
    }

    /* $106D0. THE LOW BYTE OF THE SLOT COUNT OR'ED WITH ONE LESS THAN
     * ITSELF, which turns 1 into 1 and 2 into 3: a bit per player, which
     * is what $28624 walks. Read as a BYTE off sis_nslots' second half,
     * so a count above 255 would lose its high half here and the ROM
     * does the same. */
    sis_score_request[0] = (uint8_t)((uint8_t)((uint8_t)sis_nslots - 1u)
                                     | (uint8_t)sis_nslots);
    sis_score_upload();

    /* $106EE. The second argument is `i + nslots - 1`, so one player
     * gets row 0 and two players get rows 1 and 2. */
    for (i = 0; i != (int16_t)sis_nslots; i++) {
        sis_timer_show(&sis_slots[i].timer,
                      (int32_t)i + (int32_t)(int16_t)sis_nslots - 1);
    }

    /* $10724 waits WITHOUT arming the latch, unlike the five around it,
     * and $10D8A is the other one that does. Spelled as the ROM does. */
    sis_frame_wait();
    sis_lvlpal_load((int16_t)sis_level);

    /* $10736: level 0's cue is entry 0 of the table, reached with the
     * index the guard has just proved is zero. */
    if (sis_level == 0u) {
        sis_sound_request((int32_t)at_u32(SIS_ROUNDCUE_ADDR));
    }

    /* $1074C. THE SCROLL-IN, four pixels a frame until the last $20 rows
     * and two after that, so the course eases to a stop. Only the
     * attract camera is ever away from zero here, which is why the
     * gate is the same pair as the two above. */
    if (sis_level == 0u && sis_master != 1) {
        while ((int16_t)sis_yscroll != 0) {
            int8_t step = ((int16_t)sis_yscroll < -0x20) ? 4 : 2;

            sis_yscroll = (uint16_t)(sis_yscroll
                                     + (uint16_t)(int16_t)step);
            sis_mob_pageflip((int32_t)(int16_t)step);
            sis_frame_latch = 1;
            sis_frame_wait();
        }
    }

    if (sis_master == 1) {
        /* $10AC0. The attract round gets a flat sixty seconds and none
         * of the ceremony. $400082 is slot 0's clock. */
        sis_slots[0].timer.secs = 0x3C;
    } else {
        int16_t level = (int16_t)sis_level;
        uint32_t banner = ((int16_t)sis_level < 2)
            ? SIS_OFF(&sis_roundbanner[0])
            : (SIS_OFF(&sis_roundbanner[3]));
        uint32_t hud;
        uint32_t bonusdesc;
        int8_t bonus;
        int8_t left;
        int8_t row;
        uint32_t bonusrow;

        /* $107A8. THE PER-PLAYER AWARD, and all three gates have to
         * hold: two players, both of them alive at the previous tail
         * (sis_ram_3e0 is that tail's own count), and a player index
         * standing rather than the -1 the tail leaves. */
        if (sis_nslots == 2u && sis_ram_3e0[0] == 2u
            && (int8_t)sis_ram_3a4[0] != -1) {
            int16_t who = (int16_t)(int8_t)sis_ram_3a4[0];
            uint16_t bank = (who != 0) ? 0x2C00u : 0x2800u;
            uint32_t panel = (who != 0) ? (SIS_OFF(&sis_contbonus[2]))
                                        : SIS_OFF(&sis_contbonus[0]);
            int32_t col = (int32_t)(int16_t)(int8_t)
                at_b(SIS_ROUNDCOL_ADDR + (uint32_t)who);
            int8_t n = 5;

            /* $10806 PUSHES A THIRD LONG, $5A, AND $2572 NEVER READS
             * IT: that routine takes the descriptor at $18(SP) and the
             * bank's low word at $1E(SP) and reads nothing above, so
             * the two-argument call here is the same call. */
            reg(panel, bank);
            sis_glyph_print(5, 2, col, 3, 1, (int32_t)bank);
            sis_frame_hold(0x3C);

            /* $10852: five steps of one second each, paced at $14
             * frames, and the digit is printed before the clock is
             * redrawn. */
            while (n > 0) {
                struct sis_player_rec *p = &sis_slots[who];

                n--;
                p->timer.secs = (int16_t)(p->timer.secs + 1);
                sis_glyph_print((int32_t)(int16_t)n, 2, col, 3, 1,
                                (int32_t)bank);
                sis_timer_show(&p->timer,
                              (int32_t)who
                              + (int32_t)(int16_t)sis_nslots - 1);
                sis_frame_hold(0x14);
            }

            sis_frame_hold(0x1E);
            sis_rom_118(panel);
            sis_border_draw();
        }

        /* $10928. The level banner and the two per-level descriptor
         * tables, all three up together. */
        hud = at_u32(SIS_ROUNDHUD_ADDR + (uint32_t)asl_l((uint32_t)level, 2u));
        bonusdesc = at_u32(SIS_ROUNDBONUS_ADDR
                           + (uint32_t)asl_l((uint32_t)level, 2u));
        reg(banner, 0x3000u);
        reg(hud, 0x3000u);
        reg(bonusdesc, 0x3400u);

        /* $10978. THE BONUS IS TWO LOOKUPS DEEP: the low three bits of
         * the option word pick one of five difficulty rows, and the
         * level indexes that row. The option word is SIGN-EXTENDED
         * before the mask, which costs nothing and is what the ROM
         * does. */
        row = (int8_t)at_b(SIS_BONUSROW_ADDR
                           + (uint32_t)((int32_t)at_s16(SIS_RAM_3DC_ADDR)
                                        & 7));
        bonusrow = at_u32(SIS_BONUSTAB_ADDR
                          + asl_l((uint32_t)(int32_t)row, 2u));
        bonus = (int8_t)at_b(bonusrow + sis_level);

        sis_glyph_print((int32_t)(int16_t)bonus, 0, 0x1D, 9, 2, 0x3400);
        sis_frame_hold(0x3C);

        /* $109D2 saves the figure before the countdown eats it, and
         * $10A58 spends what is left of a second on it: the whole
         * payout takes $3C frames however long the counting took. */
        left = bonus;

        /* $109D8. FIVE AT A TIME, AND THE LAST STEP CAN OVERSHOOT: the
         * test is on the value before the subtract, so a figure of 3
         * still pays once and leaves -2 on screen. */
        while (bonus > 0) {
            bonus = (int8_t)(bonus - 5);
            sis_glyph_print((int32_t)(int16_t)bonus, 0, 0x1D, 9, 2,
                            0x3400);

            for (i = 0; i != (int16_t)sis_nslots; i++) {
                struct sis_player_rec *p = &sis_slots[i];

                /* $10A18: a status of exactly 1 is paid; 3 is the
                 * state a continue leaves and is not. */
                if (p->status == 1u) {
                    p->timer.secs = (int16_t)(p->timer.secs + 5);
                    sis_timer_show(&p->timer,
                                  (int32_t)i
                                  + (int32_t)(int16_t)sis_nslots - 1);
                }
            }

            sis_frame_hold(10);
        }

        sis_frame_hold(0x3C - (int32_t)left);
        sis_rom_118(banner);
        sis_rom_118(hud);
        sis_rom_118(bonusdesc);
    }

    /* $10AC8. THE CONTINUE OFFER. Two players, the flag $10456 derives
     * from the option word, and past the first race. */
    if (sis_nslots == 2u && sis_ram_398[0] != 0u && (int16_t)sis_level > 1) {
        struct sis_player_rec *out = (struct sis_player_rec *)0;
        int16_t k;

        /* $10AF0: the FIRST slot with a zero status, and the loop runs
         * over exactly two whatever sis_nslots holds. */
        for (k = 0; k != 2; k++) {
            if (sis_slots[k].status == 0u) {
                out = &sis_slots[k];
                break;
            }
        }

        if (out != (struct sis_player_rec *)0) {
            /* $10B1A reads the record's OWN index byte rather than the
             * loop counter, and takes the other record from it. Through
             * sis_slots and not through the table at $1EFF6 that the
             * ROM indexes: that table holds exactly these two
             * addresses, and on a host build the image behind SIS_AT
             * and the named cell are different storage, so a write
             * through it would land in the wrong copy. */
            int16_t mate = (int16_t)(1 - (int32_t)(int8_t)out->index);
            int16_t secs = sis_slots[mate].timer.secs;
            int32_t col;
            uint32_t head;
            uint32_t plain;
            uint32_t one;
            uint32_t many;
            uint32_t alt;
            int16_t price;
            int16_t cost;
            int16_t seen;
            int16_t tick;
            int16_t shortfall;
            int8_t bought;

            sis_ram_398[0] = 0;

            /* $10B36: ninety-nine seconds is all the display holds. */
            if (secs > 99) {
                secs = 99;
            }

            reg(SIS_OFF(&sis_contframe[0]), 0x3400u);

            /* $10B4A. FIVE MESSAGES AND A COLUMN PER PLAYER. The
             * heading pair is stored slot 1 first where the four other
             * pairs are stored slot 0 first, which is why these are
             * constant offsets and not an index. */
            if (out->index != 0u) {
                col = 0x12;
                head = SIS_OFF(&sis_contmsg[4]);
                plain = SIS_OFF(&sis_contmsg[1]);
                one = SIS_OFF(&sis_contmsg[3]);
                alt = SIS_OFF(&sis_contmsg[7]);
                many = SIS_OFF(&sis_contmsg[9]);
            } else {
                col = 0x06;
                head = SIS_OFF(&sis_contmsg[5]);
                plain = SIS_OFF(&sis_contmsg[0]);
                one = SIS_OFF(&sis_contmsg[2]);
                alt = SIS_OFF(&sis_contmsg[6]);
                many = SIS_OFF(&sis_contmsg[8]);
            }

            /* $10BA8. The box is drawn a line at a time, the blank
             * string standing in for the lines that carry nothing.
             * $286B0 takes the ADDRESS OF THE POINTER, which is why
             * these are offsets into sis_contstr. */
            sis_print_string(SIS_CONTSTR_ADDR, col, 0x0B, 0x3400);
            reg(head, 0x3400u);
            sis_print_string(SIS_CONTSTR_ADDR, col, 0x0D, 0x3400);
            sis_print_string(SIS_CONTSTR_ADDR + 0x04u, col, 0x0F, 0x3400);
            sis_print_string(SIS_CONTSTR_ADDR + 0x08u, col, 0x10, 0x3400);
            sis_print_string(SIS_CONTSTR_ADDR + 0x0Cu, col, 0x11, 0x3400);
            sis_print_string(SIS_CONTSTR_ADDR, col, 0x12, 0x3400);
            sis_print_string(SIS_CONTSTR_ADDR, col, 0x13, 0x3400);
            sis_print_string(SIS_CONTSTR_ADDR + 0x10u, col, 0x14, 0x3400);
            sis_glyph_print((int32_t)secs, 1, col + 7, 0x13, 2, 0x3000);
            sis_print_string(SIS_CONTSTR_ADDR, col, 0x15, 0x3400);

            /* $10CD4: fifteen seconds on the global clock. */
            sis_countdown.secs = 0x0F;
            sis_countdown.tenths = 9;
            sis_countdown.sixths = 5;

            bought = 0;
            seen = sis_snd_timer;
            tick = 0x27;
            price = (int16_t)bios_classify(&sis_round_bios);
            cost = price;

            /* $10D08. ONE OPTION SETTING HALVES THE PRICE, rounded UP:
             * the ROM sign-extends the word, adds one and shifts right
             * arithmetically, so a price of 3 becomes 2. */
            if ((at_u16(SIS_RAM_3DC_ADDR) & 0x3000u) == 0x1000u) {
                cost = (int16_t)(((int32_t)cost + 1) >> 1);
            }

            sis_inputdbnc.edges = 0;
            shortfall = shortfall_of(price, cost);
            jingle(shortfall);

            for (;;) {
                /* $10D78: the clock running out and the credits having
                 * been taken are the two ways out. */
                if (sis_countdown.secs == -1 || bought != 0) {
                    break;
                }

                sis_frame_wait();
                shortfall = shortfall_of(price, cost);

                /* $10DA4. The line shown says how far short the player
                 * is: none, one unit, or more. */
                if (shortfall >= 0 || sis_snd_timer == -1) {
                    head = plain;
                } else if (shortfall == -1) {
                    head = one;
                } else {
                    head = many;
                }

                /* $10DD0: the two lines alternate on a 40 and 80 frame
                 * tick, and the counter restarts at 0 and not at $27,
                 * so the first swap after a reseed comes sooner. */
                tick++;
                if (tick == 0x28) {
                    reg(head, 0x3000u);
                } else if (tick == 0x50) {
                    reg(alt, 0x3000u);
                    tick = 0;
                }

                /* $10DFA. BIT 1 IS THE START BUTTON AND A CHANGED
                 * CREDIT COUNT COUNTS THE SAME WAY, which is what lets
                 * a coin dropped into the machine buy the continue
                 * without the button. Neither one and the loop falls
                 * through to bit 0, which ends the offer outright. */
                if ((sis_inputdbnc.edges & 2u) == 0u
                    && seen == sis_snd_timer) {
                    if ((sis_inputdbnc.edges & 1u) == 0u) {
                        continue;
                    }
                    sis_inputdbnc.edges =
                        (uint8_t)(sis_inputdbnc.edges & 0xFEu);
                    break;
                }

                sis_inputdbnc.edges = (uint8_t)(sis_inputdbnc.edges
                                                & 0xFDu);
                bought = (int8_t)bios_spend(&sis_round_bios,
                                           (int32_t)cost);

                /* $10E2C: a credit count that moved reseeds the tick
                 * and asks for the jingle again. */
                if (seen == sis_snd_timer) {
                    continue;
                }
                seen = sis_snd_timer;
                tick = 0x27;
                jingle(shortfall);
            }

            /* $10E8E. The heading goes whichever way the offer went,
             * and it is whatever the loop last chose - or the original
             * heading if the loop never ran. */
            sis_rom_118(head);
            sis_alpha_clear_rows(4);

            if (bought == 0) {
                sis_sound_request(0x62);
            } else {
                sis_sound_request(0x63);
                (void)bios_account(&sis_round_bios, 3);
                /* $10EBE hands the continuing player the clock it
                 * capped at 99 above, taken from the OTHER record. */
                out->timer.secs = secs;
                for (k = 0; k != 2; k++) {
                    sis_slots[k].status = 3;
                    sis_slots[k].mode = 6;
                }
                sis_setup();
            }
        }
    }

    /* $10F00. The tail, and it runs on every path. */
    sis_heartbeat[0]++;

    if (sis_level != 0u) {
        sis_sound_request((int32_t)at_u32(SIS_ROUNDCUE_ADDR
                                          + (uint32_t)asl_l(
                                              (uint32_t)(int32_t)
                                              (int16_t)sis_level, 2u)));
    }

    /* $10F2A. Count the live slots as they are reset, which is the
     * number the NEXT round's award gate reads. */
    sis_ram_3e0[0] = 0;
    for (i = 0; i != (int16_t)sis_nslots; i++) {
        struct sis_player_rec *p = &sis_slots[i];

        if (p->status != 0u) {
            /* $10F3C restarts the clock's prescaler at 5 rather than
             * stopping it with the $FF three other writers use. */
            p->timer.sixths = 5;
            p->mode = 0;
            p->vel_y.all = 0;
            p->vel_x.all = 0;
            sis_ram_3e0[0]++;
        }

        /* Redrawn for every slot and not only the live ones. */
        sis_timer_show(&p->timer,
                      (int32_t)i + (int32_t)(int16_t)sis_nslots - 1);
    }

    if (sis_level == 3u) {
        sis_sound_request(0x43);
    }
    if (sis_level == 5u) {
        sis_palcyc_pre = 0;
    }

    sis_ram_3a4[0] = 0xFF;
    sis_markarm[0] = 1;
    sis_markroll[0] = (uint8_t)sis_rand(0x100);
}
