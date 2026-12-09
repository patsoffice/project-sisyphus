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
#include "script.h"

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

/* $29CCE context: the t6g leaf context plus the record
 * table, the $400666/$400668 flag cells, the $1EFF6
 * pointer table, the two planted script longs, the
 * $4003A6 RNG state cell, and the $12896 tables. The
 * record count rides along so tests can use short
 * tables while the live game passes 0x19. */
struct sis_29cce {
    struct sis_t6g t;
    struct sis_script script;
    uint32_t rec;
    uint32_t nrec;
    uint32_t f666;
    uint32_t f668;
    uint32_t eff6;
    uint32_t scr0a;
    uint32_t scr0c;
    uint32_t randst;
};

/* $29CCE: the marble proximity worker dispatcher. Walks
 * nrec records at rec (stride 0x56, skipping cleared
 * +0x18 cells) and runs the type switch at +0x1F,
 * breaking to the sound tail and flag fold when the
 * slot +0x58 byte leaves the continue set. */
void sis_29cce(uint8_t *mem, uint32_t slot,
               const struct sis_29cce *d);

/* $121B8 context: the t6g leaf context plus the record
 * tables, switch cells, and table longs the marble
 * leaves read. Counts ride along so tests can use short
 * tables while the live game passes the ROM counts. */
struct sis_121b8 {
    struct sis_t6g t;
    uint32_t randst;
    uint32_t en760;
    uint32_t g697;
    uint32_t g699;
    uint32_t tab1881;
    uint32_t n1881;
    uint32_t tab175c;
    uint32_t n175c;
    uint32_t eef8;
    uint32_t g6a4;
    uint32_t g6a6;
};

/* $1881C: marble gate leaf over the $401650 records.
 * Returns the matched flag: on a full match it plants
 * the response velocities and sound $45, otherwise it
 * folds the velocities when the height word is close. */
int sis_1881c(uint8_t *mem, uint32_t slot,
              const struct sis_121b8 *d);

/* $25E7C: velocity fold over the slot pair through the
 * $1EEF8 curve table. Mode 2/3/4 pick the response
 * blend, anything else takes the plain difference. */
void sis_25e7c(uint8_t *mem, uint32_t slot, int mode,
               const struct sis_121b8 *d);

/* $25DF6: slope push over the $4006A4/$4006A6
 * words. Quadruples a word past 11, then adds the words
 * scaled by $800 to the slot pair, or subtracts them
 * when the $400394 word is not 4. */
void sis_25df6(uint8_t *mem, uint32_t slot,
               const struct sis_121b8 *d);

/* $175C8: ghost-home leaf over the $401482 records.
 * Returns 1 when a live record overlaps the marble
 * window, planting the sub-9 respawn and sound $5E.
 * NOTE ($175C8 return): on the no-hit path the ROM
 * falls out with the D2 scratch byte still set, so it
 * returns the last live record's window low byte (or
 * the entry scratch when no record is live, which the
 * port reports as 0). The RHAI differential pins the
 * live behavior. */
int sis_175c8(uint8_t *mem, uint32_t slot,
              const struct sis_121b8 *d);

/* $1CD00: plane projection over the entry table.
 * Returns 0 or 1. The killspawn/spawn-4 sub-branch
 * reuses the respawn tables through t->rsp. */
int sis_cd00(uint8_t *mem, uint32_t slot, uint32_t rec,
             uint32_t flag, const struct sis_t6g *t);

#endif
