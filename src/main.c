/* Sisyphus cartridge entry point.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * First boot proves the pipeline: crt0 sets the stack, clears the
 * watchdog, zeroes .bss, and lands here. The main loop paces on the
 * VBLANK tick through sis_frame_wait, pets the watchdog, bumps the
 * frame counter, and exercises the ported bounded PRNG once per
 * frame with the result visible in last_rand. A Phosphor run that
 * shows the frame counter tracking vblank_count, last_rand changing
 * under 100, and no watchdog fire is a working cartridge.
 */
#include "board.h"
#include "frame.h"
#include "rand.h"

/* uint32_t, not long: long is 32 bits on the 68010 but
 * 64 on an x86-64 host, and the counter must wrap the
 * same way everywhere it is observed. */
volatile uint32_t vblank_count = 0;
volatile unsigned char tick_flag = 0;
volatile unsigned char frame_count = 0;
volatile unsigned short last_rand = 0;
/* Written by the crt0 trap park only; stays zero on a clean boot. */
volatile unsigned short trap_marker = 0;

#if !SIS_BOARD_WIRED
/* Only the unwired loop runs its own PRNG. The board's top level
 * threads $4003A6 through board_117b2 instead, which is the cell the
 * ROM's own generator uses. */
static uint16_t rand_state = 0;
#endif

int main(void)
{
    /* The cold boot the real ROM runs from $117B2. It unmasks
     * partway through, so the frame waits inside it are live, and
     * everything after this point would run with interrupts on.
     *
     * Switched off until the cartridge carries the data tables
     * $1464A reads - see board.h, which has the exact failure. */
#if SIS_BOARD_WIRED
    /* $117B2's prologue, which runs the cold boot itself through its
     * `cold` field - so this replaces sis_board_boot rather than
     * joining it. */
    sis_board_top_boot();
#endif

    for (;;) {
        /* Pet the watchdog: any write clears it. */
        *(volatile unsigned char *)0x880001 = 0;
#if SIS_BOARD_WIRED
        /* One pass of $117B2's body. It dispatches the master word
         * itself and does its own frame waiting - twice when $400016
         * is clear and once when it is set, setting the $40039A latch
         * between them - so there is no sis_board_pace and no
         * sis_board_frame here. Pacing around it would wait twice.
         *
         * That latch is the point. $28788 guards its per-frame work
         * on it at $2879E, so until something set it the frame
         * counter never advanced and $4003AE never picked up `flip`.
         * check-writers found that; docs/ab-ram.md has the trail. */
        sis_board_top_frame();
#else
        sis_frame_wait(&tick_flag, &frame_count);
        last_rand = sis_rand(&rand_state, 100);
#endif
    }
    return 0;
}
