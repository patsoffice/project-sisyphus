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

void sis_emit_sprite(const uint8_t *mem, uint32_t spr, int16_t dx,
                     int16_t dy, uint16_t flags, struct sis_emit *e);

/* Display-list builder tables: every address is a byte offset
 * into the same flat image, mirroring the ROM's absolute longs.
 * Sprite fallbacks r444 hold RAM-installed sprite offsets. The
 * image must be writable: the pre-pass fills record extents in
 * place, exactly like the ROM slots. Values at or past 32 stop
 * the list scan; the ROM reads its pointer table out of range
 * there instead. */
#define SIS_BUILD_IDS 32

struct sis_btables {
    uint8_t *mem;
    uint32_t idmap;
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

/* Compile one frame: pre-pass extents, optional sort passes,
 * page select from the option byte, then the per-entry switch.
 * Returns the ROM status word (0x3C when nothing emitted).
 * The ROM threads the emitter's residue through that return
 * and no caller reads it, so emits leave the status alone. */
int sis_build(const struct sis_btables *t, uint8_t *list,
              unsigned opt_ae, int nosort,
              const struct sis_ext_tables *xt, struct sis_bpage *pg,
              uint16_t *count);

#endif
