/* Sisyphus board wiring: the one sight table.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The $19E42/$264AA-kind-3 sight tables, which three contexts read
 * and none of them owns: board_rsp.c wires two $19E42 contexts and
 * one $150D0, and rom3.c needs the same twenty addresses again for
 * $14966's closure.
 *
 * THIS USED TO BE A MACRO, and the macro was the wrong shape for
 * what these are. They are constants, so the thing to share is an
 * OBJECT; BOARD_SIGHT instead shared the TEXT and expanded it into
 * each context, which wrote the twenty addresses three times over
 * and put three copies of an identical table in the board image.
 * Writing one address in three places is the disease memmap.py's
 * header describes, and a macro does not cure it - it automates it.
 *
 * IT IS ITS OWN TRANSLATION UNIT so both images can link it. ROM3
 * does not carry board_rsp.c and must not: that file holds every
 * board const, and the window has no room for them. A file with
 * one object in it goes in either image for the cost of the object.
 */
#include "board.h"

#include <stdint.h>

#include "phys.h"

const struct sis_sight sis_board_sight = {
    .mem = 0x00000000u, /* image base; height reads through it */
    .ea2a = 0x1EA2Au,   /* $2676C row directory */
    .ea6a = 0u,         /* never read by the port */
    .eaca = 0x1EACAu,   /* $26892 bitmask */
    .ead2 = 0x1EAD2u,   /* $26A2C emit table */
    .eaf4 = 0x1EAF4u,   /* $26A58 emit table */
    .eaba = 0x1EABAu,   /* $26666 row table */
    .eabf = 0x1EABFu,   /* $26692 +5 branch */
    .eac4 = 0x1EAC4u,   /* $2667A +$A branch */
    /* ($400474) in the reachable set; writers are declined. */
    .lvl = 0u,
    /* w($40045C); cold boot clears it (t_1464a pins get16 == 0);
     * no reachable writer. Revisit on widen. */
    .var45c = 0u,
    /* EIGHT VALUES WENT WITH sis_height, the second port of $177F8
     * this file was wiring: hed0a, heb3a, hed36, hed62, h417e, h4182,
     * h4176 and s98a. sis_177f8 reads $1ED0A, $1EB3A, $1ED36, $1ED62,
     * $2417E, $24176 and sis_probebias out of the map itself, so there
     * is nothing for a board to choose. The `.s98a = 0` that went with
     * them carried its own warning - "UNCONFIRMED: ROM reads
     * ($40098A); unread here" - and was the bug. */
    /* ($400474) in the reachable set; see lvl. */
    .tiles = 0u,
    /* ROM longs already complete; the port adds this on top. */
    .terrain = 0u,
    .chain = 0x40076Eu, /* $17890 */
    .wbase = 0xA00000u, /* $17840 video base */
    /* UNCONFIRMED: ROM subtracts w($40097E); unread here. */
    .scroll = 0,
    /* w($400394), MEASURED 0 ON OUR BOARD AND NOT 1. The note here
     * used to say "cold boot writes 1", which is true of the ROM
     * and false of us: $400394 reaches 1 through $117B2's prologue
     * and main.c calls $1464A instead. That correction was made to
     * board.h's header and never reached this value. test_sight,
     * test_dchain and the dchain model all pass 0; this was the
     * only 1 in the tree.
     *
     * STILL THE WRONG SHAPE. $1794C loads #$400394 into D4 as an
     * address and reads through it, so a live read is what the ROM
     * does; `int opt394` can only ever hold a snapshot, and this
     * one goes stale the moment $117B2's prologue is wired. phys.c
     * uses it to index a row table by two, so a stale 1 reads one
     * word past the right entry - harmless today only because the
     * sight interiors are declined on this board. */
    .opt394 = 0,
    /* $178CC/$178F2/$17924 word sums over the extent block. */
    .sums = (const int16_t *)0x400478u
};
