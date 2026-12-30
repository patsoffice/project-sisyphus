/* gamestate.c - $1101E, the master state machine at $400390. */
#include <stdint.h>

#include "attractseq.h"
#include "bios.h"
#include "biosabi.h"
#include "blank.h"
#include "coinage.h"
#include "credits.h"
#include "display_alpha.h"
#include "display_mob.h"
#include "gameover.h"
#include "display_tiles.h"
#include "gamestate.h"
#include "membus.h"
#include "memmap.h"
#include "pace.h"
#include "palette.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "initials.h" /* sis_initials_enter, the $11B18 screen */
#include "round.h"   /* sis_round_start, the $10504 driver */
#include "roundover.h" /* sis_round_over, the $16A20 interval */
#include "score.h"
#include "setup.h"
#include "sndcue.h"
#include "text.h"
#include "textdesc.h"

/* THE AUDIT FOLD IS WITNESSED, which is what bios_stage_audit is for -
 * its own comment names $11272, this routine's call site, because that
 * model was written for this call and had no caller until now. The
 * operator's coin accounting is real and only the BIOS can write it, so
 * the board performs the service and the host records the seven longs.
 *
 * STATIC, AND THE RECORD IS THE POINT. Nothing in the cartridge reads
 * the audit block back, so a local would be written and dropped; a file
 * static is what a host test can read to see the arguments. */
static struct bios_audit audit_witness;

/* THE FOUR CELLS THIS ROUTINE WRITES THAT ONLY IT NAMES: the three
 * scroll bytes that every clear-down arm zeroes, and the timer
 * sixths at +$6E that two arms set to $FF. The comment on that offset in
 * players.h counts three writers storing $FF and this is two of them. */

/* $1101E, tagged for tools/audit.py (FUN_0001101e).
 *
 * SEVEN ARMS THROUGH A JUMP TABLE at $11062, whose word entries are
 * offsets from the table itself: state 0 is $111B8, 1 is $110EA, 2 is
 * $11202, 3 is $11332, 4 is $111C2, 5 is $11070 and 6 is $113D0. The
 * bound at $1103A and $11046 is SIGNED on both ends, and what it falls
 * through to is a bare return, so a master word outside 0..6 does
 * nothing whatever - not a reset, not a default arm.
 *
 * THE DEAD BLOCK IN STATE 2 IS ATARI'S AND IS REPRODUCED. $112A8 turns
 * "did the two rank answers match" into 0 or 1 with seq then neg.b, and
 * $112AE compares THAT against nine. The branch is therefore always
 * taken and $112B6-$112C8 - which would zero whichever score is smaller
 * - cannot run. It is what a C compiler emits for `a == b == 9`, which
 * parses as `(a == b) == 9`, so the bug is in Atari's source rather
 * than in their compiler. Ghidra renders it as `if ((cVar2 == cVar3) ==
 * true)`, which reads like a live test and is not one.
 *
 * STATE 4 SAVES A BYTE THE OTHER ARMS DO NOT. $111C2 reads
 * sis_scroll_armed, clears it, and restores that saved byte only on the
 * path where the master word came back zero. The decompiler hoists the
 * read into the prologue, which makes it look like something every arm
 * does. */
void sis_game_step(void)
{
    switch (sis_master) {
    case 0:
        /* $111B8: one frame of the attract drive and nothing else. */
        sis_frame_drive();
        break;

    case 1: {
        /* $110EA: the attract rotation. Two sound-state windows arm the
         * chase timer, and once armed the page advances on it. */
        if (sis_snd_state == 1u) {
            if (sis_snd_timer >= 0x18) {
#ifdef __m68k__
                /* $110FE: three credit descriptors retired through the
                 * BIOS, which clears each from the four registration
                 * slots and then erases it.
                 *
                 * CARTRIDGE-ONLY, THOUGH THE SERVICE IS MODELED. There
                 * is a bios_dereg in src/bios.h and this is its first
                 * caller, but filling it needs the nested bios_erase,
                 * whose two addresses - $72A0 and $401F00 - nothing in
                 * the map names: the first is motherboard BIOS ROM,
                 * which has no cell below $10000 to follow, and
                 * inventing a kind for it is a larger claim than this
                 * port can verify. The three descriptor addresses are
                 * pinned on BOTH images by diff_1101e's state1 and
                 * state1b sets, which break at $2678 and read the
                 * pushed long, so what the guard costs is a host
                 * reading of arguments the board already compares. */
                uint32_t args[1];

                args[0] = SIS_OFF(&sis_push1start[0]);
                bios_perform(BIOS_THUNK_2678, 1u, args);
                args[0] = SIS_OFF(&sis_push1start[1]);
                bios_perform(BIOS_THUNK_2678, 1u, args);
                args[0] = SIS_OFF(&sis_push1start[2]);
                bios_perform(BIOS_THUNK_2678, 1u, args);
#endif
                sis_chasetimer = 0xFFFFu;
            }
        } else if (sis_snd_state == 0u && sis_snd_timer >= 0x0C) {
            sis_chasetimer = 0xFFFFu;
        }

        if ((int16_t)sis_chasetimer == -1) {
            /* $11148: page 2 redraws the credits, anything else starts
             * the sequence over on page 2. */
            if (sis_attract_page == 2) {
                sis_credits_page();
            } else {
                sis_slots[0].timer.sixths = -1;
                sis_attract_page = 2;
                sis_attract_step();
            }
            sis_chasetimer = 0u;
        }

        sis_coin_line();

        /* $11176: counts down, and on reaching zero advances the page.
         * THE WRAP IS AT 2 AND NOT AT 3: $11188 compares 2 against the
         * page with bge, so a page of 2 or less is left alone and only
         * one that has PASSED 2 is cleared. */
        if ((int16_t)sis_chasetimer > 0) {
            sis_chasetimer = (uint16_t)(sis_chasetimer - 1u);
            if (sis_chasetimer == 0u) {
                sis_attract_page = (int16_t)(sis_attract_page + 1);
                if (sis_attract_page > 2) {
                    sis_attract_page = 0;
                }
                sis_attract_step();
            }
        }

        /* $1119C: the drive runs only on page 0, and only while the
         * master word is still 1 - an arm above may have moved it. */
        if (sis_attract_page == 0 && sis_master == 1) {
            sis_frame_drive();
        }
        break;
    }

    case 2: {
        /* $11202: a game begins. The operator audit is folded first,
         * then both slots are ranked against the high score table. */
        int32_t count;
        uint32_t args[7];
        int32_t a_arg;
        int32_t b_arg;

        sis_inputdbnc.edges = 0u;

        /* $11208: one or two, by sis_ram_3a4, and both audit arguments
         * collapse to zero when only one slot is in play. */
        count = (sis_ram_3a4[0] == 1u) ? 2 : 1;
        a_arg = (sis_nslots == 1u) ? 0 : count;
        b_arg = (sis_nslots == 1u) ? 0 : 3 - count;

        args[0] = (uint32_t)sis_slots[0].score;
        args[1] = (uint32_t)a_arg;
        args[2] = (uint32_t)sis_slots[1].score;
        args[3] = (uint32_t)b_arg;
        args[4] = (uint32_t)(int32_t)(int8_t)sis_ram_654[0];
        args[5] = (uint32_t)(int32_t)(int8_t)sis_ram_654[2];
        args[6] = (uint32_t)(int32_t)(int8_t)sis_ram_654[4];
        bios_stage_audit(&audit_witness, args);

        sis_heartbeat[0]++;
        sis_screen_blank();
        sis_lvlpal_load(0);

#ifdef __m68k__
        /* $11290: both scores ranked against the high score table, and
         * CARTRIDGE-ONLY because nothing models $4686 - its answer is a
         * walk of the ten BIOS entries at $401FFC + $1E, which is
         * motherboard state. A stub answering zero would make the two
         * ranks equal every time, which is the one input the block
         * below is written to react to, so a host value here would be
         * worse than its absence.
         *
         * THE CALLS STAY EVEN THOUGH THE BLOCK IS DEAD. They are two
         * real BIOS entries on the board, and what the dead comparison
         * costs is only the branch, not the service. */
        {
            int8_t rank_a;
            int8_t rank_b;

            args[0] = (uint32_t)sis_slots[0].score;
            rank_a = (int8_t)bios_perform(BIOS_THUNK_4686, 1u, args);
            args[0] = (uint32_t)sis_slots[1].score;
            rank_b = (int8_t)bios_perform(BIOS_THUNK_4686, 1u, args);

            /* $112AC: AND THIS CAN NEVER BE TRUE. See the dead-block
             * note above the function: the left side is 0 or 1 and nine
             * is on the right. It is written out because deleting it
             * would make the port a different routine from the one it
             * replaces, and diff_1101e's set 2b is what shows it dead -
             * that script forces the two answers equal at the breaks
             * and reads both scores back intact. */
            if (((rank_a == rank_b) ? 1 : 0) == 9) {
                if (sis_slots[1].score > sis_slots[0].score) {
                    sis_slots[0].score = 0;
                } else {
                    sis_slots[1].score = 0;
                }
            }
        }
#endif

        /* $112CA: both slots are offered to $11B18, whose answers decide
         * whether the attract sequence starts. */
        {
            const int8_t a = (int8_t)sis_initials_enter(&sis_slots[0]);
            const int8_t b = (int8_t)sis_initials_enter(&sis_slots[1]);

            sis_level = 1u;
            sis_master = 1;

            /* $112EC: the queue depth is only re-read when the timer is
             * not already the -1 sentinel.
             *
             * THE READ IS CARTRIDGE-ONLY for the reason src/pace.c
             * gives at its own $160 call: nothing in src/ models the
             * queue, and zero - what a stub would answer - is also what
             * the real service answers in a fixture, so a host test
             * would agree with a port that had the sentinel test
             * inverted. The sentinel branch itself is still host
             * testable, and diff_1101e sets D0 at the break to drive
             * the other one. */
            if (sis_snd_timer != -1) {
#ifdef __m68k__
                sis_snd_timer = (int16_t)bios_perform0(BIOS_THUNK_3F78);
#endif
            }

            sis_288f8();
            sis_ram_3e4 = 0u;
            sis_attract_page = 2;
            sis_chasetimer = 0x96u;

            if (a == 0 && b == 0) {
                sis_attract_step();
            }
        }
        break;
    }

    case 3:
        /* $11332: a level is finished. THE BOUND AT THE END IS
         * INCLUSIVE AND SIGNED: $113B6 compares 5 against the level with
         * bge, so a level of exactly 5 still takes $10504 and state 0,
         * and only 6 or more goes to state 6. */
        sis_15884();
        sis_snd_delay = -1;

        if (sis_level == 3u) {
            sis_sound_request(0x11);
        }

        sis_row_request[0] = 0u;
        sis_scroll_armed[0] = 0u;
        sis_scroll_step[0] = 0u;
        sis_frame_latch = 1u;
        sis_heartbeat[0]++;
        sis_level = (uint16_t)(sis_level + 1u);
        sis_bonus_show();
        sis_palcyc_pre = (int8_t)0xFF;
        sis_frame_wait();
        sis_palette_clear();
        sis_tiles_clear_cols();
        sis_text_init();
        sis_alpha_clear(0);
        sis_mob_reset();

        if ((int16_t)sis_level <= 5) {
            sis_round_start();
            sis_master = 0;
        } else {
            sis_master = 6;
        }
        break;

    case 4: {
        /* $111C2: the saved byte is this arm's alone. */
        const int8_t held = (int8_t)sis_scroll_armed[0];

        sis_scroll_armed[0] = 0u;
        sis_frame_latch = 1u;
        sis_frame_wait();
        sis_round_over();

        if (sis_master != 0) {
            sis_master = 2;
            sis_palcyc_pre = (int8_t)0xFF;
        } else {
            sis_scroll_armed[0] = (uint8_t)held;
        }
        break;
    }

    case 5:
        /* $11070: the cold boot. Two cues, the screen down, then the
         * jingle that depends on how many slots are in play. */
        sis_slots[0].timer.sixths = -1;
        sis_sound_request(2);
        sis_sound_request(0);
        sis_attract_count[0] = 0u;
        sis_screen_blank();

        if (sis_nslots == 1u) {
            sis_sound_request(0x62);
        } else {
            sis_sound_request(0x63);
        }

        sis_level = (uint16_t)(int16_t)(int8_t)at_b(SIS_STARTLEVEL_ADDR);
        sis_game_start();
        sis_level_enter();
        sis_round_start();
        sis_master = 0;
        break;

    case 6:
        /* $113D0: the game is over. */
        sis_row_request[0] = 0u;
        sis_scroll_armed[0] = 0u;
        sis_scroll_step[0] = 0u;
        sis_tiles_clear();
        sis_lvlpal_load(0);
        sis_sound_request(0x1B);
        sis_ram_3e8[0] = 0u;
        sis_final_tally();
        sis_frame_hold(0xB4);
        sis_attract_count[0] = 0u;
        sis_master = 2;
        break;

    default:
        /* $11422: out of range, and nothing happens. */
        break;
    }
}
