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
 * header once made $259B4 look like it had two ports. sis_setup has
 * since moved in and carries its own tag on its own declaration, which
 * is where a subject belongs; this header still names neither.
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

#include "records.h"

/* Level-entry slot setup (FUN_000259b4): for every live slot,
 * derive the position from the level table, publish, ground,
 * clear the work fields, rebuild the windrose, scroll, orient,
 * gate, spawn the object record, and set the mode flags from
 * the level.
 *
 * NO ARGUMENTS, WHICH IS $259B4'S OWN ARITY. The entry's first
 * instruction is `movem.l {A2 D4 D3 D2},-(SP)` and its second is
 * `movea.l #$400018,A2`: it reads NOTHING off its frame, so every
 * address it works from is a global. `struct sis_setup` carried nine
 * fields and all nine were ours. Each one, with the instruction that
 * settles it:
 *
 *   slot_base  -> SIS_SLOTS_ADDR      #$400018 immediate at $259B8
 *   count_addr -> SIS_NSLOTS_ADDR     cmp.w ($400396).l at $25B30
 *   pos_base   -> SIS_LVLREC_ADDR     movea.l ($400474).l at $259E2,
 *                                     a POINTER the routine derefs
 *   state_addr -> SIS_LEVEL_ADDR      cmp.w ($400394).l at $25AE4
 *                                     and $25B02
 *   d4, d5     -> SIS_WINDROSE_X/Y_ADDR
 *   sight      -> sis_board_sight
 *   slots      -> SIS_OLIST_ADDR
 *   list       -> SIS_DLIST_ADDR
 *
 * THE LAST FIVE WERE NEVER ATARI'S ARGUMENTS TO ANYTHING. The ROM
 * hands its callees strictly less than our ports take: $25B40 (the
 * windrose) gets `move.l A2,-(SP)` and nothing else, $1281C (the
 * gate) gets the record alone, and $18E6C (the spawn) gets `pea #1`
 * and the index byte. So those fields existed only because OUR
 * callees still ask for them, which is the callees' debt and not this
 * routine's. A routine that takes no arguments reads its globals and
 * passes them on.
 *
 * `state_addr` WAS A MISNOMER AND IT MISLED. $400394 is sis_level,
 * THE LEVEL, zero based, measured on the genuine ROM: 0 through
 * attract's level 1 demo, 1 through level 2. So `< 2` clears the
 * bonus word on the first two levels and `== 3` sets the +$58 pair on
 * the fourth. Reading the field name instead of the map made it look
 * like a game-state machine with a continue path in it.
 *
 * `ext` CAME OUT EARLIER, a `const struct sis_ext_tables *` the body
 * never read and no caller ever set. Nothing can see a context field
 * that every caller leaves null, which is why these go unnoticed. */
void sis_setup(void);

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
