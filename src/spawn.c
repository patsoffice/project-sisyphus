/* $18E6C: queue a spawn for a (type, index) pair.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdint.h>

#include "spawn.h"

#include "recmap.h" /* the typed cells: sis_dlist, sis_olist */
#include "romcall.h"

/* The display list's last index, which is NOT its last byte. $18EA4 and
 * $18ED4 bound the scan at base + $1F, so the scan gives up at index 31
 * of a 32-byte list; $18F2A bounds the shift one lower, at base + $1E,
 * so a copy writes index 31 at the most and never runs off the end.
 * The two bounds differ by one ON PURPOSE and spelling them as one
 * number is how a port writes past the list. */
#define DLIST_SCAN_END 0x1F
#define DLIST_COPY_END 0x1E

/* $18E6C, tagged for tools/audit.py (FUN_00018e6c).
 *
 * Take a free object list entry, write the (type, index) pair into it,
 * and splice its index into the display list at the point the ordering
 * puts it.
 *
 * THE STAGED RECORD IS A WHOLE OBJECT, and its size is the proof.
 * $18E6C opens `link.w A6,#-$E`, which reserves FOURTEEN bytes, and
 * $18E90 passes the base of them to $1B12A. $18E88 and $18E8C fill in
 * only the first two, so the kind and index are what this routine
 * supplies and the other twelve are what $1B12A computes: the extents
 * it derives from the kind. A `uint8_t pair[2]` here is not a smaller
 * version of that, it is a buffer overrun - $1B12A wrote twelve bytes
 * past it and through this function's own return address, which the
 * effects oracle caught as an address error at the `rts`.
 *
 * SO THE $E IS SAID TWICE. The object list's stride gives 14 and this
 * frame gives 14, from different instructions, and struct sis_obj is
 * what both of them are describing.
 *
 * THE ROM'S TABLE AT $1F0E2 IS NOT CARRIED. $18EB8 indexes it by the
 * list entry after an `asl.l #2`, and every one of its 31 longs is
 * $4001DC + i * $E: the object list's own base and stride, which is to
 * say `&sis_olist[entry]`. Checked entry by entry, and entry 31 is
 * $400380, whose record ends exactly at the $1B2 bound. A table whose
 * contents are a base and a stride holds nothing the array does not, so
 * this computes the pointer rather than emitting the table.
 */
void sis_spawnrec(int32_t type, int32_t index)
{
    struct sis_obj staged;
    uint8_t kind = (uint8_t)type;
    uint8_t which = (uint8_t)index;
    int16_t at;
    uint8_t i;

    /* THE OTHER TWELVE BYTES ARE LEFT ALONE, as the ROM leaves them:
     * $18E88 and $18E8C write the two and nothing clears the rest
     * before $1B12A fills it. Zeroing them here would be a write Atari
     * does not make, and the oracle compares every write. */
    staged.kind = kind;
    staged.index = which;
    sis_rom_1b12a(&staged);

    /* WHERE IT BELONGS IN THE LIST. Three ways out, in the ROM's own
     * order: a terminator, the end of the list, or an entry the
     * comparison puts after this one. */
    for (at = 0;; at++) {
        if (sis_dlist[at] == 0xFF)
            break;
        if (at >= DLIST_SCAN_END)
            break;
        if (sis_rom_1a80a(&sis_olist[sis_dlist[at]], &staged) != 0)
            break;
    }
    if (at >= DLIST_SCAN_END)
        return;

    /* A FREE ENTRY, or nothing to do. $18EE2 tests before it steps, so
     * the search covers 0 through 30 and gives up on the 31st. The ROM
     * reads one byte past the array on that last turn and then returns
     * whatever it finds; the read cannot change the answer, so it is
     * not reproduced. */
    for (i = 0; i < SIS_OLIST_COUNT && sis_olist[i].kind != 0; i++)
        ;
    if (i >= SIS_OLIST_COUNT)
        return;

    sis_olist[i].kind = kind;
    sis_olist[i].index = which;

    /* MAKE ROOM, FROM THE BACK. $18F06 skips the shift when the
     * insertion point is already the terminator, since there is nothing
     * above it to move. */
    if (sis_dlist[at] != 0xFF) {
        int16_t last;

        for (last = (int16_t)(at + 1); last < DLIST_SCAN_END; last++)
            if (sis_dlist[last] == 0xFF)
                break;
        for (last--; last >= at; last--)
            if (last < DLIST_COPY_END)
                sis_dlist[last + 1] = sis_dlist[last];
    }
    sis_dlist[at] = i;
}
