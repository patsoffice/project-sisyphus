/* Sisyphus cartridge text path: class transition engine.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The $1365C engine walks the state-indexed text table when
 * the scroll pair moves, planting the new marble class. A
 * -1 class runs the attrition path (queue push, award, death
 * jingle, table velocities, class sound); class 4 in state 3
 * runs the 25-record loop (record control or flavor script
 * with a class sound before each run). A changed class then
 * runs the $13966 requester. The D0 the ROM returns is not
 * consumed by the one linked caller, so the entry point
 * returns void. The $18A1E packer folds a triplet record
 * into the display word below.
 */
#ifndef SISYPHUS_TEXT_H
#define SISYPHUS_TEXT_H

#include <stdint.h>

#include "script.h"

/* Transition tables: the state word cell, the current and
 * next scroll pair cells, the attr byte cell, the
 * state-indexed text table, the velocity byte tables, the
 * class sound table (ROM $1EF72), the queue cursor cell and
 * cap value, the accum flag cell, the award tables (ROM
 * $23CD4 and $23CF6), the class-4 record base and script
 * tables, the class-4 loop tables, and the tail requester
 * (FUN_0001365C). */
struct sis_text {
    uint32_t state;
    uint32_t s696;
    uint32_t s698;
    uint32_t s69a;
    uint32_t s69c;
    uint32_t attr;
    uint32_t tab;
    uint32_t vel0;
    uint32_t vel1;
    uint32_t sndtab;
    uint32_t qcur;
    uint32_t qcapv;
    uint32_t acc;
    uint32_t awt;
    uint32_t awl;
    uint32_t rec;
    uint32_t stab2;
    uint32_t scr0b2;
    uint32_t scr0d2;
    struct sis_script loop;
    struct sis_scriptereq req;
};

/* Run the transition engine for the slot at the given mem
 * offset (FUN_0001365C). */
void sis_text(uint8_t *mem, uint32_t slot,
              const struct sis_text *t);

/* Text position tables: the two position word cells and the
 * height word cell (FUN_00018A1E). */
struct sis_textpos {
    uint32_t g690;
    uint32_t g692;
    uint32_t h97e;
};

/* Pack one triplet record into the display word at rec + 6,
 * unless the guard byte at rec + 10 holds -1
 * (FUN_00018A1E). */
void sis_textpos(uint8_t *mem, uint32_t rec,
                 const struct sis_textpos *t);

/* Text position walk (FUN_000189E2): unless the word at `gate`
 * is ZERO the routine returns, and otherwise it hands each
 * stride-$C record at `recs` to sis_textpos, as many as the
 * count word says. The walk counts in a BYTE against a WORD, so
 * a count past 127 never matches and the ROM spins.
 *
 * The gate is inverted from sis_1912c's, which reads the same
 * $400394 word and runs only when it holds 4. */
struct sis_189e2 {
    uint8_t *mem;
    uint32_t gate;   /* $400394, zero to run */
    uint32_t recs;   /* $40098C, stride $C */
    uint32_t count;  /* $400396 */
    struct sis_textpos pos;
};

void sis_189e2(const struct sis_189e2 *t);

#endif
