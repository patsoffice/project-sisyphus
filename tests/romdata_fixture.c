/* Respawn lists for the host suites, in place of the cartridge's.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 *
 * WHY A SECOND DEFINITION RATHER THAN STAGED BYTES. sis_respawntab is
 * a C array now, so a test cannot poke a list into an image and point
 * the table at it the way these suites used to - there is no table in
 * the image to point. What a test CAN do is provide its own
 * translation unit for the same symbol, which is what this is: the
 * Makefile links it into the suites that want controlled lists and
 * links src/romdata.c everywhere else.
 *
 * THE TABLE STAYS const, which rules out a case reassigning an entry.
 * It has to: the real one belongs in ROM, and dropping the qualifier
 * would move 24 bytes into .data, which is 8 KB shared with the BIOS.
 * So the cases pick their data the way the machine does - BY LEVEL.
 * Each list below is one scenario and a case selects it by setting the
 * level word, which is exactly what $262E4 reads.
 *
 * The lists are the ones these suites already built byte by byte at
 * $1600; this is the same data with the type on it.
 */
#include "romdata.h"

/* THE SINE TABLE IS NOT FIXTURED, and the distinction is the whole
 * point of this file. A respawn list is authored data, so a suite wants
 * its own; cos(i / 64) at amplitude $4000 is arithmetic, and a suite
 * that substituted its own would be testing against a table the game
 * does not have. So this translation unit provides controlled respawn
 * lists and the GENUINE trig table, which tools/romdata.py computes
 * from the formula and checks against $1EDA2 entry by entry.
 *
 * Suites used to stage these bytes into the host image at
 * SIS_SINETAB_ADDR as a hex blob. That was a transcription of the
 * cartridge; this is verified arithmetic, which is strictly better
 * evidence for the same bytes. */
#include "romdata_sine.h"

/* Level 0: ONE POINT WHOSE ATTRIBUTE MATCHES, for the forward scan.
 * A record with +$1D of 7 gives sis_rnear a c1 of 7, this entry's
 * attribute is 7, so the near scan takes it and sis_rfind returns
 * without reaching its own backward walk. Tile 2,3 is $14,$1C once
 * both are index * 8 + 4. */
static const struct sis_respawn_pt fx_lvl0[] = {
    { 0x02, 0x03, 0x07, 0x00 },
    { 0xFF, 0x00, 0x00, 0x00 }
};

/* Level 1: NO ATTRIBUTE THE NEAR SCAN WANTS, for the backward walk.
 * A record with +$1D of 8 gives c1 = 8 and neither entry carries 8, so
 * sis_rnear leaves the $FF sentinel and sis_rfind walks back from the
 * terminator with u5 = 8 - 1 = 7. The LAST entry before the
 * terminator is the one with attribute 7, which is what the reverse
 * order is for. Tile $10,$10 is $84,$84. */
static const struct sis_respawn_pt fx_lvl1[] = {
    { 0x04, 0x05, 0x09, 0x00 },
    { 0x10, 0x10, 0x07, 0x00 },
    { 0xFF, 0x00, 0x00, 0x00 }
};

/* Levels 2 to 5: EMPTY, a bare terminator. A case that wants both
 * scans to find nothing selects one of these rather than arranging for
 * a miss. */
static const struct sis_respawn_pt fx_empty[] = {
    { 0xFF, 0x00, 0x00, 0x00 }
};

const struct sis_respawn_pt *const sis_respawntab[SIS_RESPAWN_LEVELS] = {
    fx_lvl0,
    fx_lvl1,
    fx_empty,
    fx_empty,
    fx_empty,
    fx_empty
};
