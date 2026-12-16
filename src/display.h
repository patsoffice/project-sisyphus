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
void sis_emit_sprite(const uint8_t *mem, uint32_t spr, int16_t dx,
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
    uint8_t *mem;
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
    uint32_t eff6;
    uint32_t effe;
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
 * nothing emitted). The ROM threads the emitter's residue
 * through that return and no caller reads it, so emits leave the
 * status alone.
 *
 * The sort passes are the ROM's $1A7A8, which $26F3E runs three
 * times: it walks the 32-entry queue at $4003BC, compares two
 * records through $1A80A after looking each up in the $1F0E2
 * table, and swaps the two queue bytes when the compare reports
 * non-zero. */
int sis_build(const struct sis_btables *t, const uint8_t *list,
              unsigned opt_ae, int nosort,
              const struct sis_ext_tables *xt,
              const struct sis_bpage *pg,
              uint16_t *count);

#endif
