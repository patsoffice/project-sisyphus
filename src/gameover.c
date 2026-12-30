/* $18A88, THE GAME-OVER PAGE, IN ITS OWN UNIT.
 *
 * NOT APPENDED TO src/score.c, WHERE ITS NEIGHBORS LIVE, and the
 * reason is measured rather than stylistic. Putting it there
 * recompiled that unit and the boot took an address error at frame
 * 327, inside sis_tsearch, reading $818B9 in the Slapstic window,
 * with this routine never once entered: 330 attract frames reach no
 * game-over screen. The baseline took no exception at all.
 *
 * THAT IS THE HAZARD src/slapstic.h ALREADY RECORDS, which cost that
 * file its own existence for the same reason and at almost the same
 * frame. sis_irq_mask's `noinline` note in src/sysctl.c has the
 * mechanism: the semantics are identical in every variant, so what a
 * recompile changes is WHICH CYCLE the unmask lands on, and something
 * in the VBLANK path mishandles an interrupt taken there. The fault
 * surfaces in whoever is running, which is why it reads as a Slapstic
 * problem and why sis_tsearch is named twice over without being at
 * fault either time. The real bug is project-sisyphus-mgd4.
 *
 * SO THE UNIT BOUNDARY IS A FIX AND MUST NOT BE TIDIED AWAY. Merging
 * this back into score.c brings the fault back; the check that says
 * so is tests/phosphor/diff_11ad8.rhai, whose j4 boots 330 frames and
 * asserts a clean board, and it fails on the merge with no reference
 * to $18A88 anywhere in it. */
#include "gameover.h"

#include "attract.h"       /* sis_attract_spawn, the drifting marbles */
#include "bios.h"          /* bios_stage_blit and the two entry ids */
#include "cpuops.h"        /* muls_w, for the thousands */
#include "display_alpha.h" /* sis_alpha_clear, the text layer */
#include "membus.h"        /* at_b, at_putb and at_u32 */
#include "memmap.h"
#include "pace.h"          /* sis_frame_hold, the drain's two frames */
#include "players.h"
#include "recmap.h"
#include "textdesc.h"
#include "score.h"         /* sis_num_print, sis_glyph_print, sis_score_add */
#include "text.h"          /* sis_print_string, the side label */

/* The four descriptor chains this page blits, one record each in the
 * stage. Separate objects rather than one, because a host vector that
 * cannot tell the body from the heading can only assert that four
 * blits happened.
 *
 * Host only, like the other eleven: see bios.h. On the cartridge
 * bios_stage_blit drops the stage before it is evaluated, so this page
 * costs the board no RAM at all. */
#ifndef __m68k__
static struct bios_blit gameover_congrats;
static struct bios_blit gameover_body;
static struct bios_blit gameover_final;
static struct bios_blit gameover_label;
#endif

/* $18A88, tagged for tools/audit.py (FUN_00018a88).
 *
 * THE GAME IS OVER, AND THIS PAYS THE BONUS OUT. gamestate.c reaches
 * it from $113D0's `case 6`, once, with every level behind the
 * player, and the strings settle what screen it is: 'CONGRATULATIONS!'
 * at the top, 'YOU HAVE COMPLETED' and 'THE ULTIMATE RACE!' under it,
 * 'FINAL' and 'SCORE:' at the foot. Both players.h and this routine's
 * differential used to call it the end-of-LEVEL screen, which it is
 * not; $118D2, sis_bonus_show above, is the per-level one.
 *
 * WHAT IT SPENDS IS THE CLOCK AND THE LOSSES, and the differential
 * used to call them the score and the play count. +$6A is the level
 * clock in seconds, which $19348 also pays three of per squashed
 * level 5 creature, and +$D2 counts the times this marble was lost
 * and rebuilt, by a fall through $13ADE or by being eaten through
 * $13D38. The actual score is +$BC, which this screen pays INTO:
 *
 *     bonus = secs * 1000 + 20000 - losses * 1000
 *
 * CLAMPED FIRST, THE CLOCK AT 99 AND THE LOSSES AT 20, so the
 * deduction can never exceed the allowance it comes out of and the
 * bonus is always a multiple of 1000. That is why draining it 250 at
 * a time always lands exactly on zero: a short last step would need a
 * bonus that is not a multiple of 250, and no staging can produce
 * one.
 *
 * TWO ATTRIBUTES, SWAPPED BY THE SLOT'S OWN INDEX rather than chosen
 * by it. One is $1000 when +$19 is clear and $1400 when it is set,
 * the other is the opposite, and every call below takes one or the
 * other. The side label's page is picked by the LOOP COUNTER instead,
 * which is not the same thing: nothing makes a slot's index agree
 * with its position in the walk.
 *
 * THE HEARTBEAT IS BUMPED FOUR TIMES PER PLAYER, once before the walk
 * and three inside, which is what keeps $28788's deadman from firing
 * through a tally that takes several seconds of held frames.
 *
 * THE BLITS GO THROUGH TWO DIFFERENT BIOS SERVICES, and bios.c is
 * emphatic about the cost of confusing an entry id with its thunk:
 * the body is BIOS_BLIT_WORDS ($2572, called at $142) and the three
 * headings are BIOS_BLIT_GLYPH ($3520, called at $200). Naming a
 * thunk here would stage every request and perform none of them,
 * silently, with video RAM at $A03000 outside everything the effects
 * oracle compares.
 *
 * NO BOARD ROW, FOR THE REASON THE SIBLING ALREADY GIVES AT $118D2.
 * This holds ninety frames at the foot and two more per 250 paid, so
 * the effects oracle drops every probe as crossed and a cycle count
 * would be the hold rather than the code. Two further things would
 * stop a row anyway: $18A88 is on the census's list of eleven that no
 * recording enters, and its one call site sits inside $1101E, which is
 * substituted, so the patched entry here is never executed and a
 * `port` row would fail outright. diff_18a88.rhai is the check - seven
 * vectors, planting the call rather than waiting for a game to arrive
 * at it. */
void sis_final_tally(void)
{
    struct sis_player_rec *p = &sis_slots[0];
    const int16_t count = (int16_t)sis_nslots;
    int8_t i;

    sis_attract_spawn(0x1C, -1);
    sis_heartbeat[0]++;

    for (i = 0; (int16_t)i != count; i = (int8_t)(i + 1), p++) {
        uint16_t attr_a;
        uint16_t attr_b;
        int32_t bonus;
        int16_t secs;
        int16_t losses;

        if (p->status != 3u) {
            continue;
        }

        /* +4 INTO sis_ram_654, NOT A CELL OF ITS OWN. $400658 is the
         * third of the three bytes $10456 clears two apart at $104EC,
         * $104F2 and $104F8, and the span ends at $40065A where
         * sis_tsearch_bounds begins. Reaching it by offset says that
         * out loud; a separate cell over one byte of a named span
         * would give the block two bases, which is how a fixture
         * picks the wrong one. */
        at_putb(SIS_RAM_654_ADDR + 4u,
                (uint8_t)(at_b(SIS_RAM_654_ADDR + 4u) + 1u));
        sis_alpha_clear(0);
        sis_heartbeat[0]++;

        attr_a = (p->index == 0u) ? 0x1000u : 0x1400u;
        attr_b = (p->index == 0u) ? 0x1400u : 0x1000u;

        bios_stage_blit(&gameover_congrats, BIOS_BLIT_GLYPH,
                        SIS_OFF(&sis_gameover_desc[8]), attr_a);
        bios_stage_blit(&gameover_body, BIOS_BLIT_WORDS,
                        SIS_OFF(&sis_gameover_desc[0]), attr_b);

        if (count == 2) {
            sis_print_string(at_u32(SIS_SIDELABEL_ADDR
                                    + (uint32_t)((int16_t)i * 4)),
                             0x0C, 5, (i == 0) ? 0x2000 : 0x2400);
        }

        secs = p->timer.secs;
        if (secs > 99) {
            secs = 99;
        }
        sis_num_print(secs, 1, 0x0A, 0x0F, 2, (int32_t)attr_a);
        sis_num_print(muls_w(secs, 1000), 0, 0x21, 0x0F, 5, (int32_t)attr_b);
        sis_heartbeat[0]++;

        losses = (int16_t)p->losses;
        if (losses > 0x14) {
            losses = 0x14;
        }
        sis_num_print(losses, 0, 0x0C, 0x11, 2, (int32_t)attr_a);
        sis_num_print(muls_w(losses, 1000), 0, 0x21, 0x11, 5,
                      (int32_t)attr_b);

        bonus = muls_w(secs, 1000) + 20000 - muls_w(losses, 1000);
        sis_num_print(bonus, 0, 0x20, 0x13, 6, (int32_t)attr_b);
        sis_heartbeat[0]++;

        bios_stage_blit(&gameover_final, BIOS_BLIT_GLYPH,
                        SIS_OFF(&sis_gameover_desc[6]), attr_a);
        bios_stage_blit(&gameover_label, BIOS_BLIT_GLYPH,
                        SIS_OFF(&sis_gameover_desc[7]), attr_a);

        /* THE CREDIT IS THE FULL 250 ON EVERY STEP, the last one
         * included, and the subtraction happens first. The glyph line
         * reads the score back AFTER the credit, so it shows the
         * total the step just produced. */
        while (bonus > 0) {
            bonus -= 250;
            sis_score_add(p, 250);
            sis_num_print(bonus, 0, 0x20, 0x13, 6, (int32_t)attr_b);
            sis_glyph_print((int32_t)p->score, 0, 0x17, 0x18, 7,
                            (int32_t)attr_a);
            sis_frame_hold(2);
        }

        sis_frame_hold(0x5A);
    }
}
