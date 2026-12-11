/* Sisyphus cartridge boot helpers.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The small routines around the cartridge entry that the board
 * runs at frame 245, once the motherboard BIOS has finished its
 * power-on self test and jumped flat to $10000.
 *
 * tests/phosphor/probe_boot.rhai measured the order: $100E0 and
 * $10146 are in the first burst, alongside the VBLANK handler and
 * the display publish chain. See project-sisyphus-s2n.
 *
 * Every address is a field, as everywhere else in this port, so a
 * host fixture can place them in its own image.
 */
#ifndef SISYPHUS_BOOT_H
#define SISYPHUS_BOOT_H

#include <stdint.h>

#include "bios.h"

/* The five cartridge cells the entry helpers share. On the board:
 *
 *   opt    $4003AE  the option word handed to the video service
 *   flag   $4003B2  a byte the poller clears on a multiple of 8
 *   count  $4003B4  a byte the poller bumps
 *   tick   $4003B6  a word $100E0 bumps
 *   timer  $4003B8  a word $100E0 arms at 300
 */
struct sis_boot {
    uint32_t opt;
    uint32_t flag;
    uint32_t count;
    uint32_t tick;
    uint32_t timer;
    struct bios_slice slice;
};

/* $100E0: hand the option word to the BIOS video service, then
 * bump the tick word, clear the flag byte and arm the timer at
 * 300.
 *
 * The two longs $100E0 pushes are the option word, zero-extended,
 * and a zero; only their low words reach $4D98. The zero is what
 * ends up at $FE0000, which is why the staged record carries it
 * rather than dropping it. */
void sis_100e0(uint8_t *mem, const struct sis_boot *b,
               struct bios_vmode *stage);

/* $10146: pop one event and fold it into the three cells above.
 *
 * Four paths, in the order the ROM tests them:
 *
 *   the ring is empty                -> nothing moves
 *   timer armed and the byte is 255  -> clear the timer
 *   flag set and the byte is 0 mod 8 -> clear the flag and count
 *   otherwise                        -> bump the count
 *
 * The first two tests are an AND, not a chain: $1015A falls through
 * to the flag arm when the timer is clear, and $10160 falls through
 * to the same place when the byte is not 255. A reading that treats
 * an armed timer as swallowing the event is wrong, and
 * diff_boot_entry.rhai has the vector that separates them.
 *
 * The count is a byte and $10186 is an addq.b, so 255 wraps to 0. */
void sis_10146(uint8_t *mem, const struct sis_boot *b);

#endif /* SISYPHUS_BOOT_H */
