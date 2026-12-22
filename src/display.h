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
struct sis_btables {
    /* `mem` STOOD HERE. Every address the builder touches is
     * absolute - record pointers out of the id map, the tables this
     * struct names, the playfield - so it reads them through SIS_AT
     * and the base is not a caller's to supply. */
    /* The $4003B0 page word. $26FD0 stores the option word
     * XORed with 8 here, and $287B6 forwards it to the $860000
     * video register - so this is the cell that actually flips
     * the displayed page, not just the one the builder renders
     * into. Same cell sis_curseed's b0_addr names. */
    uint32_t b0;
    /* `idmap` was here - the $1F0E2 table that resolves a queue byte
     * to its record. It had TWO READERS, this builder's emitter and
     * sis_sort_by, and one cell with two readers is exactly what must
     * not be half-pinned: the sort reads it from the map, so the
     * emitter does too and the field is gone. board_rsp.c spelled it
     * as a literal. */
    /* No `eff6` or `effe`, for the reason struct sis_ext_tables gives:
     * $1EFF6 and $1EFFE are sis_extab_t1 and sis_extab_t2, reached as
     * instruction operands everywhere. */
    uint32_t f006;
    uint32_t f07a;
    uint32_t f096;
    uint32_t f0ba;
    uint32_t f016;
    uint32_t t1658;
    uint32_t t098c;
    uint32_t t0996;
    uint32_t ta09c;
    uint32_t r444a;
    uint32_t r444e;
    uint32_t r4452;
};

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
/* NO `xt`: sis_extents reads its nine tables where $1B12A does,
 * as its own instruction operands - see extents.h. */
int sis_build(const struct sis_btables *t, const uint8_t *list,
              unsigned opt_ae, int nosort,
              const struct sis_bpage *pg,
              uint16_t *count);

#endif
