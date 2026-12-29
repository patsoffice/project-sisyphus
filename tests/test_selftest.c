/* Host groups for $1ACE0, the cartridge ROM self-test.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "memmap.h"
#include "romcall.h" /* the prototype for the stub below */
#include "selftest.h"
#include "sysctl.h"

/* The window's last byte is $081FFF, so the image has to reach past it.
 * Nothing below $080000 is touched by this routine. */
#define IMAGE_LEN 0x82000
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* WHAT THE HOST CAN PIN THAT THE BOARD CANNOT. sis_bank_read does not
 * switch banks off the board - it is two reads - so all four passes see
 * the same staged bytes and the total is always four times one pass.
 * That is the lever: the ranges can be chosen, which the real window
 * never allows, and 251 is not a multiple of four, so a correct port
 * CANNOT answer 1 here however the window is staged. A port that summed
 * one pass instead of four can, which is group B.
 *
 * The sum itself, against the real banks, is diff_1ace0's J2. */

/* ARRIVES WITH src/sysctl.c AND IS NEVER REACHED. $1ACE0 selects a
 * bank through sis_bank_read, which is its own routine; sis_bank_select
 * is the other one, and nothing here calls it. An abort is the honest
 * body: a zero stub would let a port start calling it unnoticed. */
void sis_rom_2ff40(int16_t sel)
{
    (void)sel;
    assert(0 && "the self-test does not use sis_bank_select");
}

static unsigned pets;

static void count_pet(void)
{
    pets++;
}

int main(void)
{
    sis_host_image = image;

    /* THE HOOK STAYS INSTALLED FOR EVERY GROUP, and not only to count:
     * sis_watchdog_pet writes SIS_WATCHDOG_ADDR, which is $880000 and
     * far past this image, and the hook returns before that write. An
     * image big enough to hold it would be nine megabytes for two
     * bytes nothing here reads. */
    sis_watchdog_hook = count_pet;

    /* ---- A: the two ranges and the pass count ----------------------- */
    {
        /* A1: one pet per byte summed, so the count IS the bounds and
         * the number of passes at once: 4 * ((124 - 4) + (8192 - 228)).
         * Widening either range, dropping the gap, or losing a pass
         * moves this number. */
        memset(image, 0, sizeof image);
        pets = 0;
        (void)sis_board_selftest();
        assert(pets == 4u * (120u + 7964u));
        assert(pets == 32336u);
    }

    /* ---- B: four passes, not one ------------------------------------ */
    {
        /* B1: one pass over this staging sums to 251, which is the
         * constant the routine tests for. Four passes give 1004, whose
         * low byte is 236, so the answer must be 0. A port that
         * accumulated a single pass would answer 1 here - and nothing
         * on the board can tell those apart, because the real window
         * cannot be staged. */
        memset(image, 0, sizeof image);
        image[SIS_SLAP_WINDOW_ADDR + 4u] = 251u;
        assert(sis_board_selftest() == 0);

        /* B2: and the gap is not read. $08007C-$0800E3 is poisoned
         * with the value that would make a gap-reading port's total
         * land somewhere else entirely; the answer is still 0, and A1
         * is what proves no extra bytes were visited. */
        memset(&image[SIS_SLAP_WINDOW_ADDR + 0x7Cu], 0xFF, 0x68u);
        assert(sis_board_selftest() == 0);
    }

    /* ---- C: the verdict's constant ---------------------------------- */
    {
        /* C1: a total of zero is not $FB either, so an empty window
         * answers 0. This is the case the board can never show, since
         * its banks are what they are. */
        memset(image, 0, sizeof image);
        assert(sis_board_selftest() == 0);
    }

    printf("test_selftest: all groups passed\n");
    return 0;
}
