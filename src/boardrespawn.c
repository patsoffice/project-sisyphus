/* Sisyphus board wiring: the one respawn table.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The $19BAA ground context, which two images need and which used to
 * be written twice: board_rsp.c embedded all 49 fields inside
 * board_19baa, and rom3.c carried a second copy for rom3_1cc62 with
 * 21 of them set. Where they overlapped they AGREED - checked field by
 * field - so this is a drift hazard rather than a bug found, and the
 * cure for one address in two files is one object.
 *
 * SIZE-NEUTRAL, which is worth recording because it looked like it
 * would not be. The "21-field subset" was the whole 528-byte struct
 * with 28 members left zero, not a smaller object, so sharing costs
 * the ROM3 window nothing. Those 28 become real addresses there for
 * the first time; a zero field READ as an address would have faulted
 * and nothing faults, so none of them is on rom3_1cc62's path and
 * filling them is inert.
 *
 * ITS OWN TRANSLATION UNIT for boardsight.c's reason: ROM3 cannot
 * carry board_rsp.c, which holds every board const, and a file with
 * one object in it goes in either image for the cost of the object.
 */
#include "board.h"

#include <stdint.h>

#include "respawn.h"

/* THE FOUR DIRECTION GROUPS AT $401C28, from $1C676's own shape.
 *
 * $1C676 reads all sixteen words and handles them as four groups of
 * four, each group yielding one direction code into sis_dispblock's
 * dir0 through dir3 ($40066C to $400672) and one height into $400674
 * through $40067A. Within a group it compares a PIVOT word against the
 * other three, and the pivot ROTATES: group 0's sits at +$0, group 1's
 * at +$2, group 2's at +$4, group 3's at +$6. That rotation is why the
 * four fields below land at different offsets in their groups, and it
 * is also why these are four cells rather than an array: a rotating
 * pivot means the code treats each group differently, which is four
 * named objects in the source and not blk[i]. $1C68C through $1C69E
 * load all four bases as flat literals, one per address register, and
 * an array would have produced one base and an index.
 *
 * $1CC62 uses exactly these four of the sixteen, one per group, as the
 * corners it interpolates between: it takes two differences, scales
 * them by sub_x and sub_y, and returns a 16.16 height with .c42's word
 * as the whole part.
 *
 * Plain sums below because tools/wirecheck.py returns None on any
 * initializer holding a '(', and a field it cannot parse is skipped
 * rather than checked. */
/* Cell c then word w: the address is base + Cc + Ww, so each wire
 * below reads as grid[c][w] of the 2x2 neighborhood.
 *
 * NO SIS_CT_ASSERTs ON THESE, deliberately. A line comparing SIS_HB_C1
 * against `4 * sizeof(uint16_t)` restates the #define eight lines up
 * and cannot fail; four of them stood here and proved nothing. The two
 * checks that do have content already run: wirecheck proves each wire
 * below against the ROM's own literal at $1CC62, and the map's abut
 * check proves the $20 span, because $401C28 plus $20 has to land on
 * sis_snd_latch at $401C48 exactly. */
#define SIS_HB_C0 0x00u
#define SIS_HB_C1 0x08u
#define SIS_HB_C2 0x10u
#define SIS_HB_C3 0x18u
#define SIS_HB_W0 0x0u
#define SIS_HB_W1 0x2u
#define SIS_HB_W2 0x4u
#define SIS_HB_W3 0x6u

const struct sis_respawn sis_board_respawn = {
    .anim0 = 0x20FDEu, /* $25FCA diff_25fc2 */
    .scr062 = 0x21062u, /* $25C1C diff_25bae */
    .scr_fd2 = 0x20FD2u, /* $25BFA/$260B6 diff_25fc2 */
    .scr_faa = 0x20FAAu, /* diff_25c74 ($25DA2) */
    .scr_fb6 = 0x20FB6u, /* $260A0 diff_25fc2 */
    .scr_15f = 0x215F6u, /* $26050 diff_25fc2 */
    .base0 = SIS_SLOTS_ADDR, /* $25FD0 player slot base */
    .q3bc = SIS_DLIST_ADDR, /* $18F52 queue */
    .t1e2 = SIS_IDMAP_ADDR, /* $18F70 entry table */
    .dis = SIS_SND_DISABLE_ADDR, /* $158B0 */
    .latch = SIS_SND_LATCH_ADDR, /* stand-in; see a40 above */
    .g462 = SIS_RESPAWN_X_ADDR, /* $25928 diff_2591a */
    .g466 = SIS_RESPAWN_Y_ADDR, /* $25936 */
    .g472 = SIS_RESPAWN_ATTR_ADDR, /* $25966 move byte */
    .tab1e = SIS_RESPAWNTAB_ADDR, /* $262EE state-indexed table */
    .d3f4 = SIS_WINDROSE_X_ADDR, /* $25B52 windrose table */
    .d3fc = SIS_WINDROSE_Y_ADDR, /* $25B66 windrose table */
    /* `.disp` STOOD HERE. sis_rbab2 was its last reader and the
     * quantize behind it takes no argument at all, so there is no
     * block base for a board to supply. */
    .g690 = SIS_DISPBLOCK_ADDR +
        SIS_DISP_AT(pub.pub_x), /* $1B9D8 A3 */
    .g692 = SIS_DISPBLOCK_ADDR +
        SIS_DISP_AT(pub.pub_y), /* $1BA34 */
    .g694 = SIS_DISPBLOCK_ADDR +
        SIS_DISP_AT(pub.norm), /* $1BADE third publish word */
    .g696 = SIS_DISPBLOCK_ADDR +
        SIS_DISP_AT(pub.tile_x), /* $1B9EA */
    .g698 = SIS_DISPBLOCK_ADDR +
        SIS_DISP_AT(pub.tile_y), /* $1B9E4 */
    .h97e = SIS_H97E_ADDR, /* $1BA40 */
    .state = SIS_LEVEL_ADDR, /* $262E4 diff_13966 */
    .win = SIS_PLAYFIELD_ADDR, /* $1CB36 video-plus-table base */
    .extb = SIS_REFS_ADDR, /* $1CB04 extent words */
    .t65a = SIS_TSEARCH_BOUNDS_ADDR, /* $1CB5A pointer cell, derefed */
    .ed0a = SIS_RSHIFT_ADDR, /* $1CB40 */
    .eb3a = SIS_RWINDOW_ADDR, /* $1CB30 */
    /* $1CB50 folds +$2C off ed0a; no C reader. */
    .ed36 = SIS_RSHIFT_ADDR + 0x2Cu,
    .ed62 = SIS_RBIAS_ADDR, /* $1CACA */
    .t76e = SIS_RLINKS_ADDR, /* $1CBC4 */
    .stp0 = SIS_RSTEP0_ADDR, /* $1CAF4 base table */
    .stp1 = SIS_RSTEP1_ADDR, /* $1CB00 +$12 parity arm */
    .outb = SIS_HEIGHTGRID_ADDR, /* $1CABE writes all four forward */
    .pib = SIS_LVLREC_ADDR, /* $1CAC4 pi cell, derefed */
    .g6a2 = SIS_DISPBLOCK_ADDR +
        SIS_DISP_AT(pub.slope), /* $1CC98 */
    .g6a4 = SIS_DISPBLOCK_ADDR +
        SIS_DISP_AT(pub.gdelta_0), /* $1CC76 */
    .g6a6 = SIS_DISPBLOCK_ADDR +
        SIS_DISP_AT(pub.gdelta_1), /* $1CC70 */
    /* Each of these four is one word of one group, named by
     * its group and its word index; see the macros above. */
    .c38 = SIS_HEIGHTGRID_ADDR + SIS_HB_C2 + SIS_HB_W0,
    .c42 = SIS_HEIGHTGRID_ADDR + SIS_HB_C3 + SIS_HB_W1,
    .c36 = SIS_HEIGHTGRID_ADDR + SIS_HB_C1 + SIS_HB_W3,
    .c2c = SIS_HEIGHTGRID_ADDR + SIS_HB_C0 + SIS_HB_W2,
    .m69e = SIS_DISPBLOCK_ADDR +
        SIS_DISP_AT(pub.sub_x), /* $1CCE0 muls; +2 is $4006A0 */
    .idx = SIS_PROX_IDX_ADDR, /* $17CC8 diff_prox */
    .r2b = SIS_MARBREC_ADDR, /* $17DB8 marble records */
    .r3b = SIS_ACTORREC_ADDR, /* $17E8C foe records */
    .nslots = SIS_NSLOTS_ADDR, /* $17DAE count word */
    /* `.kill` STOOD HERE WITH SEVEN WIRED ADDRESSES and is gone, one
     * field at a time rather than all at once. `.clear` and `.grant`
     * went first, as arguments. `.q`, `.t1`, `.accflag`, `.t2` and
     * `.t3` went with their callees, once sis_unqueue and sis_award
     * reached their own immediates. `.cnt` and `.base` - $400396 and
     * $400018 - were the last pair, and $15BD0 holds both as
     * instruction literals, so the wiring was transcribing what the
     * routine already knew. */
    .req = {.state = 0x400394u, /* $1397C diff_13966 */
            .flags = 0x40076Au, /* $1396E once-flags */
            .timer = 0x400768u, /* $13A0C entry timer */
            .rec = SIS_DRIVEREC_ADDR, /* $13A1C 25 stride-$56 */
            .rstab = SIS_RINGOFFS_ADDR + 0x10u, /* $13A6E class sound table */
            .scr0b = 0x1D766u, /* $13A48 flavor $0B */
            .scr0d = 0x1D7ACu, /* $13A58 flavor $0D */
            .script = {.rom0 = 0x20C14u, /* $12954 anim base */
                       .dis = SIS_SND_DISABLE_ADDR,
                       .latch = SIS_SND_LATCH_ADDR,
                       .cnt75c = SIS_RECCOUNT_ADDR, /* $129D6 flavor-6 */
                       .clr75e = SIS_RAM_75E_ADDR, /* $129D0 */
                       .base = SIS_SLOTS_ADDR, /* $12AE6 */
                       .nslots = SIS_NSLOTS_ADDR, /* $12B4C */
                       .stab = 0x1EF5Au, /* $12D1C opcode $12 */
                       .w44a = SIS_DRIVE_CURSORS_ADDR, /* $129F0 flavor-3 */
                       .w456 = SIS_DRIVE_COUNTS_ADDR, /* $129FA */
                       .w44e = SIS_DRIVE_CURSORS_ADDR + 0x4u, /* $12A02 */
                       .w458 = SIS_DRIVE_COUNTS_ADDR + 0x2u, /* $12A0C */
                       .w452 = SIS_DRIVE_CURSORS_ADDR + 0x8u, /* $12A14 */
                       .w45a = SIS_DRIVE_COUNTS_ADDR + 0x4u, /* $12A1E */
                       /* .pub HELD NINE ADDRESSES AND IS GONE. Every
                        * one was a fact about the board, which is why
                        * board.h's BOARD_PUBREQ carried the same nine
                        * in a different spelling; src/slots.c names
                        * them itself now and sis_pubreq takes only a
                        * slot. */
                       },
                       /* .rec named the same four cells as
                        * literals - $400974 at $12F7E, $40075C at
                        * $12FA4, $4003BC at $18F52 and $1F0E2 at
                        * $18F70. sis_recctl reads them out of the
                        * map now. */
            .sp3 = {.lvl = 0x400394u, /* $186BE gates on 3 */
                    .slots = SIS_SLOTS_ADDR, /* $186C8 */
                    .nslots = SIS_NSLOTS_ADDR, /* $18700 */
                    .t6 = SIS_LVL3_SEL0_ADDR, /* $1872C */
                    .t7 = SIS_LVL3_WORD2_ADDR, /* $18748 */
                    .t8 = SIS_LVL3_BYTE4_ADDR, /* $1876E */
                    .t9 = SIS_LVL3_BYTE5_ADDR, /* $1877E */
                    .t11 = SIS_LVL3_WORD6_ADDR, /* $18798 */
                    .t9b = SIS_LVL3_SEL1_ADDR, /* $187B8 */
                    .rec = SIS_ROWREC_ADDR, /* $18714/$187D0 36x$10 */
                    .q = SIS_DLIST_ADDR, /* $18F52 */
                    .t1 = SIS_IDMAP_ADDR, /* $18F70 */
                    /* `.disp` went with sis_pubrec's argument. */
                    .go = SIS_RAM_760_ADDR, /* $186B0 */
                    .go64 = SIS_RAM_764_ADDR, /* $186B6 */
                    .rng = 0x4003A6u}}, /* $13AA2 */
};
