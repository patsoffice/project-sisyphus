/* Sisyphus round setup: the pair that arms the player slots.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THE MODULE tests/test_setup.c WAS ALWAYS NAMED FOR. That test is named
 * for its subject, sis_setup at $259B4 and sis_slotreset at $10456, and
 * both sat in slots.c, so the file named a module that did not exist.
 * slots.c is a bucket; this is the second piece taken out of it, after
 * spawn.c took the steelie placer.
 *
 * THE ADDRESSES ABOVE ARE WRITTEN $259B4 AND NOT FUN_000259b4 ON
 * PURPOSE. make audit reads a FUN_ tag as the subject of the next
 * declaration below it, so citing sis_setup's tag in this file's
 * header made $259B4 look like it had two ports, sis_setup in slots.h
 * and sis_slotreset here. The audit was right to fail: when sis_setup
 * moves in, its tag comes with it and goes on its own declaration.
 *
 * WHY IT MATTERS BEYOND TIDINESS. test_setup.c is five thousand lines
 * and links twenty-three source files, because sis_setup reaches
 * everything and nothing was separated out, so every fixture stages the
 * whole world through one mem_image at invented bases. Host tests are
 * meant to read through the record types at real map addresses. They
 * could not here while the subject had no module of its own. See
 * project-sisyphus-1a0h.
 */
#ifndef SIS_SETUP_H
#define SIS_SETUP_H

#include <stdint.h>

/* Player-slot reset (FUN_00010456): over the two stride-0xE2
 * slots, clear the +0xBC long and +0xD2 word, stamp the index
 * byte, and take status 3 / mode 6 when the index runs under
 * the signed count word or clear status otherwise, then flag
 * the per-index table byte and write the tail cells (a4 to
 * 0xFF, ba/e0 to 0, the w10 long to 0, e8 to 1, the opt & 0x30
 * bits into mode, c54/c56/c58 to 0). Every address is absolute.
 *
 * NO ARGUMENTS, WHICH ARE THE ROM'S OWN. All thirteen cells the
 * context carried are instruction literals inside $10456, and
 * eight of them had to be named in the map before this could
 * collapse. The shim is a single jmp as a result.
 *
 * `struct sis_slotreset` STOOD IN slots.h WITH ITS THIRTEEN FIELDS
 * after the collapse left nothing to fill them, and no file in the
 * tree named it. It came out with this move. */
void sis_slotreset(void);

#endif /* SIS_SETUP_H */
