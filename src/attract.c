/* The attract screens' drifting marbles: $18CD2, which spawns them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "gamestate.h"
#include "attract.h"

#include "attractseq.h"  /* sis_attract_step, $11452 */

#include "display_mob.h"
#include "memmap.h"
#include "recmap.h"
#include "boot.h"    /* sis_boot_screen, the loop's screen helper */
#include "display_list.h"  /* sis_display_build */
#include "pace.h"    /* sis_frame_wait, twice a pass */
#include "rng.h"
#include "sndcue.h"  /* sis_sound_request, whose answer it reads */
#include "romcall.h"

/* $18CD2, tagged for tools/audit.py (FUN_00018cd2).
 *
 * SPAWN THE DRIFTING MARBLES. Two long arguments, each read
 * as its LOW BYTE: $18CD6 takes (0x1B,SP) and $18CDA takes (0x1F,SP),
 * which with 20 bytes of registers pushed are the last bytes of the two
 * longs the caller put at (4,SP) and (8,SP).
 *
 * THE KIND BYTE IS A THREE-WAY SWITCH AND THE ORDER OF THE TESTS IS THE
 * WHOLE OF IT. $18CE4 compares against $FF before the loop, and $18D64
 * tests the sign inside it:
 *
 *   - $FF: clear the scene first ($26CFA), then give each object one of
 *     EIGHT kinds at random;
 *   - any other negative: no clear, and one of TWO kinds at random;
 *   - zero or positive: no clear, and that kind for every object.
 *
 * So $FF is not simply "negative with a different bound". It is the
 * only value that calls $26CFA at all, and a port that folded the two
 * negative arms together would spawn into whatever the last scene left
 * behind.
 *
 * EVERY POSITION IS RANDOM AND EVERY FIELD IS BOUNDED DIFFERENTLY.
 * $13A98 returns a value below the bound it is handed, and the four
 * calls here hand it $100, $80, $60 and $60. The x bound is also the
 * only one MASKED afterwards ($18D04's `andi.l #$FF`), which is dead
 * arithmetic against a bound of $100 and is kept because the ROM's
 * instruction is what this transcribes.
 *
 * THE VELOCITIES ARE PUSHED OFF ZERO BY A WHOLE UNIT, and in the
 * direction they already point: $18D34's `bge` adds $10 and the other
 * arm subtracts it. A random in [0,$60) less $30 is in [-$30,$30), so
 * without that step an object could be given a velocity of nearly zero
 * and would sit still. Signing it the other way would pull every slow
 * object through zero and reverse it. */
void sis_attract_spawn(int32_t count, int32_t kind)
{
    struct sis_attract_marble *b = sis_attract_all();
    int8_t n = (int8_t)count;
    int8_t k = (int8_t)kind;
    int8_t i;

    /* $18CE4-$18CEA. Before the loop, and only for $FF. */
    if (k == (int8_t)0xFF) {
        sis_attract_palettes();
    }

    for (i = 0; i != n; i++) {
        int16_t v;

        /* $18CFC-$18D10. */
        b->x = (int16_t)(((sis_rand(0x100) & 0xFF) + 0x24) * 0x10);

        /* $18D12-$18D1E. */
        b->y = (int16_t)((sis_rand(0x80) + 0x30) * 0x10);

        /* $18D22-$18D44. */
        v = (int16_t)(sis_rand(0x60) - 0x30);
        b->dx = (int16_t)(v < 0 ? v - 0x10 : v + 0x10);

        /* $18D44-$18D64. */
        v = (int16_t)(sis_rand(0x60) - 0x30);
        b->dy = (int16_t)(v < 0 ? v - 0x10 : v + 0x10);

        /* $18D64-$18D90. */
        if (k < 0) {
            v = (int16_t)sis_rand(k == (int8_t)0xFF ? 8 : 2);
        } else {
            v = (int16_t)k;
        }

        /* $18D92-$18D9A. */
        b->kind = (int16_t)((uint16_t)v << 11);

        /* $18D9E-$18DAA. TYPE $2C, and the index is the loop counter
         * sign-extended from a byte, so a count above 127 would hand
         * the list a negative index. */
        sis_mob_add(0x2C, (int32_t)(int16_t)i);

        b++;
    }

    /* $18DBE. The count last, after every record is written: a reader
     * that saw it early would walk records not yet filled in. */
    sis_attract_count[0] = (uint8_t)n;
}

/* $18DCA, tagged for tools/audit.py (FUN_00018dca).
 *
 * ADVANCE THE DRIFTING MARBLES, which sis_attract_spawn above laid
 * out: the same five words on the same stride of ten, bounded by the
 * same sis_attract_count, read back once a frame from the vblank
 * service in src/pace.c.
 *
 * ONE CANDIDATE, TWO BOUNCES, ONE COMMIT. The candidate is the
 * position plus the velocity; its pixel form is the candidate shifted
 * right by four, which is `asr.w` and so signed. Each axis flips its
 * velocity when the candidate leaves the window AND the velocity is
 * still carrying it further out, and the position is written back
 * only when the candidate is inside on BOTH axes.
 *
 * THE WINDOW IS 8 TO $148 ACROSS AND 0 TO $E0 DOWN, inclusive at
 * every edge: $18E3E and $18E44 are `bgt`, $18E48 is `blt` and
 * $18E4E is `bgt`, so a candidate exactly on a bound commits.
 *
 * A BOUNCING FRAME DOES NOT MOVE, and this is the part a port gets
 * wrong. The commit test runs AFTER the negations but reads the
 * candidate computed from the ORIGINAL velocity, so a marble that
 * turns stays where it was for that frame and only its velocity
 * changes. Committing first, or recomputing the candidate after
 * negating, walks it into the wall instead.
 *
 * THE SIGN TEST IS WHAT STOPS A BOUNCE REPEATING. A marble already
 * heading back inside is left alone even while its candidate is still
 * outside, which it has to be: without that test the velocity would
 * flip every frame and the marble would sit on the boundary. */
void sis_attract_advance(void)
{
    struct sis_attract_marble *b = sis_attract_all();
    uint8_t i;

    for (i = 0; i != sis_attract_count[0]; i++) {
        const int16_t cx = (int16_t)(b->x + b->dx);
        const int16_t cy = (int16_t)(b->y + b->dy);
        const int16_t px = (int16_t)(cx >> 4);
        const int16_t py = (int16_t)(cy >> 4);

        if ((px < 8 && b->dx < 0) || (px > 0x148 && b->dx > 0)) {
            b->dx = (int16_t)-b->dx;
        }

        if ((py < 0 && b->dy < 0) || (py > 0xE0 && b->dy > 0)) {
            b->dy = (int16_t)-b->dy;
        }

        if (px >= 8 && px <= 0x148 && py >= 0 && py <= 0xE0) {
            b->x = cx;
            b->y = cy;
        }

        b++;
    }
}

/* $26CFA, tagged for tools/audit.py (FUN_00026cfa).
 *
 * REPAINT THE EIGHT MARBLE PALETTES, which is what $18CD2's kind of
 * $FF asks for before it spawns: the marbles are drawn in eight
 * colorings and this chooses them afresh, so two consecutive scenes
 * are not the same picture.
 *
 * FIVE COLORS A BANK AND THE FIRST TWO ARE FIXED. $26D2E and $26D32
 * write $AFFF and $CFC0 as literals and the last three come from the
 * table; $26D3C then steps the cursor by $16, which with the ten bytes
 * just written is the 32-byte stride of a bank.
 *
 * THE DESTINATION IS THE COLOR RAM, $B00202, and the offset is what
 * says which banks: $202 is word 257 of sis_palette, which is color 1
 * of bank 16, so this paints colors 1 through 5 of banks 16 to 23 and
 * never touches a color 0.
 *
 * ONE COIN FLIP A BANK. $26D26 tests the random's answer as a LONG,
 * which here is the same question as testing the word: the bound is 2,
 * so the answer is 0 or 1 and $13A98's own path leaves the high half
 * of D0 clear for any bound that small.
 *
 * THE TWO SETS OF BANKS 0 AND 1 ARE IDENTICAL in Atari's table, so the
 * flip is invisible on those two and visible on the other six. A port
 * that never flipped would still paint banks 0 and 1 correctly, which
 * is what a row covering only the first bank would miss.
 */
void sis_attract_palettes(void)
{
    uint8_t i;

    for (i = 0; i != SIS_SCENEPAL_BANKS; i++) {
        uint32_t at = SIS_PALETTE_ADDR + SIS_SCENEPAL_AT
                      + (uint32_t)i * SIS_SCENEPAL_STRIDE;
        const uint16_t *set = sis_scenepal[i][sis_rand(2) != 0 ? 1 : 0];
        uint8_t w;

        at_put16(at, SIS_SCENEPAL_FIXED0);
        at_put16(at + 2u, SIS_SCENEPAL_FIXED1);
        for (w = 0; w != SIS_SCENEPAL_WORDS; w++) {
            at_put16(at + 4u + (uint32_t)w * 2u, set[w]);
        }
    }
}

/* $117B2's two halves; sis_main_loop below carries the tag.
 *
 * THE CARTRIDGE'S TOP LEVEL, and it never returns. A prologue clears
 * three bytes, runs the cold boot, arms two state words, and calls
 * $11452; then a body runs forever.
 *
 * IT IS THREE FUNCTIONS HERE AND ONE ROUTINE ON THE BOARD, which is
 * the only concession the port makes to its shape: a C function that
 * never returns can be entered by a test but never left, so the
 * prologue and one pass of the body are each callable on their own and
 * sis_main_loop is what the entry patch reaches.
 *
 * AND NO ab_sub, ab_cycles OR EFFECTS ROW IS POSSIBLE. All three plant
 * a call and wait for it to come back; this one does not come back, so
 * there is no row to write and no ratio to measure. The board check is
 * tests/phosphor/diff_117b2.rhai alone, which is why it carries eleven
 * vectors rather than a window: both halves are entered by symbol and
 * every branch is reached deliberately.
 *
 * THREE COUNTDOWNS AND NO TWO OF THEM THE SAME. The sound delay is a
 * WORD tested before and after, so a value already negative is left
 * alone and the step onto -1 is what raises cue $13. The attract byte
 * is tested first and its arms are different code: zero runs the coin
 * path, nonzero counts down and bumps the pass count on the step that
 * lands it on zero. The suppression word calls the screen helper only
 * on the step onto zero, not on every step.
 *
 * THE PASS COUNT IS COMPARED SIGNED AGAINST 8 WITH A `ble`, so 8 does
 * not trip it and 9 does.
 *
 * THE FRAME WAIT RUNS TWICE WHEN THE TICK IS CLEAR and once when it is
 * set, with sis_frame_latch written between the two either way. The
 * body clears the tick itself at the top, so the only thing that can
 * set it before the test is the VBLANK handler. */
void sis_main_boot(void)
{
    sis_deadman_stall = 0;
    sis_heartbeat[2] = 0;
    sis_heartbeat[0] = 0;

    sis_boot_init();

    sis_master = 1;
    sis_ram_3e4 = 0;
    sis_level = 1;
    sis_attract_page = 0;

    sis_attract_step();
}

void sis_main_frame(void)
{
    sis_heartbeat[0]++;
    sis_tick[0] = 0;
    sis_slip = 0;

    sis_game_step();

    /* THE DELAY IS SIGNED AND TESTED TWICE. $1181E's `tst.w` and
     * $11824's second one bracket the decrement, so -1 going in stays
     * -1 and 0 going in is what raises the cue. */
    if (sis_snd_delay >= 0) {
        sis_snd_delay = (int16_t)(sis_snd_delay - 1);
        if (sis_snd_delay < 0) {
            sis_sound_request(0x13);
            sis_snd_once = (uint8_t)(sis_snd_once | 4u);
        }
    }

    if (sis_ram_3b2[0] == 0u) {
        /* THE COIN PATH, gated on the low three bits of sis_ram_010
         * as a LONG, and then on the cue's own answer: $158AC gives 0
         * when sound is suppressed or the driver never freed up, and
         * 1 when the latch took the word. */
        if ((sis_ram_010 & 7u) == 0u) {
            if (sis_sound_request(7) != 0)
                sis_ram_3b2[0] = 4;
            else
                sis_ram_3b4[0]++;
        }
    } else {
        sis_ram_3b2[0]--;
        if (sis_ram_3b2[0] == 0u)
            sis_ram_3b4[0]++;
    }

    if ((int8_t)sis_ram_3b4[0] > 8) {
        sis_boot_screen();
        sis_ram_3b2[0] = 0;
        sis_ram_3b4[0] = 0;
    }

    if (sis_snd_disable != 0u) {
        sis_snd_disable = (uint16_t)(sis_snd_disable - 1u);
        if (sis_snd_disable == 0u)
            sis_boot_screen();
    }

    sis_rand(0x100);
    sis_display_build();

    if (sis_tick[0] == 0u)
        sis_frame_wait();

    sis_frame_latch = 1;
    sis_frame_wait();
}

/* $117B2, tagged for tools/audit.py (FUN_000117b2). */
void sis_main_loop(void)
{
    sis_main_boot();

    for (;;)
        sis_main_frame();
}
