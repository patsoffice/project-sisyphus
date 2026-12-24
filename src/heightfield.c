/* The height field: what the terrain is doing under a record.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THE ECOSYSTEM, so that the routines arriving here later land next to
 * the state they share rather than in a module named after one of them.
 * The chain runs:
 *
 *   $1BAB2  aim the query at a record's position        (this file)
 *   $1BB50  split that point into a tile and a sub-tile (this file)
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

/* $1BB50: take the published point apart into the tile it falls in, how
 * far into that tile it sits, and which diagonal half of it.
 *
 * Written from the disassembly, $1BB50-$1BBA8, eighteen instructions
 * and no arguments: the published point is already in the cells and so
 * is everywhere the answer goes. Zero arity is the whole interface,
 * which is what the pub cells exist for.
 *
 * THE SLOPE WORD IS THE INTERESTING ONE. $1BB8C stores 1 and $1BBA2
 * clears it when sub_y is below sub_x, which splits the tile along its
 * diagonal: the two triangles are the two surfaces a square of a height
 * field actually has, and $1CC62 is the only reader, picking a
 * different pair of gradients for each half. Written as a comparison
 * rather than the ROM's set-then-maybe-clear because that is what the
 * branch means; the stored value is identical either way.
 *
 * A WORD, NOT A BYTE, and the map's note for $4006A2 records what that
 * cost: `move.w #1` puts the 1 in the ODD byte, so a byte read of
 * $4006A2 is the zero half every time. The cell is a uint16_t here so
 * the question cannot come up again.
 *
 * THE ROM READS EACH PUBLISHED WORD TWICE, at $1BB50 and $1BB70 for x
 * and $1BB60 and $1BB7E for y, once to mask and once to shift. We read
 * each once into a local and GCC keeps it in a register, which is
 * fewer instructions for identical writes. The cycle row below says
 * what that is worth.
 */
/* $1BB50, tagged for tools/audit.py (FUN_0001bb50).
 *
 * 231 cycles against the ROM's 243 from a planted call, 0.95x, and the
 * twelve come from reading each published word once where the ROM reads
 * it twice. -O2 WAS MEASURED AND CHANGES NOTHING: 231 either way, there
 * being no loop and no call for it to work on, so the attribute would
 * be noise with a number attached.
 *
 * It also made its caller faster. $1BAB2 was 523 cycles planted while
 * this was still Atari's and is 487 now, because the twelve saved here
 * are inside that window too. */
void sis_quantize(void)
{
    int16_t x = sis_pub_x;
    int16_t y = sis_pub_y;

    /* `andi.w #0x7` at $1BB56 and $1BB66. The mask makes these 0 to 7
     * even for a point left of or above the origin, where the shift
     * below goes negative: -1 & 7 is 7, which is the far side of the
     * tile at -1, and that is the arithmetic the ROM relies on. */
    sis_sub_x = (uint16_t)(x & 7);
    sis_sub_y = (uint16_t)(y & 7);

    /* `asr.w #0x3` at $1BB76 and $1BB84, ARITHMETIC, which is why the
     * published point is signed. A logical shift would put a point one
     * pixel left of the origin in tile 8191 instead of tile -1. */
    sis_tile_x = (uint16_t)(x >> 3);
    sis_tile_y = (uint16_t)(y >> 3);

    /* $1BB94-$1BBA2: 1 when sub_y is at or above sub_x, 0 below. */
    sis_slope = sis_sub_y >= sis_sub_x ? 1u : 0u;
}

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
 * This is the mechanism: $FFFF is tile -1 in both axes, which the
 * start positions are nowhere near, so
 * the comparison below differs and $1CABA runs. A spawning marble gets
 * its samples built rather than inheriting whatever the last query left
 * behind.
 *
 * NOT A UNIVERSAL SENTINEL, though, and now that sis_quantize is ours
 * the arithmetic says why: -1 >> 3 is -1, so a point anywhere in the
 * eight pixels left of and above the origin quantizes to exactly
 * $FFFF and would match. test_heightfield case J holds that, next to
 * case I which holds the sentinel working. It does not arise because
 * start_coord puts every start position well inside the board, which
 * is a fact about the level data rather than about the sentinel.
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
 * twelve paired calls: ours 479 cycles against Atari's 507, a body at
 * 0.92x. At -O2 it goes the wrong way, so this stays at -Os.
 *
 * IT WAS 503 UNTIL $1BB50 CAME BACK. Twenty-four of the twenty-eight
 * now separating us from the ROM are the quantize's, earned inside this
 * window because this is what calls it. A chain gets faster at its head
 * as its tail arrives, so a ratio recorded here is only true for the
 * set of routines substituted when it was taken.
 *
 * WHERE ITS OWN SHARE COMES FROM, since a port being faster wants
 * explaining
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

    sis_quantize();

    /* $1BAEA-$1BAFA: `bne` on the x, then `beq` past the call on the
     * y, which is one `or` of two inequalities. Either axis having
     * moved to a new tile refills the samples. */
    if (sis_tile_x != was_x || sis_tile_y != was_y)
        sis_rom_1caba();
}
