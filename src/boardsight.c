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
    .eaca = 0x1EACAu,   /* $26892 bitmask */
    .ead2 = 0x1EAD2u,   /* $26A2C emit table */
    .eaf4 = 0x1EAF4u,   /* $26A58 emit table */
    .eaba = 0x1EABAu,   /* $26666 row table */
    .eabf = 0x1EABFu,   /* $26692 +5 branch */
    .eac4 = 0x1EAC4u    /* $2667A +$A branch */
    /* FOURTEEN VALUES HAVE COME OFF THIS INITIALISER and the last four
     * were a bug the file had already described and not believed.
     *
     * EIGHT WENT WITH sis_height, the second port of $177F8 this file
     * was wiring: hed0a, heb3a, hed36, hed62, h417e, h4182, h4176 and
     * s98a. sis_177f8 reads $1ED0A, $1EB3A, $1ED36, $1ED62, $2417E,
     * $24176 and sis_probebias out of the map itself.
     *
     * FIVE MORE WENT WITH sis_walk - tiles, terrain, chain, wbase and
     * sums - and ea6a was marked "never read by the port".
     *
     * AND FOUR WERE RAM CELLS THE ROM READS LIVE, each wired to 0 here
     * because its writer was declined:
     *
     *   .scroll  "UNCONFIRMED: ROM subtracts w($40097E); unread here"
     *   .opt394  "STILL THE WRONG SHAPE... a live read is what the ROM
     *            does... harmless today only because the sight
     *            interiors are declined on this board"
     *   .lvl     "($400474) in the reachable set; writers are declined"
     *   .var45c  "no reachable writer. Revisit on widen."
     *
     * Every one of those notes was right about the ROM and wrong to
     * ship a zero beside it. The interiors stopped being declined when
     * $14C46 was substituted - it reaches sis_sight through $150D0 -
     * and `.scroll = 0` is what made the Marble Munchers vanish from
     * attract: see src/phys.c for the instruction behind each. A field
     * that documents the cell it is standing in for is a field that
     * should be reading it. */
};
