/* $12D6E: walks sis_drivetab for a record nothing is using.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

/* IT SITS APART FROM drive.c, which holds all three of its callers, for
 * the reason src/roll.c does: tests/test_drive.c links src/drive.c and
 * stubs this scan to count the calls $12D46 makes and to hand back both
 * a record and the sentinel, and it can only stub a routine whose
 * definition is in a file it does not link.
 */

#include "drivetab.h"

#include <stddef.h>
#include <stdint.h>

#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"

/* $12D6E, tagged for tools/audit.py (FUN_00012d6e).
 *
 * THE FIRST DRIVE RECORD NOTHING IS USING. The 25 records are reached
 * through sis_drivetab, which is a ROM table of 25 pointers rather than
 * an array to index, and a record is free when its status byte is
 * clear. The first one found ends the walk; nothing here ranks them.
 *
 * IT ANSWERS A POINTER WHERE THE ROM ANSWERS A LONG, and the three
 * callers are why: all three are ports already and each passes the
 * record straight on to a routine that wants the type. The ROM's
 * failure is -1 rather than zero, so rom3_12d6e converts on the way
 * out; no drive record can sit at address 0 for that mapping to lose,
 * the array starting at $400A9C.
 *
 * TWENTY-FIVE AND NOT TWENTY-FOUR. $12DA2 compares the counter with
 * $19 AFTER the increment, so the last record is scanned like the rest.
 * A fixture that frees only entry 24 is the one case that separates
 * the two bounds, and the differential has it.
 */
struct sis_drive_rec *sis_freescan(void)
{
    uint8_t i = 0;

    do {
        struct sis_drive_rec *const rec = SIS_AS(
            struct sis_drive_rec,
            at_u32(SIS_DRIVETAB_ADDR + (uint32_t)i * 4u));

        if (rec->status == 0u) {
            return rec;
        }
        i++;
    } while (i != SIS_DRIVEREC_COUNT);

    return NULL;
}
