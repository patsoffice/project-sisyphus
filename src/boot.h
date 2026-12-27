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

#endif /* SISYPHUS_BOOT_H */
