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

#ifndef __m68k__ /* host witnesses only: see bios.h */
static struct bios_blit paltest_title;
static struct bios_blit paltest_prompt;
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
                    SIS_PALTEST_DESC_ADDR, 0x2000u);
    bios_stage_blit(&paltest_prompt, BIOS_BLIT_WORDS,
                    SIS_PRESSSTART_DESC_ADDR, 0x2000u);

    /* $1A2C6: both cells arrive through BIOS pointers at $1D8 and
     * $1DC, which hold these two addresses rather than code. */
    at_put16(SIS_RAM_006_ADDR + 2u, 0u);
    at_put16(SIS_RAM_006_ADDR + 4u, 0u);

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
