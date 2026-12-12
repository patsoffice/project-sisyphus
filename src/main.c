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

static uint16_t rand_state = 0;

int main(void)
{
    /* The cold boot the real ROM runs from $117B2. It unmasks
     * partway through, so the frame waits inside it are live, and
     * everything after this point would run with interrupts on.
     *
     * Switched off until the cartridge carries the data tables
     * $1464A reads - see board.h, which has the exact failure. */
#if SIS_BOARD_WIRED
    sis_board_boot();
#endif

    for (;;) {
        /* Pet the watchdog: any write clears it. */
        *(volatile unsigned char *)0x880001 = 0;
#if SIS_BOARD_WIRED
        /* The board's pacer cells, not ours: the heartbeat the
         * deadman watches is bumped by whoever waits. See board.c. */
        sis_board_pace();
        /* After the wait, as the ROM's per-frame path has it: the
         * arms that wait on frames themselves do so from here. */
        sis_board_frame();
#else
        sis_frame_wait(&tick_flag, &frame_count);
#endif
        last_rand = sis_rand(&rand_state, 100);
    }
    return 0;
}
