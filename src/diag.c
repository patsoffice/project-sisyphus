/* The operator menu's diagnostic screens.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdint.h>

#include "bios.h"
#include "diag.h"
#include "display_alpha.h"
#include "display_mob.h"
#include "membus.h"
#include "memmap.h"
#include "palette.h"
#include "input.h"
#include "setup.h"
#include "speed.h"
#include "trackball.h"
#include "textdesc.h"

#ifndef __m68k__ /* host witnesses only: see bios.h */
static struct bios_blit paltest_title;
static struct bios_blit paltest_prompt;
static struct bios_blit obscure_title;
static struct bios_blit obscure_prompt;
#endif

/* $1A286, tagged for tools/audit.py (FUN_0001a286).
 *
 * THE COLOR PALETTE TEST SCREEN. The two strings name it: $238F0 is
 * "COLOR PALETTE TEST" and $23904 is "Press PLAYER 1 START", reached
 * through the +2 pointers of the descriptors this blits. It clears the
 * alpha layer, loads the palette, paints those two lines, waits a
 * frame, and then fills one motion-object bank with eight swatches and
 * holds until the button goes down.
 *
 * THE EIGHT OBJECTS ARE SWATCHES, which is what makes this a palette
 * test rather than a sprite test: the attribute stream steps $800 an
 * object while y stays at $1401, so the eight differ in their PALETTE
 * BANK and in nothing else. The four playfield words do the same thing
 * in the pen field, stepping $1000 on a stride of 8.
 *
 * THE SEQUENCE STREAM'S LAST ENTRY REPEATS 7 AND THAT IS THE
 * TERMINATOR, not an off-by-one: a mob entry whose sequence word
 * points at itself ends the list, which is the rule $26E14 stops on
 * and which sis_mobram's own note records from a live read. The ROM
 * spells all 36 words out as immediates; the four progressions here
 * reproduce them exactly.
 *
 * BOTH SPINS READ THROUGH THE LIVE ACCESSORS and must. Bit 0 of
 * sis_inport is the button and sis_bios_ticks is bumped by the VBLANK
 * handler, so with the plain accessors each wait is one load and then
 * `bra` for ever. The entry spin holds while the bit is CLEAR and the
 * tail returns when it is, so an idle board - where the bit is set -
 * falls straight into the body and never leaves the tail.
 *
 * ATARI REACHES THIS THROUGH SLOT $1003C and nothing in the cartridge
 * calls it, so diff_1a286 plants the entry rather than staging a
 * caller. The BIOS guards that call with `cmpi.w #$4EF9` on the slot,
 * exactly as it guards the self-test hook. */
void sis_paltest_screen(void)
{
    struct sis_mobbank *const banks =
        SIS_AS(struct sis_mobbank, SIS_MOBRAM_ADDR);
    struct sis_mobbank *const bank = &banks[0];
    uint32_t tick;

    /* $1A28E: hold while the button is still down. */
    while ((at_b_live(SIS_INPORT_ADDR) & 1u) == 0u) {
    }

    sis_alpha_clear(0);
    sis_palette_scatter();

    bios_stage_blit(&paltest_title, BIOS_BLIT_WORDS,
                    SIS_OFF(&sis_paltest_desc[0]), 0x2000u);
    bios_stage_blit(&paltest_prompt, BIOS_BLIT_WORDS,
                    SIS_OFF(sis_pressstart_desc), 0x2000u);

    /* $1A2C6: both cells arrive through BIOS pointers at $1D8 and
     * $1DC, which hold these two addresses rather than code.
     *
     * A WORD AT EACH, AND THE WIDTH IS THE ROUTINE'S, NOT THE CELL'S.
     * $1A2D4 and $1A2D6 are `move.w D0w,(A0)` and `move.w D0w,(A1)`
     * through those pointers, so each store covers the byte cell AND
     * the byte after it. The cells really are bytes: $1054E writes
     * sis_scroll_armed with `move.b` and $14128 tests it with
     * `tst.b`. $400009 and $40000B have NO xrefs at all, so they are
     * pad this word clears and nothing reads.
     *
     * Writing sis_scroll_armed[0] instead leaves that pad dirty,
     * which diff_1a286 catches: it pokes $5A5A over both words and
     * reads them back as words. Atari zeroes them, so we do too. */
    at_put16(SIS_SCROLL_ARMED_ADDR, 0u);
    at_put16(SIS_SCROLL_STEP_ADDR, 0u);

    /* $1A2D8: one frame, sampled before the stack is cleaned. */
    tick = at_u32_live(SIS_BIOS_TICKS_ADDR);
    while (at_u32_live(SIS_BIOS_TICKS_ADDR) == tick) {
    }

    at_put16(SIS_VREG_BANK_ADDR, 0u);

    for (int16_t i = 0; i < 8; i++) {
        bank->y[i] = 0x1401u;
        bank->attr[i] = (uint16_t)(0x800u * (uint32_t)i + 1u);
        bank->x[i] = (uint16_t)(0x400u + 0x200u * (uint32_t)i);
        bank->seq[i] = (uint16_t)(i < 7 ? i + 1 : 7);
    }

    for (int16_t j = 0; j < 4; j++) {
        at_put16(SIS_PLAYFIELD_ADDR + 0xA20u + (uint32_t)j * 8u,
                 (uint16_t)(0x1000u * (uint32_t)j + 0x10u));
    }

    /* $1A408: hold until the button goes down, a frame at a time. */
    while ((at_b_live(SIS_INPORT_ADDR) & 1u) != 0u) {
        tick = at_u32_live(SIS_BIOS_TICKS_ADDR);
        while (at_u32_live(SIS_BIOS_TICKS_ADDR) == tick) {
        }
    }
}

/* $19FF4, tagged for tools/audit.py (FUN_00019ff4).
 *
 * THE MOTION OBJECT OBSCURING TEST, the operator screen next door to
 * the palette test above. Its title is one blit and two lines: $22A3E
 * holds 'MOTION  OBJECT' and CHAINS to $22A4A, 'OBSCURING TEST',
 * through the link byte at +6 and the pointer at +8, so the blitter
 * draws both from a single descriptor. The pair is sis_mobtest, split
 * out of sis_creditdesc once it was clear it sat in that ten-record
 * block by stride alone and the credits page never reaches it.
 *
 * SEVEN OBJECTS, TWO OF THEM STEERABLE. Entries 0 and 1 take their
 * position from x and y below; entries 2 to 6 are fixed bars at
 * attribute $04E0. Moving the pair over the bars is the whole test,
 * which is what makes this an OBSCURING test rather than a palette
 * one. Entry 6's sequence word points at itself and ends the list, the
 * same terminator sis_paltest_screen writes above.
 *
 * THE STEERING WORD IS sis_yscroll, WHICH IS NOT A SCROLL HERE. $1A166
 * reads it through BIOS pointer $1E0, and the BIOS fills it from the
 * cartridge's own panel routine: $BC2 calls slot $10042, then $BC8
 * does `not.w D0` and `andi.w #$F002,D0` and stores that. Those are
 * bits 15, 14, 13 and 12 - exactly the four tested here - so the cell
 * carries SWITCH STATE for as long as the operator menu is up. Its own
 * note describes only the game's use of it.
 *
 * ONE CLAMP A FRAME, which is the ROM's shape and not a simplification
 * to tidy away: each bound that fires restarts the loop rather than
 * falling through to the next test, so a frame that clamps x never
 * checks y. Nothing can be out of range by more than one step, so the
 * next frame catches it.
 *
 * ATARI REACHES THIS THROUGH SLOT $10036, guarded by the same
 * `cmpi.w #$4EF9` as the other two hooks. */
void sis_obscure_screen(void)
{
    struct sis_mobbank *const banks =
        SIS_AS(struct sis_mobbank, SIS_MOBRAM_ADDR);
    struct sis_mobbank *const bank = &banks[0];
    int16_t x = 0x80;
    int16_t y = 0x80;

    /* $19FF8: hold while the button is still down. */
    while ((at_b_live(SIS_INPORT_ADDR) & 1u) == 0u) {
    }

    sis_alpha_clear(0);
    sis_round_reset();

    bios_stage_blit(&obscure_title, BIOS_BLIT_WORDS,
                    SIS_OFF(&sis_mobtest[0]), 0x2000u);
    bios_stage_blit(&obscure_prompt, BIOS_BLIT_WORDS,
                    SIS_OFF(sis_pressstart_desc), 0x2000u);

    /* Words again, for the reason the clear above gives. */
    at_put16(SIS_SCROLL_STEP_ADDR, 0u);
    at_put16(SIS_SCROLL_ARMED_ADDR, 0u);

    for (;;) {
        uint32_t tick;
        uint16_t sw;

        /* $1A04C: the button ends the test. */
        if ((at_b_live(SIS_INPORT_ADDR) & 1u) == 0u) {
            return;
        }

        tick = at_u32_live(SIS_BIOS_TICKS_ADDR);
        while (at_u32_live(SIS_BIOS_TICKS_ADDR) == tick) {
        }

        at_put16(SIS_VREG_BANK_ADDR, 0u);

        /* $1A06C: the steerable pair, eight apart. */
        bank->x[0] = (uint16_t)((int32_t)(x - 8) << 5);
        bank->y[0] = (uint16_t)(((uint16_t)(y << 5)) | 1u);
        bank->attr[0] = 1u;
        bank->seq[0] = 1u;

        bank->x[1] = (uint16_t)(x << 5);
        bank->y[1] = (uint16_t)(((uint16_t)(y << 5)) | 1u);
        bank->attr[1] = 3u;
        bank->seq[1] = 2u;

        /* $1A0C0: the five fixed bars they pass over. */
        bank->x[2] = 0x1000u;
        bank->y[2] = 0xFF05u;
        bank->attr[2] = 0x04E0u;
        bank->seq[2] = 3u;

        bank->x[3] = 0x1000u;
        bank->y[3] = 0x0505u;
        bank->attr[3] = 0x04E0u;
        bank->seq[3] = 4u;

        bank->x[4] = 0x9000u;
        bank->y[4] = 0x0B05u;
        bank->attr[4] = 0x04E0u;
        bank->seq[4] = 5u;

        bank->x[5] = 0x1000u;
        bank->y[5] = 0x1105u;
        bank->attr[5] = 0x04E0u;
        bank->seq[5] = 6u;

        bank->x[6] = 0x1000u;
        bank->y[6] = 0x1705u;
        bank->attr[6] = 0x04E0u;
        bank->seq[6] = 6u;

        /* $1A166: the switch word, through BIOS pointer $1E0. */
        sw = at_u16(SIS_YSCROLL_ADDR);

        if ((sw & 0x8000u) != 0u) {
            y++;
        } else if ((sw & 0x4000u) != 0u) {
            y--;
        }

        if ((sw & 0x2000u) != 0u) {
            x--;
        } else if ((sw & 0x1000u) != 0u) {
            x++;
        }

        /* $1A1A4: one bound a frame, each restarting the loop. */
        if (x < 8) {
            x = 8;
        } else if (x > 320) {
            x = 320;
        } else if (y < 16) {
            y = 16;
        } else if (y > 240) {
            y = 240;
        }
    }
}

/* The $40 clamp both accumulators take, twice each: the ROM does both
 * upper bounds and then both lower bounds rather than one word at a
 * time, which comes to the same thing because each bound is
 * independent and idempotent. */
static void diag_clamp(uint32_t cell)
{
    const int16_t v = (int16_t)at_u16(cell);

    if (v > 0x40) {
        at_put16(cell, 0x40u);
    } else if (v < -0x40) {
        at_put16(cell, (uint16_t)-0x40);
    }
}

/* And the $18 wrap, which CLEARS a flag bit when it fires. Bit `up`
 * answers a word over +$18 and `down` one under -$18.
 *
 * THE TWO WORDS DO NOT USE THE SAME BIT ORDER, which is the ROM's and
 * not a slip to tidy: $28548 and $28556 give the second word 15 for up
 * and 14 for down, while $28564 and $28572 give the first word 12 for
 * up and 13 for down. Up is the HIGHER bit of the pair for one and the
 * LOWER for the other. */
static uint16_t diag_wrap(uint32_t cell, uint16_t flags, uint16_t up,
                          uint16_t down)
{
    const int16_t v = (int16_t)at_u16(cell);

    if (v > 0x18) {
        at_put16(cell, (uint16_t)(v - 0x18));
        flags = (uint16_t)(flags & (uint16_t)~up);
    } else if (v < -0x18) {
        at_put16(cell, (uint16_t)(v + 0x18));
        flags = (uint16_t)(flags & (uint16_t)~down);
    }
    return flags;
}

/* $28468, tagged for tools/audit.py (FUN_00028468).
 *
 * THE OPERATOR MENU'S INPUT HANDLER, and the thing that steers the
 * screen above. The BIOS calls it at $BC2 through slot $10042, then
 * $BC8 does `not.w D0` and `andi.w #$F002,D0` and leaves the result in
 * sis_yscroll - so the four wrap bits this clears come back as the
 * four direction bits sis_obscure_screen tests. That is the whole
 * chain: trackball, to a diagonal, to a wrap, to a cursor step.
 *
 * ITS ACCUMULATORS ARE NOT ITS OWN. The two words are sis_gdelta_0 and
 * sis_gdelta_1, which $1CC62 writes as ground gradients during a
 * round, so the menu borrows the pair exactly as the BIOS borrows
 * sis_yscroll for the answer. Nothing here is a second use of a name;
 * they are second uses of the CELLS.
 *
 * THE DELTAS ARE ROTATED, NOT COPIED. With sis_effortpair +2 as a and
 * +0 as b, the first word moves by -(a+b) and the second by (a-b). The
 * negation at $284D2 sign-extends a to a long, negates the long and
 * then truncates, so the subtraction that follows is byte arithmetic
 * and wraps mod 256.
 *
 * THE SNAP IS A DOUBLING TEST ON BYTES. When one magnitude exceeds
 * twice the other the smaller side is zeroed, and $28518's `lsl.b #1`
 * means a magnitude past $80 doubles into a small number and the test
 * reads the other way round. That is the ROM's behavior, not a
 * rounding of it, and the compares at $2851A are unsigned.
 *
 * THE FLAG WORD IS CLEARED, NEVER SET. It starts $F003 and each thing
 * that happens clears a bit; a port that ORed them in would answer
 * $F003 for ever. BIT 15 IS SET IN THE SEED, so the word is NEGATIVE
 * as an int16 and $28576's `ext.l` carries that into the answer as
 * $FFFFF003. Both the old port's note and this routine's oracle row
 * claimed it "never goes negative", and objdump prints the seed as
 * -4093. */
int32_t sis_diag_input(void)
{
    uint16_t flags = 0xF003u;
    int8_t d1;
    int8_t d2;
    uint8_t m1;
    uint8_t m2;

    diag_clamp(SIS_GDELTA_0_ADDR);
    diag_clamp(SIS_GDELTA_1_ADDR);

    sis_switch_sample();

    /* $284AA: a bit CLEAR in the debounced state clears a flag bit. */
    if ((at_b(SIS_INPUTDBNC_ADDR + 2u) & 1u) == 0u) {
        flags = (uint16_t)(flags & 0xFFFEu);
    }
    if ((at_b(SIS_INPUTDBNC_ADDR + 2u) & 2u) == 0u) {
        flags = (uint16_t)(flags & 0xFFFDu);
    }

    sis_trackball_sample();
    sis_effort_pick();

    d1 = (int8_t)((uint8_t)(0u - at_b(SIS_EFFORTPAIR_ADDR + 2u))
                  - at_b(SIS_EFFORTPAIR_ADDR));
    d2 = (int8_t)(at_b(SIS_EFFORTPAIR_ADDR + 2u)
                  - at_b(SIS_EFFORTPAIR_ADDR));

    m1 = d1 < 0 ? (uint8_t)(0u - (uint8_t)d1) : (uint8_t)d1;
    m2 = d2 < 0 ? (uint8_t)(0u - (uint8_t)d2) : (uint8_t)d2;

    if (m1 > (uint8_t)(m2 * 2u) || m2 > (uint8_t)(m1 * 2u)) {
        if (m1 >= m2) {
            d2 = 0;
        } else {
            d1 = 0;
        }
    }

    at_put16(SIS_GDELTA_0_ADDR,
             (uint16_t)((int16_t)at_u16(SIS_GDELTA_0_ADDR) + d1));
    at_put16(SIS_GDELTA_1_ADDR,
             (uint16_t)((int16_t)at_u16(SIS_GDELTA_1_ADDR) + d2));

    flags = diag_wrap(SIS_GDELTA_1_ADDR, flags, 0x8000u, 0x4000u);
    flags = diag_wrap(SIS_GDELTA_0_ADDR, flags, 0x1000u, 0x2000u);

    return (int32_t)(int16_t)flags;
}
