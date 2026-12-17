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

const struct sis_respawn sis_board_respawn = {
    .anim0 = 0x20FDEu, /* $25FCA diff_25fc2 */
    .scr062 = 0x21062u, /* $25C1C diff_25bae */
    .scr_fd2 = 0x20FD2u, /* $25BFA/$260B6 diff_25fc2 */
    .scr_faa = 0x20FAAu, /* diff_25c74 ($25DA2) */
    .scr_fb6 = 0x20FB6u, /* $260A0 diff_25fc2 */
    .scr_15f = 0x215F6u, /* $26050 diff_25fc2 */
    .base0 = 0x400018u, /* $25FD0 player slot base */
    .q3bc = 0x4003BCu, /* $18F52 queue */
    .t1e2 = 0x1F0E2u, /* $18F70 entry table */
    .dis = 0x4003B8u, /* $158B0 */
    .latch = 0x401C48u, /* stand-in; see a40 above */
    .g462 = 0x400462u, /* $25928 diff_2591a */
    .g466 = 0x400466u, /* $25936 */
    .g472 = 0x400472u, /* $25966 move byte */
    .tab1e = 0x1EF1Au, /* $262EE state-indexed table */
    .d3f4 = 0x1D3F4u, /* $25B52 windrose table */
    .d3fc = 0x1D3FCu, /* $25B66 windrose table */
    /* +$10/+$12/+$16/+$18/+$1E/+$20/+$22 land exactly on
     * the g690..g6a2 cells below; readers at
     * $1C676/$1B5C2/$160F6 confirm the block. */
    .disp = SIS_DISPBLOCK_ADDR + 0x16u,
    .g690 = 0x400690u, /* $1B9D8 A3 */
    .g692 = 0x400692u, /* $1BA34 */
    .g694 = 0x400694u, /* $1BADE third publish word */
    .g696 = 0x400696u, /* $1B9EA */
    .g698 = 0x400698u, /* $1B9E4 */
    .h97e = 0x40097Eu, /* $1BA40 */
    .state = 0x400394u, /* $262E4 diff_13966 */
    .win = 0xA00000u, /* $1CB36 video-plus-table base */
    .extb = 0x400478u, /* $1CB04 extent words */
    .t65a = 0x40065Au, /* $1CB5A pointer cell, derefed */
    .ed0a = 0x1ED0Au, /* $1CB40 */
    .eb3a = 0x1EB3Au, /* $1CB30 */
    /* $1CB50 folds +$2C off ed0a; no C reader. */
    .ed36 = 0x1ED36u,
    .ed62 = 0x1ED62u, /* $1CACA */
    .t76e = 0x40076Eu, /* $1CBC4 */
    .stp0 = 0x24B3Au, /* $1CAF4 base table */
    .stp1 = 0x24B4Cu, /* $1CB00 +$12 parity arm */
    .outb = 0x401C28u, /* $1CABE output block */
    .pib = 0x400474u, /* $1CAC4 pi cell, derefed */
    .g6a2 = 0x4006A2u, /* $1CC98 */
    .g6a4 = 0x4006A4u, /* $1CC76 */
    .g6a6 = 0x4006A6u, /* $1CC70 */
    /* $1CC62 maps the $401C28 block: c36=$36, c38=$38,
     * c2c=$2C, c42=$42. */
    .c38 = 0x401C38u,
    .c42 = 0x401C42u,
    .c36 = 0x401C36u,
    .c2c = 0x401C2Cu,
    .m69e = 0x40069Eu, /* $1CCE0 muls; +2 is $4006A0 */
    .idx = 0x40046Au, /* $17CC8 diff_prox */
    .r2b = 0x4009A4u, /* $17DB8 marble records */
    .r3b = 0x401302u, /* $17E8C foe records */
    .nslots = 0x400396u, /* $17DAE count word */
    .kill = {.q = 0x4003BCu, /* $18F52 */
             .t1 = 0x1F0E2u, /* $18F70 */
             .cnt = 0x400396u, /* $15C38 count word */
             .accflag = 0x40039Cu, /* $2861C accum bit */
             .t2 = 0x23CD4u, /* $285C2 award deltas */
             .t3 = 0x23CF6u, /* $285DE award longs */
             .base = 0x400018u, /* $15C02 player base */
             .clear = 0,
             .grant = 0}, /* rstep never arms kill */
    .req = {.state = 0x400394u, /* $1397C diff_13966 */
            .flags = 0x40076Au, /* $1396E once-flags */
            .timer = 0x400768u, /* $13A0C entry timer */
            .rec = 0x400A9Cu, /* $13A1C 25 stride-$56 */
            .rstab = 0x1EF42u, /* $13A6E class sound table */
            .scr0b = 0x1D766u, /* $13A48 flavor $0B */
            .scr0d = 0x1D7ACu, /* $13A58 flavor $0D */
            .script = {.rom0 = 0x20C14u, /* $12954 anim base */
                       .dis = 0x4003B8u,
                       .latch = 0x401C48u,
                       .cnt75c = 0x40075Cu, /* $129D6 flavor-6 */
                       .clr75e = 0x40075Eu, /* $129D0 */
                       /* Never read in script.c; display
                        * convention like rsp_publish. */
                       .disp = SIS_DISPBLOCK_ADDR + 0x16u,
                       .base = 0x400018u, /* $12AE6 */
                       .nslots = 0x400396u, /* $12B4C */
                       .stab = 0x1EF5Au, /* $12D1C opcode $12 */
                       .w44a = 0x40044Au, /* $129F0 flavor-3 */
                       .w456 = 0x400456u, /* $129FA */
                       .w44e = 0x40044Eu, /* $12A02 */
                       .w458 = 0x400458u, /* $12A0C */
                       .w452 = 0x400452u, /* $12A14 */
                       .w45a = 0x40045Au, /* $12A1E */
                       .pub = {.disp = SIS_DISPBLOCK_ADDR + 0x16u,
                               .req970 = 0x400970u, /* $13380 */
                               .req974 = 0x400974u, /* $13388 */
                               .h97e = 0x40097Eu, /* $133B2 */
                               /* $26B6A's cursor and $26B76's
                                  clamp: the generated map's run,
                                  not two literals a comment tied
                                  to board.c's own macros. */
                               .q = SIS_DISPQ_ADDR,
                               .qcap = SIS_DISPQ_ADDR + 7u,
                               .aw = 0x1DF18u, /* $1342E award map */
                               .p92 = 0x21192u, /* $13418 identity */
                               .emit = BOARD_EMIT},
                       .spawn = {.scratch = 0x400A00u,
                                 .ext = BOARD_SPAWN_BOX,
                                 .q = 0x4003BCu,
                                 .qend = 0x4003DBu,
                                 .spawn = 0x4001DCu,
                                 .send = 0x40038Eu,
                                 .btab = 0x1F0E2u}},
                       /* .rec named the same four cells as
                        * literals - $400974 at $12F7E, $40075C at
                        * $12FA4, $4003BC at $18F52 and $1F0E2 at
                        * $18F70. sis_recctl reads them out of the
                        * map now. */
            .sp3 = {.lvl = 0x400394u, /* $186BE gates on 3 */
                    .slots = 0x400018u, /* $186C8 */
                    .nslots = 0x400396u, /* $18700 */
                    .t6 = 0x243E6u, /* $1872C */
                    .t7 = 0x242C6u, /* $18748 */
                    .t8 = 0x24406u, /* $1876E */
                    .t9 = 0x2442Au, /* $1877E */
                    .t11 = 0x2444Eu, /* $18798 */
                    .t9b = 0x243F6u, /* $187B8 */
                    .rec = 0x401650u, /* $18714/$187D0 36x$10 */
                    .q = 0x4003BCu, /* $18F52 */
                    .t1 = 0x1F0E2u, /* $18F70 */
                    .disp = SIS_DISPBLOCK_ADDR + 0x16u, /* $1BB28 */
                    .go = 0x400760u, /* $186B0 */
                    .go64 = 0x400764u, /* $186B6 */
                    .rng = 0x4003A6u}}, /* $13AA2 */
};
