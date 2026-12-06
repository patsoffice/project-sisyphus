/* Sisyphus marble physics and scroll core.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * Ports of the position publish (1BAB2), quantize (1BB50),
 * ground query (1CC62), height walker (1CABA), direction init
 * (25B40), and scroll tracker (1B9CC). Slot records are raw
 * bytes with explicit big-endian fields, mirroring the ROM
 * layout exactly on both targets.
 */
#ifndef SISYPHUS_PHYS_H
#define SISYPHUS_PHYS_H

#include <stddef.h>
#include <stdint.h>

struct sis_pstate {
    int16_t x;
    int16_t y;
    int16_t z;
    uint16_t fx;
    uint16_t fy;
    int16_t tx;
    int16_t ty;
    int slope;
    int16_t cache[16];
    int16_t g4;
    int16_t g6;
};

struct sis_wtables {
    const uint8_t *mem;
    uint32_t wbase;
    uint32_t stepA;
    uint32_t stepB;
    uint32_t ed0a;
    uint32_t eb3a;
    uint32_t ed36;
    uint32_t ed62;
    uint32_t tiles;
    uint32_t terrain;
    uint32_t chain;
    int16_t bound;
    const int16_t *sums;
};

void sis_quantize(struct sis_pstate *st);
void sis_walk(struct sis_pstate *st, const struct sis_wtables *t);
int sis_publish(uint8_t *slot, struct sis_pstate *st,
                const struct sis_wtables *t);
int32_t sis_ground(struct sis_pstate *st, int rebuild,
                   const struct sis_wtables *t);
void sis_windrose(uint8_t *slot, const int8_t *d4,
                  const int8_t *d5);
void sis_scroll(uint8_t *slot, int flag, struct sis_pstate *st,
                int16_t ref, const struct sis_wtables *t);

#endif
