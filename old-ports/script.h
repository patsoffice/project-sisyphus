/* Sisyphus slot script interpreter and requester.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The $12896 interpreter walks the script addressed by the
 * slot +0x36 long, fetching big-endian opcode words and looping
 * while the opcode says continue. Operands are words except for
 * the single low bytes the ROM takes from the odd script byte,
 * and the script pointer advances past every fetched word. The
 * $13966 requester runs scripts on the 25 marble-table records:
 * state-gated entry sounds, the level-3 spawn, then per-record
 * script plants by flavor with a class sound before each run.
 * Absolute ROM addresses stay literal here and read as mem
 * offsets in tests, matching the sibling ports. The D0 the ROM
 * returns is not consumed by any caller in the linked set, so
 * both entry points return void.
 */
#ifndef SISYPHUS_SCRIPT_H
#define SISYPHUS_SCRIPT_H

#include <stdint.h>

#include "slots.h"

/* Interpreter tables: the anim table the spawn op plants at
 * +0x42 and +0x3E (ROM 0x20C14), the sound disable and latch
 * bytes, the flavor-6 counter and clear bytes, the display
 * block the flavor-3 op rewrites, the slot table base and
 * count cell the scan ops walk, the class sound table for
 * opcode 0x12 (ROM 0x1EF5A), the flavor-3 cells, and the
 * callee tables (FUN_00012896). */
struct sis_script {
    uint32_t rom0;
    uint32_t dis;
    uint32_t latch;
    uint32_t cnt75c;
    uint32_t clr75e;
    /* `disp` STOOD HERE WITH NO READER AT ALL - script.c never
     * touched it, and the board's own comment said so while wiring it
     * anyway, "display convention like rsp_publish". rsp_publish is
     * gone and the convention with it. */
    uint32_t base;
    uint32_t nslots;
    uint32_t stab;
    uint32_t w44a;
    uint32_t w456;
    uint32_t w44e;
    uint32_t w458;
    uint32_t w452;
    uint32_t w45a;
    /* No `spawn`: sis_spawnrec takes the type and the index and
     * nothing else - see slots.h. */
    /* sis_recctl's cells were a struct here; they are map cells read
     * in place now. */
};

/* Run the bytecode at the record's program counter (FUN_00012896).
 *
 * NOT A BARE SLOT ANY MORE. This took a `uint32_t slot` and reached
 * all 23 of the record's fields as `slot + 0xNN`, which is what
 * docs/cleanup-intent.md called the last of that disease. Both call
 * sites already had the record: collide.c held a typed pointer and
 * spelled SIS_OFF(rec) to get here, and dchain.c casts the same
 * offset it hands sis_pubreq one line earlier. */
void sis_script(struct sis_drive_rec *rec, const struct sis_script *t);

/* Requester tables: the state word cell, the once-flags byte,
 * the entry timer word, the 25-record table base, the class
 * sound table (ROM 0x1EF42), the scripts planted for flavors
 * 0x0B and 0x0D (ROM 0x1D766 and 0x1D7AC), the interpreter
 * tables, and the spawn tables (FUN_00013966). */
struct sis_scriptereq {
    uint32_t state;
    uint32_t flags;
    uint32_t timer;
    uint32_t rec;
    uint32_t rstab;
    uint32_t scr0b;
    uint32_t scr0d;
    struct sis_script script;
    struct sis_spawn3 sp3;
};

/* Run the requester for one player record: the state-gated entry
 * sounds, the level-3 spawn, and the record loop (FUN_00013966).
 *
 * NO `mem`: $259A6 pushes the record and nothing else, and the base
 * survived only as a forward to sis_spawn3, which no longer takes
 * one. */
void sis_scriptereq(const struct sis_player_rec *rec,
                    const struct sis_scriptereq *t);

#endif
