/* Sisyphus cartridge entry point.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * First boot proves the pipeline: crt0 sets the stack, clears the
 * watchdog, zeroes .bss, and lands here. main() feeds the watchdog
 * while the VBLANK handler in crt0 counts frames in vblank_count,
 * and exercises the ported bounded PRNG once per frame with the
 * result visible in last_rand. A Phosphor run that shows the count
 * rising, last_rand changing under 100, and no watchdog fire is a
 * working cartridge.
 */
#include "rand.h"

volatile unsigned long vblank_count = 0;
volatile unsigned short last_rand = 0;

static uint16_t rand_state = 0;

int main(void)
{
    unsigned long last_frame = 0;

    for (;;) {
        /* Pet the watchdog: any write clears it. */
        *(volatile unsigned char *)0x880001 = 0;
        if (vblank_count != last_frame) {
            last_frame = vblank_count;
            last_rand = sis_rand(&rand_state, 100);
        }
    }
    return 0;
}
