/* Sisyphus $29CCE worker: the marble proximity worker,
 * its $1BC88 slot swap, the $1CD00 plane projection, and
 * the $2648C publish plus $13A98 bounded RNG leaves.
 *
 * Table addresses ride in the struct as mem offsets,
 * matching the sibling ports: tests use fixture offsets
 * while the live game uses absolute addresses. Word
 * arithmetic wraps the low 16 bits and signed compares
 * use the sign-extended word, matching the 68010 exactly.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 */
#ifndef SISYPHUS_T6G_H
#define SISYPHUS_T6G_H

#include <stdint.h>

#include "respawn.h"

/* $29CCE context: the full respawn table set plus the
 * publish longs, the $24AC6 pointer table, the $24AD6
 * velocity bytes, the $400394 D6-count word, and the
 * $24C5E entry table. The $13A98 state word travels as
 * an explicit caller variable, not in the struct. */
struct sis_t6g {
    struct sis_respawn rsp;
    uint32_t g684;
    uint32_t g688;
    uint32_t g68C;
    uint32_t ac6t;
    uint32_t ad6t;
    uint32_t cnt394;
    uint32_t c5et;
};

/* $2648C: publish the G684/688/68C longs into
 * slot+0x0C/+0x10/+0x14. */
void sis_2648c(uint8_t *mem, uint32_t slot, uint32_t g684,
               uint32_t g688, uint32_t g68c);

/* $13A98: bounded RNG over an explicit state word.
 * Differs from sis_rand: the bound-0 call returns the
 * stepped state instead of 0, and the reduction loop
 * uses a signed greater-than compare. D0 high word is
 * zero at every in-tree call site and is not modeled. */
uint16_t sis_randb(uint16_t *state, uint16_t n);

/* $1BC88: proximity slot swap. Returns the found flag.
 * Publishes, swaps slot/candidate position longs,
 * exchanges velocity through the $24AD6 table, and runs
 * the retarget, sound, and killspawn tails. */
int sis_bc88(uint8_t *mem, uint32_t slot,
             const struct sis_t6g *t);

/* $1CD00: plane projection over the entry table.
 * Returns 0 or 1. The killspawn/spawn-4 sub-branch
 * reuses the respawn tables through t->rsp. */
int sis_cd00(uint8_t *mem, uint32_t slot, uint32_t rec,
             uint32_t flag, const struct sis_t6g *t);

#endif
