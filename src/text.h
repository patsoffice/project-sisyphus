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

/* A FORWARD DECLARATION, not an include, for the reason slots.h and
 * phys.h both give: pulling records.h in drags membus.h with it, and a
 * pointer parameter needs only the tag. */
struct sis_hud_rec;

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

/* Pack one triplet record into the display word at rec + 6,
 * unless the guard byte at rec + 10 holds -1
 * (FUN_00018A1E).
 *
 * ONE ARGUMENT, WHICH IS THE ROM'S OWN. The three cells the
 * context used to carry - the two position words and the height
 * word - are all instruction literals inside $18A1E, so they
 * come from the map and the record is the only thing a caller
 * supplies. The shim is a single jmp as a result. */
/* THE HUD RECORD, twelve bytes at sis_hudrec, which the map already
 * named: "two HUD records type $2A indexes on a $0C stride". This kind
 * does not embed sis_rec_head - it has its own shape, and records.h
 * carries the instruction behind every one of its widths. */
void sis_textpos(struct sis_hud_rec *r);

/* Text position walk (FUN_000189E2): unless the word at `gate`
 * is ZERO the routine returns, and otherwise it hands each
 * stride-$C record at `recs` to sis_textpos, as many as the
 * count word says. The walk counts in a BYTE against a WORD, so
 * a count past 127 never matches and the ROM spins.
 *
 * The gate is inverted from sis_1912c's, which reads the same
 * $400394 word and runs only when it holds 4. */
/* NO CONTEXT. The three cells it carried - the level word, the HUD
 * record base and the slot count - are all map cells, and `mem` went
 * with them, so there is nothing left for a caller to supply. The
 * struct is gone rather than left empty: an empty context is a thing a
 * reader has to go and disprove. */
void sis_189e2(void);

/* Isometric pack (FUN_00018972): a leaf, and pure arithmetic.
 * The signed bytes at +4 and +5 are scaled left by three into
 * `g690` and `g692`, and a screen point is packed into the long
 * at +0x0C:
 *
 *     high word = (y<<3) - (x<<3) + $88
 *     low word  = h97e + rec[6] + $54 - (((y<<3)+(x<<3))>>1)
 *
 * the halved sum being the depth. The scaled values are left in
 * those two cells, so the routine has three effects and not one.
 *
 * Three things the ROM pins and a port can miss: the byte scale
 * is SIGNED, the shift on the sum is ARITHMETIC on the 32-bit
 * total, and the low word is masked to $FFFF before the high
 * word is added in, so a negative one cannot borrow into it. */
/* The record type the publish below takes; records.h defines it. */
struct sis_row_rec;

/* struct sis_18972 IS GONE: its three cells were $400690, $400692 and
 * $40097E - the display pair and the height word - which three other
 * ports already reach absolutely. Takes the row record and nothing
 * else, and writes the pack into that record's own `order`. */
void sis_18972(struct sis_row_rec *rec);

#endif
