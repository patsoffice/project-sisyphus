/* $1281C: the shadow gate, which decides whether the sight builder runs.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THIS FILE USED TO BE sight.c and gave the name up to $264AA, the
 * routine it calls, once that was ported: see src/sight.c.
 *
 * ITS OWN FILE BECAUSE $264AA FOLLOWS IT. The gate decides whether a
 * record casts a shadow and hands the ones that do to the sight builder
 * at $264AA, which is the next routine in this chain and will land
 * beside it. setup.c is $259B4's own work, bringing a slot to its
 * starting state, and this is not that however often $259B4 calls it.
 */

#include <stddef.h>
#include <stdint.h>

#include "sight.h"

#include "mobrec.h"
#include "players.h"
#include "romdata.h" /* sis_sightrow, the three step patterns */
#include "recmap.h" /* the typed cells: sis_slots */
#include "romcall.h"

/* $1281C, tagged for tools/audit.py (FUN_0001281c).
 *
 * Clear the record's shadow flag, decide from its screen y whether it
 * casts one at all, and if it does set the flag and hand the record to
 * the builder.
 *
 * THE WINDOW IS LOPSIDED AND BOTH ENDS ARE OFF BY ONE from the obvious
 * reading. $12830 compares a `moveq -0x10` against the word and takes
 * `bge` OUT, so -$10 itself fails and -$F passes; $12834's `cmpi.w
 * #0x100` with `bge` out puts $FF in and $100 out. Neither end is the
 * inclusive bound it looks like, and a port with one `>=` too many
 * still reads correctly in the middle of the range.
 *
 * THE FLAG IS INVERTED, and reading it as "is a player" is the natural
 * mistake. $12842 and $1284C compare the record against the two player
 * slots and $12856 clears D1 when it is NEITHER; $1285C then takes
 * `seq` on that and $1285E negates, so the long pushed at $12860 is 1
 * for a record that is NOT a player slot and 0 for one that is.
 *
 * $12828's `andi.w #-1` is not modeled: masking a word with $FFFF
 * changes nothing and only sets the flags, which the compare that
 * follows sets again.
 */
void sis_gate(struct sis_player_rec *rec)
{
    int16_t y;

    /* CLEARED BEFORE THE WINDOW IS READ, in that order: $12820 is the
     * first instruction after the frame read, so a record that fails
     * the window comes back clear whatever it held on entry. */
    rec->shadow = 0;

    y = rec->trail[0].w.row;
    if (y <= -0x10 || y >= 0x100)
        return;

    rec->shadow = 1;
    /* STRAIGHT TO THE PORT, because $264AA is one now. Going through
     * sis_rom_264aa still worked, since the entry patch lands back in
     * our own shim, but `make audit` rejects it: a ROM-call declaration
     * for a routine we have substituted is stale by definition, and the
     * jump it costs buys nothing.
     *
     * IT COSTS test_setup A SEAM. That file asserted the boolean below
     * by stubbing the ROM call and reading the argument; with the call
     * direct there is nothing to stub, so the check moved to the
     * builder's own effect. */
    sis_sight((struct sis_mob_head *)rec,
              (int16_t)(rec != &sis_slots[0] && rec != &sis_slots[1]));
}
