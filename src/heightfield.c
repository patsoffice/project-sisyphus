/* The height field: what the terrain is doing under a record.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THE ECOSYSTEM, so that the routines arriving here later land next to
 * the state they share rather than in a module named after one of them.
 * The chain runs:
 *
 *   $1BAB2  aim the query at a record's position        (this file)
 *   $1BB50  split that point into a tile and a sub-tile
 *   $1CABA  refill the $401C28 samples for the new tile
 *   $1C676  rank the eight candidates around the tile
 *   $160F6  pick which of them is support
 *   $1CC62  interpolate the samples into a ground height
 *
 * The state they pass between them is the group at $400674-$4006A0:
 * eight height words, four direction codes naming the edge each height
 * belongs to, the tile and sub-tile pairs, and the query point itself.
 * The map's note for sis_height0 is the evidence that those eight are
 * eight VARIABLES and not an array: $1C676 normalizes them with eight
 * separate `sub.w` against eight absolute addresses, reloading the
 * reference height before every one.
 *
 * IT IS NOT THE WINDROSE, which is the other group of eight in this
 * game and the easy mistake. $25B40 and the $1D3F4/$1D3FC tables hold
 * eight DIRECTION VECTORS that $1C014 projects around a slot's screen
 * origin to orient it: that is screen space, and it is drawing. These
 * eight are HEIGHTS sampled around the tile a record stands on, in
 * world space, and what reads them is support and collision. The two
 * families both have eight members, both sit in the $4006xx block and
 * are otherwise unrelated.
 *
 * Nor is it the terrain CHAIN behind $16EC6, which decodes and paints
 * tiles. That one draws the ground; this one answers questions about
 * it.
 */

#include <stdint.h>

#include "heightfield.h"
#include "records.h"
#include "romcall.h"

/* $1BAB2: point the height query at a record, and rebuild the window
 * under it if that moved it to a new tile.
 *
 * Written from the disassembly ($1BAB2-$1BB06, 18 instructions), not
 * from the copy in old-ports/. Nothing came across from that copy; it
 * is cited below only where the ROM disagrees with it.
 *
 * THE ROUTINE IS A CACHE CHECK, and reads as one now that the cells it
 * works through are variables rather than addresses:
 *
 *   - It publishes three words out of the record into the three cells
 *     the height code reads: the x and y of the point being asked
 *     about, and the height the eight candidates are measured from.
 *   - $1BB50 takes that point apart into a tile and a position within
 *     it. The map's note for $400690 says so, and $1BB76 is the proof:
 *     `asr.w #0x3`, an ARITHMETIC shift, which is why these three
 *     cells are int16_t and not uint16_t.
 *   - If the tile changed, $1CABA refills the samples. That is 150
 *     instructions and stays in the ROM for now.
 *
 * WHY sis_setup WRITES $FFFF FIRST. $259B4 stores $FFFF into both tile
 * cells immediately before calling this, which I described there as
 * invalidating the cache without being able to show the mechanism.
 * This is the mechanism: $FFFF is not the tile of any real point, so
 * the comparison below always differs and $1CABA always runs. A
 * spawning marble gets its samples built rather than inheriting
 * whatever the last query left behind.
 *
 * ONE ARGUMENT, AND IT IS A RECORD HEAD, NOT A PLAYER RECORD.
 * `movea.l (0xc,SP),A1` at $1BAB6 reads it: `movem.l {D3 D2},-(SP)`
 * pushed 8 bytes and the return address is 4 more, so $C(SP) is the
 * first argument and there is no second. THE OLD PORT HAD THIS RIGHT,
 * as `sis_rbab2(const struct sis_rec_head *h)`, const included; the
 * `sis_pubsplit` next to it in old-ports is the port of $1BB50, the
 * zero-argument quantize this one calls, and not of this routine.
 *
 * The head is the type because +$C, +$10 and +$14 are all it touches,
 * and those three are in sis_rec_head. That is not a convenience: five
 * record types reach this routine ($15A12, $1B9CC, $251DE, $29CCE and
 * $259B4's player records), and the head is exactly what they share.
 * Taking a player record would have compiled and then lied.
 */

/* FASTER THAN THE ROM, AND NOT -O2. Measured with check-cycles over
 * twelve paired calls: ours 503 cycles against Atari's 507, a body of
 * 491 at 0.96x with a 12-cycle wrapper. At -O2 it goes the wrong way,
 * 513 and a body of 501, so this stays at -Os.
 *
 * WHERE THE 4% COMES FROM, since a port being faster wants explaining
 * before it is believed: the ROM reaches each of the three fields with
 * `lea (0xN,A1),A0` and then `move.w (A0),...`, spending an address
 * register and an instruction per field, where GCC writes the
 * displacement into the move. Three fields, three saved instructions.
 * That is Atari's compiler being worse at addressing than GCC, not a
 * cleverness of ours, and it is the only reason the numbers differ:
 * the instruction COUNT is otherwise the same and so is the order.
 *
 * IT MATTERS MORE HERE THAN THE RATIO SUGGESTS. Ten direct call sites
 * in six routines plus nine computed ones through $121B8, and 60 calls
 * inside the 12-call ab_sub window, so this is entered constantly
 * during play rather than once a level like $259B4. A few per cent
 * either way is multiplied by that rate. */
/* $1BAB2, tagged for tools/audit.py (FUN_0001bab2). CONST because the
 * routine only reads the record, which is also how the old port had it. */
void sis_query_point(const struct sis_rec_head *rec)
{
    /* READ BEFORE, COMPARED AFTER. The ROM reads both into D3 and D2
     * at $1BABA and $1BAC0, before the publishing stores, because
     * $1BB50 is about to overwrite them. */
    uint16_t was_x = sis_tile_x;
    uint16_t was_y = sis_tile_y;

    sis_pub_x = rec->pos_x.w.whole;
    sis_pub_y = rec->pos_y.w.whole;
    sis_norm = rec->ground.w.whole;

    sis_rom_1bb50();

    /* $1BAEA-$1BAFA: `bne` on the x, then `beq` past the call on the
     * y, which is one `or` of two inequalities. Either axis having
     * moved to a new tile refills the samples. */
    if (sis_tile_x != was_x || sis_tile_y != was_y)
        sis_rom_1caba();
}
