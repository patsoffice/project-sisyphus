/* Sisyphus cartridge entry point.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * First boot proves the pipeline: crt0 sets the stack, clears the
 * watchdog, zeroes .bss, and lands here. main() does nothing but
 * feed the watchdog, while the VBLANK handler in crt0 counts frames
 * in vblank_count. A Phosphor run that shows the count rising with
 * no watchdog fire is a working cartridge.
 */
volatile unsigned long vblank_count = 0;

int main(void)
{
    for (;;) {
        /* Pet the watchdog: any write clears it. */
        *(volatile unsigned char *)0x880001 = 0;
    }
    return 0;
}
