/* Sisyphus setup-machine leaves.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The small routines $11452 and $11428 sequence on their way into
 * a round: the playfield and text clears, the status-bar blit,
 * the descriptor strings, and the object-list reset.
 *
 * Every address is a field, as everywhere else in this port, so a
 * host fixture can place them in its own image.
 */
#ifndef SISYPHUS_MACHINE_H
#define SISYPHUS_MACHINE_H

#include <stdint.h>

#include "bios.h"
#include "display.h"
#include "extents.h"
#include "slots.h"

/* $12174: clear 2048 longs from `base` - the whole playfield,
 * which is $A00000 on the board. */
void sis_12174(uint8_t *mem, uint32_t base);

/* $17044: copy six rows of twenty words from `src` into `dst`,
 * the destination advancing 64 words a row where the source runs
 * straight through. $1705E adds $58 after the twenty words have
 * already moved a0 by $28, which is what makes the row stride
 * $80. On the board the source is $19F04 and the destination
 * $A00116, so this is the status bar. */
void sis_17044(uint8_t *mem, uint32_t src, uint32_t dst);

/* $28C7E: blank the text layer from a row onwards, one cell at a
 * time through bios_tpoke. The row arrives as the low word of a
 * long and $28C84 shifts it left six, so the first cell cleared
 * is row*64 and the last is 1919 - $28C9C compares for
 * INEQUALITY, so a row past 29 would run the counter all the way
 * round rather than stopping. */
void sis_28c7e(uint8_t *mem, uint32_t base, int16_t row);

/* $28580: bring the text layer up through $31D0, then point four
 * descriptors at their string buffers. The ROM spells each as the
 * descriptor's +2 cell, so these are the cells $400412, $40041E,
 * $40042A and $400436 taking $4006AC, $4006D0, $4006E2 and
 * $4006F4. */
struct sis_28580 {
    struct bios_vinit v;
    uint32_t cells[4];
    uint32_t strings[4];
};

void sis_28580(uint8_t *mem, const struct sis_28580 *t);

/* $28CA6: reset the object list. Clears each of the 31 entry
 * records' type byte, runs $1B12A over it, and writes a
 * terminator into the matching queue byte; then builds the
 * display list TWICE, bumping the frame counter before each, and
 * waits a frame.
 *
 * The records are 14 bytes apart - $28CBC adds 14, not the $0E
 * stride the display builder's own walk uses, which is the same
 * number spelled differently. */
struct sis_28ca6 {
    uint8_t *mem;
    uint32_t recs;    /* $4001DC, 31 records at stride 14 */
    uint32_t queue;   /* $4003BC, one terminator byte each */
    uint32_t f3f0;    /* $4003F0, bumped before each build */
    uint32_t f39a;    /* $40039A, raised before the wait */
    const struct sis_ext_tables *ext;
    const struct sis_btables *build;
    struct sis_bpage *pages;
    uint8_t *list;
    uint16_t *count;
    unsigned opt_ae;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_28ca6(const struct sis_28ca6 *t);

/* $11428: the clear-down sequence. Waits a frame, clears the
 * palette and the playfield, brings the text layer up with its
 * descriptors, blanks the text from row 0, and resets the object
 * list. */
struct sis_11428 {
    uint8_t *mem;
    struct sis_palclear *pal;
    uint32_t play;                 /* $12174's base */
    const struct sis_28580 *desc;
    uint32_t text;                 /* $28C7E's base */
    const struct sis_28ca6 *olist;
    volatile uint8_t *tick;
    volatile uint8_t *counter;
};

void sis_11428(const struct sis_11428 *t);

#endif /* SISYPHUS_MACHINE_H */
