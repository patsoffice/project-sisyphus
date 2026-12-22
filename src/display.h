/* Sisyphus display-list writer.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * The 1A8D2 sprite emitter: every builder path funnels through
 * it. Memory is one flat byte array with 32-bit offsets so the
 * host test and the cartridge share exact big-endian reads; a
 * sprite of 0xFFFFFFFF skips, matching the ROM -1 pointer test.
 * The direction bit is the low bit of the script long at sprite
 * + 8, masked off before use.
 */
#ifndef SISYPHUS_DISPLAY_H
#define SISYPHUS_DISPLAY_H

#include <stdint.h>

#include "extents.h"

#define SIS_EMIT_SKIP 0xFFFFFFFFu
#define SIS_BUILD_MAX 60
#define SIS_BUILD_INDEX_WORDS 56

struct sis_emit {
    uint16_t *fa;
    uint16_t *fe;
    uint16_t *f6;
    int16_t *ib;
    uint16_t *count;
};

/* The sprite emitter (FUN_0001A8D2). The five cursors in
 * struct sis_emit are the ROM's four list cursors at $4003FA,
 * $4003FE, $4003F6 and $400402 plus the entry counter at
 * $400406, which the ROM bumps once per emitted entry. */
void sis_emit_sprite(uint32_t spr, int16_t dx,
                     int16_t dy, uint16_t flags, struct sis_emit *e);

/* Display-list builder tables: every address is a byte offset
 * into the same flat image, mirroring the ROM's absolute longs.
 * Sprite fallbacks r444 name the three CELLS $26F3E reads at
 * $40044A, $40044E and $400452 - not the sprites themselves.
 * $27A64 loads the cell and $27A6A loads again through the
 * result, so each is two loads deep, and a field set to the
 * sprite's own address would be one load short. The
 * image must be writable: the pre-pass fills record extents in
 * place, exactly like the ROM slots. */
/* NO CONTEXT. struct sis_btables held thirteen addresses and $26F3E
 * carries every one as its own instruction operand:
 *
 *   b0     $4003B0  sis_pageword     $26FD0 writes, $26FD6 reads
 *   f006   $1F006   sis_extab_t4     $27AD4
 *   f07a   $1F07A   sis_extab_t0e    $27BD0
 *   f096   $1F096   sis_extab_t789   $28028, $2807E, $280D4
 *   f0ba   $1F0BA   sis_extab_t0f    $2812A
 *   f016   $1F016   sis_drivetab     $27A26 and five more
 *   t1658  $401658  the type-$29 records at +8, $27EC4
 *   t098c  $40098C  sis_hudrec       $27166's neighbour
 *   t0996  $400996  the same records at +$A, $27166
 *   ta09c  $400A9C  sis_cells        $2790E's base
 *   r444a  $40044A  sis_drive_cursors[0]
 *   r444e  $40044E  sis_drive_cursors[1]
 *   r4452  $400452  sis_drive_cursors[2]
 *
 * EVERY NAME WAS ITS ADDRESS WITH THE PREFIX CHOPPED, and three of
 * them were a second name for something already named: `b0` is the
 * cell struct sis_curseed calls `b0_addr`, which this header's own
 * note already said, and the r444 trio is one map table's three
 * entries on its own four stride.
 *
 * `t0996` WAS `t098c` PLUS A DISPLACEMENT. Both name sis_hudrec's
 * stride-12 records, one at the base and one at +$A, and the ROM has
 * both as absolutes - so the pair is two readings of one array rather
 * than two arrays, and a context could hold them inconsistently. */

struct sis_bpage {
    uint16_t *fa;
    uint16_t *fe;
    uint16_t *f6;
    int16_t *ix;
    int16_t *ib;
};

/* Compile one frame (FUN_00026F3E): pre-pass extents, optional
 * sort passes, page select from the option byte, then the
 * per-entry switch. Returns the ROM status word (0x3C when
 * nothing emitted).
 *
 * THE RETURN IS UNSPECIFIED AFTER AN EMIT, and that is now traced
 * rather than assumed. $26F3E has no deliberate return value at all:
 * its tail at $2821E restores the registers and rts with whatever D0
 * the last queue entry's arm happened to leave. The port models that D0
 * EXACTLY where the sprite is CULLED - the $3C cap check, the
 * -$10/-$20/-$30/-$40 window bounds, and counted()'s 0x4000 | count -
 * and not after an emit, where the ROM overwrites D0 with the pushed
 * coordinate ($27A5E does `move.w D5,D0; ext.l D0` for type 3) and
 * then with later pushes.
 *
 * WHY THAT IS SAFE, which took following the one caller that forwards
 * it. Five of $26F3E's six callers discard D0 on the next instruction.
 * The sixth, $288EC inside $28788, is followed by `movem.l (SP)+` and
 * `rts`, so $28788 FORWARDS this value as its own - and $28788 has
 * exactly ONE caller, $1012C inside $10116, WHICH IS THE VBLANK
 * INTERRUPT HANDLER. It opens with `movem.l {A1 A0 D1 D0},-(SP)`,
 * calls, compares SP against $400440, and then RESTORES D0 FROM THE
 * STACK with `movem.l (SP)+,{D0 D1 A0 A1}` before its rte. So the value
 * is not merely unread: the one path that could carry it out overwrites
 * it with the interrupted code's own D0. Nothing can observe it.
 *
 * Do not "fix" the cull values to match an emitting arm - they are
 * right where they are modelled, and that is what the host test pins.
 *
 * The sort passes are the ROM's $1A7A8, which $26F3E runs three
 * times: it walks the 32-entry queue at $4003BC, compares two
 * records through $1A80A after looking each up in the $1F0E2
 * table, and swaps the two queue bytes when the compare reports
 * non-zero. */
/* NO TABLE CONTEXT AT ALL. `xt` was struct sis_ext_tables, for
 * sis_extents, and `t` was struct sis_btables; between them they
 * carried twenty-two addresses and every one is an instruction
 * operand - see the note above and extents.h. */
int sis_build(const uint8_t *list, unsigned opt_ae, int nosort,
              const struct sis_bpage *pg, uint16_t *count);

#endif
