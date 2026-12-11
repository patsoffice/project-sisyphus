/* Sisyphus terrain builder.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The chain behind $16EC6: the level header loader, the row-strip
 * builder, and the bit packers under them.
 *
 * SLAPSTIC. Four call sites in this chain switch banks, and none
 * of them is ported: docs/hw-seam-audits.md forbids any ported
 * module from reading $080000-$087FFF, because live reads there
 * drive the chip's bank FSM. Every one of the four is pure
 * ceremony - $2FFB8's return is discarded at $16F0A, $2FF28 reads
 * its parameter and never uses it, and $2BC5C's answer is thrown
 * away by $1AD54's epilogue - so the port RECORDS each request
 * and the board's own ROM routines perform it. That is the same
 * handoff src/bios.h makes for the $2572 and $3520 blitters.
 *
 * Banked data never enters through a pointer either: the level
 * header's +$00, +$04, +$26 and +$2A fields hold $08xxxx
 * addresses, and this code only ever copies them.
 */
#ifndef SISYPHUS_TERRAIN_H
#define SISYPHUS_TERRAIN_H

#include <stdint.h>

/* Which switcher a staged request names. The values are the ROM
 * entry addresses, so a record says plainly which sequence the
 * cartridge asked for. */
#define SIS_BANK_ARM 0x2FFB8u    /* read ($80000), then $80080+n*32 */
#define SIS_BANK_FIXED 0x2FF28u  /* ($87A48) = ($87A28) */
#define SIS_BANK_MULTI 0x2BC5Cu  /* the guarded multi-access */

/* One staged bank request: the entry, its argument, and how many
 * requests a call made, so a vector can assert that a routine
 * asked once and with what. */
struct sis_bankreq {
    uint32_t entry;
    uint16_t arg;
    unsigned int n;
};

void sis_stage_bank(struct sis_bankreq *stage, uint32_t entry,
                    uint16_t arg);

/* $1A9CC: pack a terrain strip into the playfield's bitplane
 * form.
 *
 * Reads eight words from `src` at a stride of 8 and writes ten
 * bytes to `dst` - a long, a long, then a word - then steps `src`
 * on by $40 and repeats. $1A9F6 tests the counter AFTER the first
 * long is written, so the sixth pass writes only that long: five
 * full rounds of ten bytes and one of four, 54 in all.
 *
 * The packing needs the 68010's exact widths. aslw and orw work
 * on low words and leave the high half alone; rorl rotates all
 * 32 bits, always over a word the ROM has just zero-extended;
 * swap exchanges the halves; and one orb reaches only the low
 * byte. */
void sis_1a9cc(uint8_t *mem, uint32_t dst, uint32_t src);

#endif /* SISYPHUS_TERRAIN_H */
