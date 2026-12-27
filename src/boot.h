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
 * STRUCT sis_boot IS GONE, and with it the two ports that took it.
 * It carried five addresses as fields so that a host fixture could
 * place them, which is the shape AGENTS.md bars: the five are map
 * cells, three of them named here before this file existed. Neither
 * old port was ever wired into a shim, so deleting them changed no
 * image; $100E0's replacement below is written from the ROM.
 */
#ifndef SISYPHUS_BOOT_H
#define SISYPHUS_BOOT_H

#include <stdint.h>

#include "bios.h"

/* The staged $4D98 record, read by the host vectors. File scope
 * rather than a local because `n` counts calls, as sis_coin_blit
 * does for the blit service. */
extern struct bios_vmode sis_boot_vmode;

/* $100E0: hand the page word to the BIOS video service, then bump
 * the pass count, clear the flag byte and arm sis_snd_disable at
 * 300.
 *
 * The two longs $100E0 pushes are the page word, zero-extended, and
 * a zero; only their low words reach $4D98. The zero is what ends up
 * at $FE0000, which is why the staged record carries it rather than
 * dropping it. */
void sis_boot_screen(void);

/* $10146: pop one event and fold it into the three cells above.
 *
 * Four paths, in the order the ROM tests them:
 *
 *   the ring is empty                 -> nothing moves
 *   timer armed and the event is 255  -> clear the timer
 *   flag set and the event is 0 mod 8 -> clear the flag and count
 *   otherwise                         -> bump the count
 *
 * The first two tests are an AND, not a chain: $1015A falls through
 * to the flag arm when the timer is clear, and $10160 falls through
 * to the same place when the event is not 255. A reading that treats
 * an armed timer as swallowing the event is wrong, and
 * diff_boot_entry.rhai has the vector that separates them. */
void sis_boot_poll(void);

#endif /* SISYPHUS_BOOT_H */
