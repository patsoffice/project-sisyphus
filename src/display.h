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

#define SIS_EMIT_SKIP 0xFFFFFFFFu

struct sis_emit {
    uint16_t *fa;
    uint16_t *fe;
    uint16_t *f6;
    int16_t *ib;
    uint16_t *count;
};

void sis_emit_sprite(const uint8_t *mem, uint32_t spr, int16_t dx,
                     int16_t dy, uint16_t flags, struct sis_emit *e);

#endif
