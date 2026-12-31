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
 *   $1CABA  refill the $401C28 samples for the new tile   (this file)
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

#include <stddef.h>
#include <stdint.h>

#include "cpuops.h"
#include "mathops.h"  /* sis_labs, $1216A */
#include "marble.h"  /* sis_marble_despawn, $1CD00's kill */
#include "heightfield.h"
#include "level.h"
#include "membus.h"   /* SIS_AT and the big-endian readers */
#include "mobrec.h"   /* struct sis_enemy_rec, the type $29 tile pair */
#include "players.h"
#include "recmap.h"   /* the typed cells: sis_pub_x, sis_tile_x, sis_slots */
#include "romcall.h"
#include "romdata.h"
#include "setup.h"   /* sis_rspawn, $1CD00's slot arm */
#include "sndcue.h"  /* sis_sound_request and sis_15884, the cues */

/* $1CABA, tagged for tools/audit.py (FUN_0001caba).
 *
 * Refill the four corner heights of each tile in the 2x2 neighborhood
 * the query sits on. Written from $1CABA-$1CC60, 150 instructions.
 *
 * THE SCREEN IS ISOMETRIC AND THAT IS THE WHOLE SHAPE OF IT. A tile's
 * position becomes a DIAGONAL ROW, tile_y + tile_x, and a column along
 * it, which is why $1CADE through $1CAF2 mix the two tile indices
 * rather than indexing a rectangular grid. Everything downstream is
 * indexed by that pair: the row picks a reference height and a screen
 * offset, the column picks where in the packed playfield word the
 * tile's terrain code sits.
 *
 * EVERY TABLE IS A TABLE, not a base address. The five it walks are in
 * romdata.h, transcribed by tools/romdata.py, and the parity arms the
 * ROM reaches with `lea (0x12,A6),A6` and `addi.w #0x16,D0w` are the
 * first index of a [2][N].
 *
 * HOW FAR THIS REACHES, AND NOT ENTIRELY INTO THE PLAYFIELD.
 * sis_pf_rowbase IS A TABLE AND NOT A FORMULA, which is the correction
 * this paragraph exists to carry: `$4E + $80 x pair` holds for entries
 * 0 through 62 and stops dead there. Entry 63 is $2400, a jump of
 * $4B2, and entries 63 through 118 step $36 to a last base of $2F9A,
 * then $FFFF. 119 entries, which tools/romdata.py carries as
 * PFROW_LEN.
 *
 * SO THE OLD ARITHMETIC HERE WAS WRONG TWICE. It read `pair reaches 79
 * and the last byte touched is $4E + $80 x 79 + $37 = $2805`, but
 * entry 79 is in the second band at $2400 + 16 x $36 = $2760, and it
 * said `motion-object RAM starts at $A03000` when the board's region
 * table reads Playfield $A00000+$2000, Mob $A02000+$1000 and Alpha
 * $A03000+$1000. $A03000 is the CHARACTER layer, which is also what
 * src/bios.h's `$2572 and $3520 blit into video RAM at $A03000` was
 * describing all along.
 *
 * WHICH MEANS THE HIGH BAND ADDRESSES MOTION-OBJECT RAM, deliberately.
 * That region is EIGHT BANKS of $200, each four 64-word streams at
 * +$000, +$080, +$100 and +$180, and the bank select is bits 3 to 5 of
 * the $860001 latch. The game page-flips banks 0 and 1 only, $A02000
 * and $A02200, so banks 2 through 7 are addressable and never scanned:
 * $A02400 to $A02FFF, which is the $C00 the high band writes into.
 *
 * THE TWO STRIDES ARE TWO ROW WIDTHS, not one table changing its mind.
 * $80 is a playfield row, 64 cells of a word each. $36 is exactly what
 * $1A444's other callee emits per call: $1A9CC packs 44 TEN-BIT values
 * into 54 bytes, 8 per 10 bytes, from 8-byte source records that step
 * $160 = 44 x 8 a row. Measured by planting $3FF in all eight source
 * slots of a live call and reading back ten $FF bytes and nothing
 * past them.
 *
 * TEN BITS IS THE PALETTE INDEX, the board's shared 1024-entry space,
 * so $1A9CC packs PENS. It is named the pen row packer for that;
 * diff_1a9cc.rhai called it `the terrain strip packer`, which was our
 * own name and the wrong noun.
 *
 * WHAT CHECKS IT ON THE BOARD, said here because the arrangement is
 * unusual and a reader should not have to reconstruct it. TWO oracle
 * rows, because the host test below compiles the C and the board runs
 * the assembly:
 *
 *   check-effects  the $1CABA row, planting the game's own calls at the
 *                  real call site. Evidence about what the game
 *                  REACHES, and it needed `also` to name sis_heightgrid
 *                  back into the compared set: the block is above the
 *                  stack floor, which two notes in that file said put
 *                  the routine beyond reach. What is true is that the
 *                  band cannot be compared GENERALLY, because the
 *                  game's stack spills into it; a spill only matters
 *                  INSIDE a window, and this routine calls nothing.
 *   check-grid     oracle_grid.rhai, poking the query tile to reach all
 *                  five arms of the class dispatch. Evidence about what
 *                  the CODE does.
 *
 * NEITHER SUBSUMES THE OTHER, measured rather than assumed: of twelve
 * deliberate breaks the first caught seven and the second eleven, and
 * only together do they cover all twelve. The one break that defeated
 * both until a tile was hunted for it was a single `clr.w` on the
 * profile arm's fourth corner.
 *
 * 2195 CYCLES AGAINST THE ROM'S 2305, 0.95x, from a planted call at
 * frame 370. The C below, which is what this started as and still
 * specifies, reaches 2501 and 1.08x; two changes got it that far from
 * 1.13x and both are marked where they happen, the playfield row base
 * added to a pointer rather than to an integer, worth 80, and the step
 * arm picked by ternary rather than by index, worth 28 more.
 *
 * THAT CAME OUT OF PROFILING THE PLANTED CALL PER INSTRUCTION, which is
 * the only way the split reads correctly. `m.step()` is one cycle, so a
 * script can attribute every cycle to the PC that spent it; the totals
 * agree with check-cycles-planted on both legs. What that said, and
 * counting instructions off the listing did not, is that 78 of the
 * original 304-cycle gap was in the FIXED prologue rather than in the
 * four-corner walk, so the first two wins were prologue work.
 */
#ifdef __m68k__
/* THE 68010 ARM, AND WHAT IT IS FOR. Everything above describes the C
 * below, which is the specification and the only arm the host test
 * compiles. This one is the same walk written in the instructions GCC
 * would not select, and it exists because three of them are not
 * reachable from any C:
 *
 *   - `(A6)+` through the step triple. GCC's m68k backend does not
 *     generate auto-increment addressing; the cost model does not
 *     account for it, so a struct walk gets `(d16,An)` and an `addq`.
 *   - `adda.w` onto a cursor, where `p + (int16_t)n` gets the correct
 *     but slower `lea (0,An,Dn:w),An`.
 *   - FOUR BASES HELD ACROSS THE WALK. The row table, the extract
 *     table, the class table and the link table are reloaded every
 *     corner in both the C and the ROM, because neither GCC nor Atari's
 *     compiler had the registers. Holding the first three is the single
 *     largest item here and it is not a code-generation trick: it is
 *     having one more register than the C body can keep.
 *
 * THE REGISTER ASSIGNMENT IS THE ROM'S WHERE IT CAN BE, so the two read
 * side by side in Ghidra: A4 is the reference row, A5 the output
 * cursor, D4 the diagonal row, D3 the corner counter, D2 the row bound.
 * It diverges where we hold something Atari did not - A1, A2 and D7
 * carry the three bases, and A3 is the step cursor Atari keeps in A6.
 *
 * WHAT CHECKS IT is the two oracle rows named above, NOT the host test:
 * test_heightfield compiles the C arm, and on the board this is the only
 * code. So THE TWO ARMS ARE NOT COMPARED TO EACH OTHER ANYWHERE, and an
 * edit to the C below does not reach the board. Change one and you must
 * change the other.
 *
 * NOINLINE IS REQUIRED, not tidiness: the labels are written once, and
 * GCC duplicating the asm into sis_query_point would define each of them
 * twice. */
__attribute__((noinline)) void sis_refill_grid(void)
{
    __asm__ volatile(
        /* ---- the walk's constants, once per call ---- */
        "       movea.l sis_lvlrec,%%a0\n\t"
        "       move.w  %c0(%%a0),%%d2\n\t"  /* the level's row count   */
        "       move.w  sis_tile_x,%%d0\n\t"
        "       move.w  sis_tile_y,%%d4\n\t"
        "       addq.w  #1,%%d4\n\t"
        "       add.w   %%d0,%%d4\n\t"
        "       subi.w  #0x15,%%d4\n\t"      /* the diagonal row        */
        "       move.w  #0x15,%%d5\n\t"
        "       sub.w   %%d0,%%d5\n\t"
        "       move.w  %%d4,%%d0\n\t"
        "       asr.w   #1,%%d0\n\t"
        "       add.w   %%d0,%%d5\n\t"       /* the column along it     */
        /* $1CAFA: the step arm, selected once from the starting row. */
        "       lea     sis_gridstep,%%a3\n\t"
        "       btst    #0,%%d4\n\t"
        "       beq     .Lsis_rg_even\n\t"
        "       lea     %c1(%%a3),%%a3\n"
        ".Lsis_rg_even:\n\t"
        "       ext.l   %%d4\n\t"
        "       lea     sis_refs,%%a4\n\t"
        "       adda.l  %%d4,%%a4\n\t"
        "       adda.l  %%d4,%%a4\n\t"       /* sis_refs + row          */
        "       lea     sis_heightgrid,%%a5\n\t"
        /* THE THREE HELD BASES. Atari reloads all three per corner. */
        "       lea     sis_pf_extract,%%a1\n\t"
        "       movea.l sis_tsearch_bounds,%%a2\n\t"
        "       move.l  #sis_pf_rowbase,%%d7\n\t"
        "       moveq   #0,%%d3\n"
        ".Lsis_rg_corner:\n\t"
        /* $1CB14: off the end of the level either way and it is flat. */
        "       tst.w   %%d4\n\t"
        "       bmi     .Lsis_rg_zero\n\t"
        "       cmp.w   %%d4,%%d2\n\t"
        "       ble     .Lsis_rg_zero\n\t"
        /* $1CB20: the column, and the parity half of the extract. */
        "       move.w  %%d5,%%d0\n\t"
        "       moveq   #0,%%d1\n\t"
        "       move.b  %%d4,%%d1\n\t"
        "       bclr    #0,%%d1\n\t"         /* the row pair, doubled   */
        "       beq     .Lsis_rg_col\n\t"
        "       addi.w  #%c2,%%d0\n"
        ".Lsis_rg_col:\n\t"
        /* $1CB30: the cell, less the 2 the extract offsets are from. */
        "       movea.l %%d7,%%a0\n\t"
        "       movea.w (%%a0,%%d1.w),%%a0\n\t"
        "       adda.l  #sis_playfield-2,%%a0\n\t"
        "       move.b  (%c3,%%a1,%%d0.w),%%d6\n\t"
        "       moveq   #0,%%d1\n\t"
        "       move.b  (%%a1,%%d0.w),%%d1\n\t"
        "       move.l  (%%a0,%%d1.l),%%d1\n\t"
        /* $1CB54: ten bits a cell, down to the bottom and masked. */
        "       lsr.l   %%d6,%%d1\n\t"
        "       andi.w  #0x7fe,%%d1\n\t"
        "       move.w  (%%a2,%%d1.w),%%d0\n"
        ".Lsis_rg_class:\n\t"
        "       cmpi.w  #0x1000,%%d0\n\t"
        "       bcs     .Lsis_rg_link\n\t"
        "       cmpi.w  #0xf000,%%d0\n\t"
        "       bcs     .Lsis_rg_bits\n\t"
        /* $1CC2E: one height, all four corners. */
        "       andi.w  #0x7f,%%d0\n\t"
        "       subi.w  #0x40,%%d0\n\t"
        "       add.w   (%%a4),%%d0\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       bra     .Lsis_rg_foot\n"
        ".Lsis_rg_zero:\n\t"
        "       clr.l   (%%a5)+\n\t"
        "       clr.l   (%%a5)+\n"
        /* $1CC46: three words of step, and the ROM's own addressing. */
        ".Lsis_rg_foot:\n\t"
        "       add.w   (%%a3)+,%%d5\n\t"
        "       move.w  (%%a3)+,%%d0\n\t"
        "       add.w   %%d0,%%d4\n\t"
        "       add.w   %%d0,%%d0\n\t"
        "       adda.w  %%d0,%%a4\n\t"
        "       adda.w  (%%a3)+,%%a5\n\t"
        "       addq.w  #1,%%d3\n\t"
        "       cmpi.w  #%c4,%%d3\n\t"
        "       bne     .Lsis_rg_corner\n\t"
        "       bra     .Lsis_rg_done\n"
        /* $1CBC0: a code in [$800,$1000) indexes back into the table. */
        ".Lsis_rg_link:\n\t"
        "       cmpi.w  #0x800,%%d0\n\t"
        "       bcs     .Lsis_rg_low\n\t"
        "       andi.w  #0x7fe,%%d0\n\t"
        "       lea     sis_rlinks,%%a0\n\t"
        "       move.w  (%%a0,%%d0.w),%%d0\n\t"
        "       bra     .Lsis_rg_class\n"
        ".Lsis_rg_low:\n\t"
        "       tst.w   %%d0\n\t"
        "       beq     .Lsis_rg_zero\n\t"
        /* $1CB76: four profile bytes, each biased by the row's
         * reference, and a zero byte stays zero. */
        "       ext.l   %%d0\n\t"
        "       movea.l sis_lvlrec,%%a0\n\t"
        "       movea.l (%%a0),%%a0\n\t"
        "       adda.l  %%d0,%%a0\n\t"
        "       move.w  (%%a4),%%d1\n\t"
        "       subi.w  #0x80,%%d1\n\t"
        "       clr.w   %%d0\n\t"
        "       move.b  (%%a0)+,%%d0\n\t"
        "       beq     .Lsis_rg_k0z\n\t"
        "       add.w   %%d1,%%d0\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       bra     .Lsis_rg_k1\n"
        ".Lsis_rg_k0z:\n\t"
        "       clr.w   (%%a5)+\n"
        ".Lsis_rg_k1:\n\t"
        "       clr.w   %%d0\n\t"
        "       move.b  (%%a0)+,%%d0\n\t"
        "       beq     .Lsis_rg_k1z\n\t"
        "       add.w   %%d1,%%d0\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       bra     .Lsis_rg_k2\n"
        ".Lsis_rg_k1z:\n\t"
        "       clr.w   (%%a5)+\n"
        ".Lsis_rg_k2:\n\t"
        "       clr.w   %%d0\n\t"
        "       move.b  (%%a0)+,%%d0\n\t"
        "       beq     .Lsis_rg_k2z\n\t"
        "       add.w   %%d1,%%d0\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       bra     .Lsis_rg_k3\n"
        ".Lsis_rg_k2z:\n\t"
        "       clr.w   (%%a5)+\n"
        ".Lsis_rg_k3:\n\t"
        "       clr.w   %%d0\n\t"
        "       move.b  (%%a0),%%d0\n\t"
        "       beq     .Lsis_rg_k3z\n\t"
        "       add.w   %%d1,%%d0\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       bra     .Lsis_rg_foot\n"
        ".Lsis_rg_k3z:\n\t"
        "       clr.w   (%%a5)+\n\t"
        "       bra     .Lsis_rg_foot\n"
        /* $1CBD6: two heights and a bit each. The top four bits say,
         * one per corner, which of the two that corner gets. */
        ".Lsis_rg_bits:\n\t"
        "       move.w  %%d0,%%d6\n\t"
        "       move.w  %%d0,%%d1\n\t"
        "       andi.w  #0x7f,%%d0\n\t"
        "       subi.w  #0x40,%%d0\n\t"
        "       add.w   (%%a4),%%d0\n\t"
        "       asr.w   #6,%%d1\n\t"
        "       andi.w  #0x3e,%%d1\n\t"
        "       lea     sis_cornerbias,%%a0\n\t"
        "       move.w  (%%a0,%%d1.w),%%d1\n\t"
        "       cmpi.w  #%c5,%%d1\n\t"
        "       beq     .Lsis_rg_nobias\n\t"
        "       neg.w   %%d1\n\t"
        "       add.w   %%d0,%%d1\n\t"
        "       bra     .Lsis_rg_bit0\n"
        ".Lsis_rg_nobias:\n\t"
        "       clr.w   %%d1\n"
        ".Lsis_rg_bit0:\n\t"
        "       btst    #12,%%d6\n\t"
        "       beq     .Lsis_rg_b0l\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       bra     .Lsis_rg_bit1\n"
        ".Lsis_rg_b0l:\n\t"
        "       move.w  %%d1,(%%a5)+\n"
        ".Lsis_rg_bit1:\n\t"
        "       btst    #13,%%d6\n\t"
        "       beq     .Lsis_rg_b1l\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       bra     .Lsis_rg_bit2\n"
        ".Lsis_rg_b1l:\n\t"
        "       move.w  %%d1,(%%a5)+\n"
        ".Lsis_rg_bit2:\n\t"
        "       btst    #14,%%d6\n\t"
        "       beq     .Lsis_rg_b2l\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       bra     .Lsis_rg_bit3\n"
        ".Lsis_rg_b2l:\n\t"
        "       move.w  %%d1,(%%a5)+\n"
        ".Lsis_rg_bit3:\n\t"
        "       btst    #15,%%d6\n\t"
        "       beq     .Lsis_rg_b3l\n\t"
        "       move.w  %%d0,(%%a5)+\n\t"
        "       bra     .Lsis_rg_foot\n"
        ".Lsis_rg_b3l:\n\t"
        "       move.w  %%d1,(%%a5)+\n\t"
        "       bra     .Lsis_rg_foot\n"
        ".Lsis_rg_done:\n"
        :
        : "i"(offsetof(struct sis_level_header, rows)),
          "i"(sizeof(struct sis_gridstep) * SIS_GRIDSTEP_STEPS),
          "i"(SIS_PF_COLS), "i"(SIS_PF_SHIFT_OFF),
          "i"(SIS_GRIDSTEP_STEPS + 1), "i"(SIS_CORNERBIAS_NONE)
        : "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7", "a0", "a1",
          "a2", "a3", "a4", "a5", "cc", "memory");
}
#else
__attribute__((optimize("O2"))) void sis_refill_grid(void)
{
    const struct sis_level_header *lvl = sis_lvlrec;
    const uint8_t *keytab = SIS_AT(lvl->keytab_ptr);
    int16_t rows = (int16_t)rd_be16(lvl->rows);
    int16_t row = (int16_t)(sis_tile_y + 1 + sis_tile_x - 0x15);
    int16_t col = (int16_t)(0x15 - sis_tile_x + (row >> 1));
    /* SELECTED ONCE, from the row the query starts on. $1CAFA is above
     * the loop, so the step arm does not change as the walk moves row;
     * the shift phase inside the loop does. Two different parities of
     * the same number, and the ROM computes them in two places.
     *
     * A TERNARY BETWEEN TWO ARMS, NOT AN INDEX, worth 28 cycles. The
     * first index of a shaped table is a scale GCC synthesizes, and it
     * does not notice that this one is a single bit:
     * `sis_gridstep[row & 1u]` compiled to `and`, `move`, `lsl #3`, two
     * `add`s and an `adda.l #base` to reach a pointer 18 bytes along,
     * which the profile costed at 66 cycles. Handing it the two
     * link-time constants instead gets the ROM's own `btst #0` and `lea
     * (0x12,A6),A6`, at 38 - GCC puts the even arm out of line and
     * branches back, which is where the other half went.
     *
     * NOT THE SAME TRADE AS THE EXTRACT TABLE BELOW, which also selects
     * a half by pointer. Biasing THAT one's index instead, the way
     * $1CB2C does, was measured 432 cycles WORSE. Pointer-select wins in
     * both places and index arithmetic loses in both, which is the one
     * generalization the measurements support. */
    const struct sis_gridstep *step =
        (row & 1) ? sis_gridstep[1] : sis_gridstep[0];
    int16_t *out = sis_heightgrid;
    /* CURSORS, ADVANCED BY THE STEP, which is how $1CABA addresses the
     * walk and why it is quick. The ROM holds the reference row in A4
     * and adds twice the row step to it per corner rather than indexing
     * sis_refs by a row it recomputes; the live dump at $1CB4E has
     * A4 = $4004E2, which is sis_refs + 2 x 53 for row 53. Indexing the
     * named array inside each arm instead costs a base reload and an
     * index scale per corner, in three of the five arms. */
    const int16_t *ref = sis_refs + row;
    /* ONLY THE CLASS TABLE IS HELD, and the other two were tried. The
     * playfield and the row table are link-time constants, so GCC
     * rematerializes them inside the loop whatever this says - `lea
     * sis_pf_rowbase,%fp` and `addi.l #$9FFFFE` are in the listing -
     * and holding them just spent two registers that the class
     * pointer then had to do without, from a stack slot. Atari
     * reloads its bases per corner too, and keeps one.
     *
     * This one is different in kind: it is a POINTER IN RAM at
     * $40065A, so holding it is one load instead of four. */
    const uint16_t *classes = sis_tsearch_bounds[0];
    int i;

    for (i = 0;; i++) {
        /* $1CB14-$1CB1C: off the end of the level in either direction
         * and the corner is flat zero. The row is the bound's index as
         * well as the reference's, which is why one check covers both
         * the refs read and the screen offset below. */
        if (row < 0 || rows <= row) {
            out[0] = 0;
            out[1] = 0;
            out[2] = 0;
            out[3] = 0;
        } else {
            /* $1CB24-$1CB2C: an odd row reads the second parity half of
             * the extract region, which is the ROM's `addi.w #$16,D0w`.
             * Adding the column count to a POINTER is that one add; see
             * src/romdata.h for what the two other spellings cost. */
            const uint8_t *ext =
                sis_pf_extract + ((row & 1) ? SIS_PF_COLS : 0);
            unsigned pair = ((unsigned)row & 0xFFu) >> 1;
            /* THE ROW BASE IS ADDED TO A POINTER, NOT TO A NUMBER, and
             * that is worth 80 cycles a call. Computing an integer
             * address made GCC widen the table's word with `andi.l
             * #$FFFF` and then add the playfield base as a long
             * immediate; adding it to a pointer gets `movea.w
             * (0,A4,D0),A4`, which is the ROM's own `adda.w
             * (0,A0,D1w),A3` and sign-extends for free.
             *
             * SIGNED IS SAFE HERE because the cast is what reaches that
             * instruction at all, and the two extensions agree: the
             * level's rows bound the base at $4E + $80 x 189, which is
             * under $8000, so no entry has its top bit set. The reach
             * argument in the header is the same one. */
            const uint8_t *cell = (const uint8_t *)sis_playfield +
                                  (int16_t)sis_pf_rowbase[pair];
            unsigned sh = ext[SIS_PF_SHIFT_OFF + col];
            /* $1CB4E-$1CB56: pull this cell's TILE CODE out of the
             * tilemap, which is packed TEN BITS PER CELL rather than a
             * word apiece. The offset and shift tables are the
             * precomputed extract: taking the field's bit position
             * relative to the row base, (offset - 2) * 8 + 21 - shift
             * comes out as 0, 10, 20, 30 ... exactly ten bits a column.
             * The $7FE mask keeps those ten doubled, which is why the
             * class table below has 1024 entries - one per tile code.
             * Read through the byte view because that is the address
             * the ROM computes, and rd_be32 is the `move.l` it emits.
             *
             * THE TERRAIN STORE IS THE DISPLAY BUFFER, which is the one
             * thing here a port would be tempted to tidy away. These
             * tile codes are level data, and there is no second copy of
             * them: the painter reads staged cells out of $400A9C in
             * work RAM and writes this region, then the height walker
             * reads it back to ask what a tile is made of. Both reach it
             * through the same $1EB3A row table. Verified live rather
             * than argued from the listing - at frame 600 A3 holds
             * $A00D70, which is row 53's base $D4E plus offset $24 less
             * 2, so the arithmetic above is the machine's. */
            uint32_t packed = rd_be32(cell + (ext[col] - 2));
            uint16_t code = classes[(lsr_l(packed, (uint8_t)sh) & 0x7FEu) >> 1];

            /* $1CBC0: a code in [$800,$1000) is a LINK, an index back
             * into the same scratch table. The ROM spells this as a
             * branch back to the classify, so it chases as far as the
             * chain goes.
             *
             * THE MASK REACHES PAST THE DECLARED CELL, and that is a
             * known open question rather than a bug here: $7FE over two
             * indexes 1024 words, where sis_rlinks is $202 bytes. The
             * map says why - its length is the GAP to sis_draw_frame at
             * $400970, never a measured extent, and it has shrunk twice
             * as cells above it were named, so "the words actually
             * followed must stay well below the mask". Writing the mask
             * the ROM writes is right; narrowing it here would invent a
             * bound nothing has established. Giving the cell a type is
             * what let cppcheck find this at all, which is the
             * declaration earning its keep. */
            while (code < 0x1000u && code >= 0x800u)
                /* cppcheck-suppress arrayIndexOutOfBoundsCond */
                code = sis_rlinks[(code & 0x7FEu) >> 1];

            /* THE ORDER OF THESE FOUR IS A MEASUREMENT, not a reading
             * of the ROM's layout. At frame 370 all four corners chase
             * one link and then land on the FLAT arm - checked by
             * planting the call and breaking on each arm's entry, which
             * hit $1CBC0 then $1CC2E four times and never $1CB76,
             * $1CBDA or $1CC42. Testing for zero first, as an earlier
             * draft did, spent four compares reaching the only arm that
             * runs; the flat test first spends one. Atari's own
             * dispatch takes two, because it splits on $1000 before
             * $F000.
             *
             * The chase above reads the same way round: a flat code is
             * over $1000, so asking that first exits the loop on one
             * compare instead of two. */
            if (code >= 0xF000u) {
                /* $1CC2E: one height, all four corners. A flat tile. */
                int16_t h = (int16_t)((int)(code & 0x7Fu) - 0x40 + *ref);

                out[0] = h;
                out[1] = h;
                out[2] = h;
                out[3] = h;
            } else if (code >= 0x1000u) {
                /* $1CBD6-$1CC2C: two heights and a bit each. The low
                 * seven bits are a height biased by $40; six more
                 * index the corner bias, where $1000 means take none;
                 * and the top four bits say, one per corner, which of
                 * the two that corner gets. */
                int16_t high = (int16_t)((int)(code & 0x7Fu) - 0x40 + *ref);
                int16_t bias = sis_cornerbias[(code >> 7) & 0x1Fu];
                int16_t low =
                    (int16_t)(bias == SIS_CORNERBIAS_NONE ? 0 : high - bias);

                int k;

                for (k = 0; k < 4; k++)
                    out[k] = (int16_t)((code & (0x1000u << k)) ? high : low);
            } else if (code != 0) {
                /* $1CB7A-$1CBBC: four bytes of profile out of the
                 * level's own table, each biased by the row's
                 * reference. A zero byte stays zero rather than
                 * becoming the bias, which is the one thing the
                 * unrolled arm in the ROM is careful about. */
                int16_t base = (int16_t)(*ref - 0x80);
                int k;

                for (k = 0; k < 4; k++) {
                    uint8_t b = keytab[code + (unsigned)k];

                    out[k] = (int16_t)(b ? b + base : 0);
                }
            } else {
                out[0] = 0;
                out[1] = 0;
                out[2] = 0;
                out[3] = 0;
            }
        }

        /* $1CC46-$1CC58. THE ROM STEPS A FOURTH TIME AND WE DO NOT: it
         * adds a triple past the end of its three-step arm and then
         * exits on the counter, so the values are read and discarded.
         * Reading a fourth here would be an out-of-bounds index for no
         * effect, so the break comes first. */
        if (i == SIS_GRIDSTEP_STEPS)
            break;
        col = (int16_t)(col + step->d_col);
        row = (int16_t)(row + step->d_row);
        /* THE REFERENCE ROW MOVES WITH THE ROW, which is the whole
         * reason it is a cursor: one add here replaces an indexed read
         * in each of the three arms that want it. */
        ref += step->d_row;
        /* FOUR WORDS PLUS THE TABLE'S STEP. The ROM writes through
         * `(A5)+` and measures this number from where that leaves the
         * pointer, so writing the four corners by index means making
         * the difference up here; leaving the 4 out steps short every
         * time and runs off the front of the grid on the second corner,
         * which is what UBSan reported. Writing `*out++` in the arms
         * instead, as the ROM does, is the other way to spell it and
         * MEASURED 36 CYCLES SLOWER - GCC folds the indexed stores and
         * then has one fewer value changing across the arm.
         *
         * The table holds bytes, as Atari wrote it; this counts words.
         * SHIFTED, NOT DIVIDED: `/ 2` on a signed value has to round
         * toward zero, which is four instructions, where `>> 1` is one
         * `asr`. The two agree because every step in the table is even
         * - GRIDSTEP_EXPECT in tools/romdata.py carries 8, -16 and 8 -
         * so no step ever reaches the case they differ on.
         * The sequence is cells 0, 2, 1, 3. */
        out += 4 + (step->d_out >> 1);
        step++;
    }
}
#endif /* __m68k__ */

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
 * ONE ARGUMENT. `movea.l (0xc,SP),A1` at $1BAB6 reads it:
 * `movem.l {D3 D2},-(SP)` pushed 8 bytes and the return address is 4
 * more, so $C(SP) is the first argument and there is no second.
 *
 * THE PARAMETER IS WIDER THAN ITS TYPE SAYS, and that is worth knowing
 * before anything here is trusted with a second record kind. Five kinds
 * reach this routine ($15A12, $1B9CC, $251DE, $29CCE and $259B4's
 * player records), and it touches only +$C, +$10 and +$14, which is
 * what all five hold in common. It is typed for the player record
 * because that is the only one of the five this port has declared, not
 * because the ROM restricts it.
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
void sis_query_point(const struct sis_player_rec *rec)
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
        sis_refill_grid();
}

/* $1BB08, tagged for tools/audit.py (FUN_0001bb08).
 *
 * $1BAB2 above without the norm and without the refill: publish a
 * record's point, split it, and stop. Seven instructions, the last a
 * `jsr $1BB50`, so owning this closes the only ROM call it makes.
 *
 * A WORD OUT OF A LONG FIELD. pos_x and pos_y are each a union
 * sis_fixed, and the ROM reads `move.w (0xC,A1)` and `move.w (0x10,A1)`
 * at $1BB10 and $1BB1A: on a big-endian 68010 that is the HIGH half of
 * the field, the pixel coordinate, never the fraction below it. */
void sis_publish_point(const struct sis_player_rec *rec)
{
    sis_pub_x = rec->pos_x.w.whole;
    sis_pub_y = rec->pos_y.w.whole;
    sis_quantize();
}

/* $2648C, tagged for tools/audit.py (FUN_0002648c).
 *
 * THE RACE'S END: put the saved point back into a record, three longs
 * out of sis_save_x, sis_save_y and sis_save_gnd into pos_x, pos_y and
 * ground. Five instructions, no guard of any kind, and nothing read
 * back out of the record first.
 *
 * LONGS AND NOT WORDS, which is what separates it from the two above:
 * $26492, $2649A and $264A2 are each a `move.l`, so the fraction under
 * each pixel coordinate comes across too. A port that assigned
 * `.w.whole` would agree with every vector that checks a position in
 * pixels and still leave the low halves holding the record's own.
 *
 * NOTHING REACHES IT IN ATTRACT. The one `jsr`, at $29E94, is inside
 * sis_proxwalk's flavor $0A arm and wants BOTH marbles standing on the
 * goal, which is one call per two-player race. So no ab_sub row can
 * pair it and routines.rhai marks it unreachable;
 * diff_collide_leaves PLANTS the call instead, which is what covers
 * this. */
void sis_restore_point(struct sis_player_rec *rec)
{
    rec->pos_x.all = sis_save_x;
    rec->pos_y.all = sis_save_y;
    rec->ground.all = sis_save_gnd;
}

/* $1BB28, tagged for tools/audit.py (FUN_0001bb28).
 *
 * The same three lines for a type $29 row, and the only difference is
 * where the point comes from: a tile PAIR in two signed bytes scaled by
 * eight, rather than the high halves of two fixed-point longs. Eleven
 * instructions, the last a `jsr $1BB50`, so owning this closes the only
 * ROM call it makes and adds none.
 *
 * SIGNED, AND THE INSTRUCTION SAYS SO RATHER THAN THE FIELD. $1BB30 and
 * $1BB3E are `ext.w`, not an `and.w #$FF`, which is what makes mobrec.h's
 * int8_t the right declaration and a tile of -1 scale to -8 instead of
 * 2040. The record has no position triple to read instead: this kind is
 * the one that carries a tile pair, which is why it needs its own entry
 * here at all.
 *
 * WORD ARITHMETIC. $1BB32 and $1BB40 are `asl.w`, so the shift is 16-bit
 * and anything leaving the word is gone. Nothing in the 36 enemies comes
 * near that - the tables hold small tile indices - but the spelling
 * follows the instruction, the same way sis_rose_seed's does, because a
 * 32-bit shift would keep bits the 68010 drops. */
void sis_publish_enemy(const struct sis_enemy_rec *enemy)
{
    /* THE WIDENING CAST IS WRITTEN OUT for sis_rose_seed's reason, and
     * against the same advice: clang-tidy's bugprone-signed-char-misuse
     * asks for an `unsigned char` cast first, which is the one edit that
     * breaks this routine. R2 in test_heightfield.c is that edit, and it
     * fails - $FF would publish 2040 where `ext.w` publishes -8. The
     * check is right about the usual bug and wrong about this
     * instruction. */
    int16_t x = (int16_t)enemy->tile_x;
    int16_t y = (int16_t)enemy->tile_y;

    sis_pub_x = (int16_t)(uint16_t)((uint16_t)x << 3);
    sis_pub_y = (int16_t)(uint16_t)((uint16_t)y << 3);
    sis_quantize();
}

/* $177F8, tagged for tools/audit.py (FUN_000177f8).
 *
 * THE HEIGHT OF ONE TILE EDGE, which is the question $264AA asks
 * twice a column and the only routine that asks it. Both its call sites
 * are inside that routine, which is why it reached the frontier the day
 * the sight builder landed and not before.
 *
 * THREE LONG ARGUMENTS AND IT READS THE LOW WORD OF EACH: $177FC takes
 * ($16,SP), $1781E ($1A,SP) and $17812 ($1E,SP), each the second word of
 * a pushed long. $26922 pushes `clr.l`, a sign-extended D6 and a
 * sign-extended local, in that order, so the local is the row, D6 the
 * column and the direction zero.
 *
 * WHICH ARGUMENT IS THE ROW IS NOT A GUESS, and the map's sis_probebias
 * row had it the other way round until this port: $17806 bounds the
 * FIRST against the level header's +$18 row count and $178CC indexes
 * sis_refs with it, while the second drives the column extract tables,
 * whose packing the playfield cell gives as ten bits per column. A row
 * bound and a column extract cannot be the same argument.
 *
 * THE BIAS IS ONE CELL READ TWICE, and getting that wrong is what
 * old-ports/phys.c records as the worst of the four ports this routine
 * has had here: $17818 adds the LONG at sis_probebias to the direction
 * and $17822 adds its LOW WORD to the column. A port that took the
 * direction's half as a parameter and left the column's to a context
 * field wired to zero biased one and not the other, and agreed with the
 * ROM on every call where $264AA had set the bias to zero.
 *
 * FOUR DIRECTIONS, WHICH IS WHAT BOUNDS BOTH TABLES. $264AA passes 0
 * and 2; the bias adds 0 or 1; sis_cornermask and sis_cornerpair have
 * four entries each and agree with each other on all four. See
 * tools/romdata.py, where the mask is derived from the pair rather than
 * transcribed twice.
 *
 * FOUR WAYS OUT, and only the first is a height of nothing: a row past
 * the level's end, a tile word with no class bits, a corner pair that
 * reads zero, and a corner bias of $1000 all answer 0. The other three
 * each add sis_refs[row] to a height they found. */
int16_t sis_height(int32_t row, int32_t col, int32_t dir)
{
    const uint8_t *ex = sis_pf_extract;      /* $1ED0A, A2        */
    const uint16_t *classes = sis_tsearch_bounds[0];
    int16_t r = (int16_t)row;                /* D2                */
    int32_t d;                               /* D3, the direction */
    int16_t idx;                             /* D0 as an index    */
    uint16_t w;                              /* D0 as a tile word */
    uint8_t rb;                              /* D1 as the row byte */

    /* $17800-$1780E. A row at or past the level's end has no tile. */
    if (r >= (int16_t)rd_be16(sis_lvlrec->rows)) {
        return 0;
    }

    /* $17812-$17828. THE TWO HALVES OF THE BIAS, in the order the ROM
     * applies them: the whole long to the direction, the low word to
     * the column, and only then the halving that pairs the columns. */
    d = (int32_t)(int16_t)dir + (int32_t)sis_probebias;
    idx = (int16_t)((int16_t)col + (int16_t)(uint16_t)sis_probebias);
    idx = (int16_t)((int16_t)(idx >> 1) + 2);

    /* $1782C-$17836. The screen repeats every two rows, so an odd row
     * takes the second half of the extract region. $17830's `bclr`
     * both tests the bit and clears it: the same register then indexes
     * the row table, which is why that index is the row PAIR. */
    rb = (uint8_t)r;
    if ((rb & 1u) != 0u) {
        idx = (int16_t)(idx + SIS_PF_COLS);
    }
    rb = (uint8_t)(rb & 0xFEu);

    /* $1783A-$1786A. THE TERRAIN COMES OUT OF TILEMAP RAM, which is the
     * one thing here a port would be tempted to tidy away: $A00000
     * holds tile CODES, ten bits per cell, and there is no second copy
     * of the level's terrain anywhere. The painter writes them and both
     * height routines read them back through this same $1EB3A row
     * table, so asking what a tile is made of means asking the tilemap.
     * The class table at sis_tsearch_bounds[0] turns a code into the
     * word classified below. Read through the byte view because that is
     * the address the ROM computes, and rd_be32 is its `move.l`. */
    {
        const uint8_t *cell = (const uint8_t *)sis_playfield
                              + (int16_t)sis_pf_rowbase[rb >> 1];
        uint32_t packed = rd_be32(cell + ((int32_t)ex[idx] - 2));

        w = (uint16_t)(lsr_l(packed, ex[SIS_PF_SHIFT_OFF + idx]) & 0x7FEu);
        w = classes[w >> 1];
    }

    /* $1786E-$17898. The classify, and the link chase around it. A word
     * with any of the top four bits set names an edge; one with none of
     * them and bit $800 set is an INDEX BACK INTO sis_rlinks, chased as
     * far as the chain goes; one with neither is a corner pair. */
    while ((w & 0xF000u) == 0u) {
        if ((w & 0x0FFFu) == 0u) {
            return 0;
        }
        if ((w & 0x0800u) == 0u) {
            /* $1789A-$178D6. THE CORNER PAIR, and the base is the level
             * record DEREFERENCED: $1789C is `movea.l (A0),A1`, the
             * header's own first long, not the header. The two bytes
             * are the edge's corners and the ROM keeps the GREATER,
             * compared unsigned by $178BA's `bcc`. */
            const uint8_t *hs = SIS_AS_CONST(uint8_t,
                                             sis_lvlrec->keytab_ptr)
                                + (int16_t)w;
            uint8_t a = hs[sis_cornerpair[d][0]];
            uint8_t b = hs[sis_cornerpair[d][1]];
            uint8_t top = (uint8_t)((a >= b) ? a : b);

            if (top == 0u) {
                return 0;
            }
            return (int16_t)((int16_t)((int16_t)top - 0x80) + sis_refs[r]);
        }
        w = sis_rlinks[(w & 0x7FEu) >> 1];
    }

    /* $178D8-$178FC. The edge arm. $178E0 tests the word's own corner
     * bits against the two this direction cares about, and a hit is a
     * height in the low seven bits. THE MASK IS $7F AND NOT $FF7F:
     * old-ports kept the $F000 nibble the test above had just matched
     * on, which is the second of that file's three recorded drifts. */
    if ((w & sis_cornermask[d] & 0xF000u) != 0u) {
        return (int16_t)((int16_t)((int16_t)(w & 0x7Fu) - 0x40) + sis_refs[r]);
    }

    /* $178FE-$1792C. No corner of this direction is set, so the height
     * comes from the neighbor bias instead, indexed by six bits of the
     * word. $1000 is the sentinel for "no bias" rather than a bias of
     * $1000, so it answers 0 rather than subtracting. */
    {
        int16_t bias = sis_cornerbias[(uint16_t)(w & 0x0F80u) >> 6 >> 1];

        if (bias == (int16_t)SIS_CORNERBIAS_NONE) {
            return 0;
        }
        return (int16_t)((int16_t)((int16_t)((int16_t)(w & 0x7Fu) - 0x40) - bias)
                         + sis_refs[r]);
    }
}

/* $1CC62, tagged for tools/audit.py (FUN_0001cc62).
 *
 * The ground under the published point, as a 16.16 height.
 *
 * This is what the whole file is FOR, and the last of the chain: the
 * query point publishes, the quantize splits the point into a tile, a
 * sub-tile offset and a diagonal half, the walker fills the grid with
 * sixteen corner heights, and this interpolates one height out of them.
 * Its answer goes straight into a record's `ground`, which is a
 * union sis_fixed, and the shape of the return is that union: the whole
 * part in the high word and the slope contribution below it.
 *
 * ONE ARGUMENT, AND ONLY ITS LOW BYTE. $1CC66 reads `(0x23,SP)`, which
 * is the fourth byte of the argument long, and $1CC8E tests it with
 * `tst.b`. A caller passing $100 would NOT get a rebuild. Both callers
 * in the ROM pass a literal, so nothing exercises the difference, but
 * the C has to say which it is rather than test the long.
 *
 * THE FOUR CELLS ARE THE ROM'S OWN FOUR POINTERS. $1CC7C-$1CC8A loads
 * A1 with the grid base and then takes D2, D3, D4 and A2 at +0, +8,
 * +16 and +24, which is four words each. They are named by byte offset
 * here for the same reason: this routine does not care which tile of
 * the 2x2 neighborhood each one is, only which corner words to
 * subtract, and the walker writes them in the order 0, 2, 1, 3 anyway.
 *
 * WHICH CORNERS DEPENDS ON THE DIAGONAL HALF, and that is the whole
 * branch at $1CC98. sis_slope is the quantize's answer to `sub_y below
 * sub_x`, splitting the tile along its diagonal, and each half wants a
 * different pair of gradients because a different pair of corners
 * bounds it.
 *
 * THE TWO GRADIENTS ARE WRITTEN OUT, not just used: $4006A4 and $4006A6
 * are cells, and $25DF6 and $28468 read them. So they are an effect of
 * this routine and not locals, which is also what gives its oracle row
 * something to compare besides the answer.
 *
 * THE SHIFTS GO THROUGH asl_l BECAUSE THE VALUES CAN BE NEGATIVE, which
 * C makes undefined to shift left and the 68010's `asl.l` simply
 * shifts. Casting to uint32_t is the portable spelling of that
 * instruction and compiles to it.
 *
 * WHERE THE SIGNEDNESS ACTUALLY SHOWS is worth writing down, because it
 * is not where it looks. The corner height's `<< 16` cannot tell signed
 * from unsigned at all: the shift discards every bit above 15, so both
 * spellings give the same long, and the ROM's own `ext.l` at $1CCD6 is
 * dead for the same reason. What does depend on it is the GRADIENT
 * SUM - `muls.w` against an unsigned multiply, and the sum's full
 * 32-bit width against a word - and the host vectors V and W are the
 * two that fail when either is wrong. A comment here once claimed the
 * corner cast was what held this together; the teeth test said
 * otherwise.
 */
uint32_t sis_ground(int32_t rebuild)
{
    const int16_t *c0 = sis_heightgrid;       /* $401C28, A1 and D2 */
    const int16_t *c1 = sis_heightgrid + 4;   /* $401C30, D3 */
    const int16_t *c2 = sis_heightgrid + 8;   /* $401C38, D4 */
    const int16_t *c3 = sis_heightgrid + 12;  /* $401C40, A2 */
    int32_t slopes;

    if ((uint8_t)(uint32_t)rebuild)
        sis_refill_grid();

    if (sis_slope != 0) {           /* $1CCA0 */
        sis_gdelta_0 = (int16_t)(c1[3] - c0[2]);
        sis_gdelta_1 = (int16_t)(c0[2] - c3[1]);
    } else {                        /* $1CCBC */
        sis_gdelta_0 = (int16_t)(c2[0] - c3[1]);
        sis_gdelta_1 = (int16_t)(c1[3] - c2[0]);
    }

    /* $1CCDE-$1CCF0: each gradient against its own axis, summed as
     * longs. muls.w rather than a 32-bit multiply, which is what the
     * two words are: see cpuops.h. */
    slopes = muls_w(sis_gdelta_1, (int16_t)sis_sub_y) +
             muls_w(sis_gdelta_0, (int16_t)sis_sub_x);

    /* $1CCD2-$1CCF6: the corner height into the high word, the summed
     * gradients thirteen bits up, added as longs. Thirteen and not
     * sixteen because a sub-tile offset is three bits. */
    return asl_l((uint32_t)(int32_t)c3[1], 16) + asl_l((uint32_t)slopes, 13);
}

/* ONE GRADIENT, QUADRUPLED IF IT IS STEEP ENOUGH. $25E1A tests the
 * magnitude against 12 with `bhi`, so 12 itself amplifies and 11 does
 * not: the comparison is `cmp.w #12` against the absolute value and the
 * branch skips when 12 is HIGHER.
 *
 * THE MAGNITUDE IS TAKEN THE ROM'S WAY, zero-extending the word into a
 * long and negating that, then comparing D1's WORD. For $8000 the long
 * becomes $FFFF8000 and the word read is $8000 again, which no abs of a
 * signed word would give; it compares unsigned above 12 either way, so
 * the two agree here, and the port takes the magnitude as a word for
 * the same reason the ROM does.
 *
 * THE SHIFT IS ON THE BIT PATTERN. `asl.w #2` keeps sixteen bits and
 * drops what runs off the top; shifting the signed value would be
 * undefined in C for a gradient past $2000.
 *
 * A SHALLOW GRADIENT IS NOT WRITTEN AT ALL, which is why this takes
 * the cell and not its value. $25E22's `move.w D0w,(A1)` sits INSIDE
 * the `bhi` skip, so the ROM leaves the cell untouched rather than
 * storing back what it read. A version that returned the value and let
 * the caller assign agreed on every value and still wrote two cells the
 * ROM does not: make check-effects reported `rom=- our=0` on all four
 * bytes of the pair, on 30 probes out of 30. diff_25df6 passed it,
 * because a cell written with what it already held reads the same
 * afterwards; only a gate that watches WHETHER a write happened could
 * tell, which is what that oracle is for. */
static void slope_amplify(int16_t *cell)
{
    int16_t g = *cell;

    /* TWO COMPARES AND NOT A NEGATE. The ROM takes the magnitude and
     * compares it, which in C put the value in an ADDRESS register for
     * the second gradient and cost moves around it; `g <= -12 ||
     * g >= 12` is the same set of words, $8000 included, and GCC keeps
     * both gradients in data registers for it. */
    if (g <= -(int16_t)SIS_SLOPE_STEEP || g >= (int16_t)SIS_SLOPE_STEEP) {
        *cell = (int16_t)((uint16_t)((uint16_t)g << 2));
    }
}

/* $25DF6, tagged for tools/audit.py (FUN_00025df6).
 *
 * THE SLOPE PUSH: the two gradients $1CC62 just wrote, applied to a
 * record's velocity pair. $121B8 calls this last of all, for a player
 * slot only and only while the master word is not 1, so it is the step
 * that makes a marble roll downhill.
 *
 * A STEEP GRADIENT IS QUADRUPLED, AND THE AMPLIFICATION STICKS. $25E20
 * and $25E3C write the shifted word BACK to the cell, so the next
 * reader of the pair sees four times what $1CC62 put there. Both
 * gradients are amplified before either is applied, which is why this
 * is not two passes of one helper over one cell at a time.
 *
 * THE SHIFT IS A WORD SHIFT ON A LONG-SHIFTED VALUE. The amplification
 * is `asl.w #2` at $25E20, so a gradient steep enough overflows sixteen
 * bits and wraps; the application is `ext.l` then `asl.l #11` at
 * $25E50, which does not. The two widths are not interchangeable and
 * the port spells each one.
 *
 * LEVEL WORD 4 ADDS WHERE EVERY OTHER LEVEL SUBTRACTS. $25E42 compares
 * the level word against 4 and branches to the adding arm; the sign is
 * the only difference between the two arms, and both apply x then y. */
void sis_slope_push(struct sis_player_rec *rec)
{
    int32_t push;

    slope_amplify(&sis_gdelta_0);
    slope_amplify(&sis_gdelta_1);

    if (sis_level == SIS_SLOPE_ADD_LEVEL) {
        push = (int32_t)sis_gdelta_0 << SIS_SLOPE_SHIFT;
        rec->vel_x.all = (uint32_t)((int32_t)rec->vel_x.all + push);
        push = (int32_t)sis_gdelta_1 << SIS_SLOPE_SHIFT;
        rec->vel_y.all = (uint32_t)((int32_t)rec->vel_y.all + push);
    } else {
        push = (int32_t)sis_gdelta_0 << SIS_SLOPE_SHIFT;
        rec->vel_x.all = (uint32_t)((int32_t)rec->vel_x.all - push);
        push = (int32_t)sis_gdelta_1 << SIS_SLOPE_SHIFT;
        rec->vel_y.all = (uint32_t)((int32_t)rec->vel_y.all - push);
    }
}

/* THE EDGE INTERPOLATION, $1C6EE and its three siblings: a difference
 * times a sub-tile fraction, rounded by adding 4, then shifted down
 * three. The multiply is `muls.w`, so two words make a LONG and the
 * product does not wrap; the shift is `asr.l #3` on that long and the
 * answer is taken back as a word.
 *
 * THE ROUNDING IS BEFORE THE SHIFT AND NOT AFTER, which for a negative
 * product is not the same number: an arithmetic right shift floors, so
 * +4 then >>3 rounds a negative product toward zero one step more often
 * than >>3 alone. diff_1c676 drives the full signed word range through
 * this, so the difference is reached rather than assumed. */
static int16_t interp_eighth(int16_t d, uint16_t sub)
{
    int32_t p = (int32_t)d * (int32_t)(int16_t)sub;

    return (int16_t)((p + 4) >> 3);
}

/* ONE EDGE PAIR'S CODE AND HEIGHT, the shape $1C6BA through $1C72E
 * repeats four times. The caller has already chosen every operand,
 * because THE FOUR BLOCKS ARE NOT THE SAME SHAPE: each tests its own
 * pair of grid cells, ties on its own cell, and interpolates over its
 * own two differences. Folding them into one parameterized helper gets
 * the tie wrong, which is what diff_1c676's 240 vectors would say.
 *
 * THE CODE IS 1 OR 3, AND A TIE ADDS ONE. $1C6D4 compares the tie cells
 * and bumps the code, so the four values 1, 2, 3 and 4 all occur; the
 * interpolation that follows runs only for 1 and 3, so a tie takes the
 * chosen height unmodified. */
static void edge_pair(uint8_t *code, int16_t *height, int lower,
                      int16_t low_h, int16_t high_h, int tie,
                      int16_t d1, int16_t d3, uint16_t sub)
{
    uint8_t c = lower ? 1u : 3u;
    /* The cast is for clang-tidy and not for the value: a ternary
     * promotes both arms to int, and both are already words. */
    int16_t h = (int16_t)(lower ? low_h : high_h);

    if (tie) {
        c = (uint8_t)(c + 1u);
    }
    if (c == 1u) {
        h = (int16_t)(h + interp_eighth(d1, sub));
    } else if (c == 3u) {
        h = (int16_t)(h + interp_eighth(d3, sub));
    }
    *code = c;
    *height = h;
}

/* $1B5C2, tagged for tools/audit.py (FUN_0001b5c2).
 *
 * THE WALL BOUNCE. sis_support_scan has already ranked the eight heights
 * around the tile a record stands on and lit the mask; this reads that
 * answer back and FORCES THE SIGN of each velocity component away from
 * whatever wall it found. Eight arms, one per direction, and each ends
 * in one or two calls to $1B5A6 or $1B5B4: an absolute value and a
 * negative absolute value, which is how a component is pushed one way
 * without being given a magnitude.
 *
 * ONE LONG ARGUMENT, the record, at (0x24,SP) past the eight longs
 * `movem.l {A4 A3 A2 D6 D5 D4 D3 D2}` saves. Four fields are touched:
 * the two velocity longs at +$00 and +$04, and on a bounce the two
 * position longs at +$0C and +$10.
 *
 * THE MARBLE RECORD, BECAUSE $121B8 IS THE ONLY CALLER AND TAKES TWO.
 * sis_marble_dispatch hands it a struct sis_marble_rec and Atari's
 * $253EC hands it a struct sis_player_rec; both name those four fields
 * at those four offsets, so the routine reads the same thing either
 * way. The marble record is the one our own C puts on this path, which
 * is why it is the declaration. struct sis_mob_head would be the
 * honest type for a routine handed a record its caller chose, but that
 * overlay RESERVES +$00 through +$0B, the acid, bird and enemy records
 * having something other than a velocity there; naming a second
 * overlay for the five records that do carry one is its own change and
 * project-sisyphus-ntjx has it.
 *
 * A DIRECTION CODE OF 1 OR 2 IS THE LOWER SIDE AND 3 OR 4 THE HIGHER.
 * sis_support_scan's edge_pair writes 1 when the edge falls away and 3
 * when it rises, plus one on a tie, so each arm's two conditions are the
 * same edge read from its two sides: the primary wants this axis's own
 * code low and the sub-cell position on the near half, the alternate
 * wants the OTHER axis's code high and the tile to have just changed by
 * one in the matching direction.
 *
 * EVERY HEIGHT TEST IS `>= 4` AND EVERY BOUND IS SIGNED. $1B630 and its
 * fifteen siblings put 4 in D0 and compare the cell AGAINST it, so the
 * branch senses read backwards from the source: `cmp.w (height),D0w`
 * then `ble` takes the arm when 4 - height <= 0. The direction codes are
 * compared with `cmpi.b` and signed branches too, and sis_sub_x and
 * sis_sub_y are words in the map but compared signed here.
 *
 * THE FOUR ARMS WITH A MASK BIT TAKE TWO BITS EACH, and the pairs are
 * not adjacent: bit 0 with bit 6, bit 1 with bit 7, bit 2 with bit 4,
 * bit 3 with bit 5. The second bit of each pair is the diagonal read
 * from the far side, and its height cell is the OTHER arm's: bit 0's
 * alternate reads sis_height6 where its primary reads sis_height4.
 * Getting those crossed is the mistake this routine invites, which is
 * why the differential fires each of the sixteen conditions on its own.
 *
 * THE ARMS WORK ON COPIES AND THE RECORD IS WRITTEN ONCE. $1B8B2 and
 * $1B8C8 compare each copy against the field it came from, so a record
 * whose velocity the arms left alone is not written at all, and the
 * position is restored from sis_save_x only on the axis that moved.
 *
 * THE FLAGS LATCH. $1B8B6 and $1B8CE only ever store 1, and the cue at
 * the end goes out on either being set rather than on this call having
 * set it, so a bounce flagged earlier in the frame cues again.
 *
 * FOUR DEAD LOADS OPEN IT. $1B5DC through $1B5EE put $401C28, $401C30,
 * $401C38 and $401C40 in D0 one after another, each overwriting the
 * last, and D0 is reloaded before it is read. They are the four grid
 * groups sis_support_scan walks, left behind by whatever this routine
 * was before, and nothing here stands in for them. */
void sis_bounce(struct sis_marble_rec *rec)
{
    /* The tile the record was on less the tile it is on: a one-step
     * change in either axis is what the alternate conditions look for,
     * and a zero means the record has not left its tile. */
    const int16_t dx = (int16_t)(sis_prev_tile_x - (int16_t)sis_tile_x);
    const int16_t dy = (int16_t)(sis_prev_tile_y - (int16_t)sis_tile_y);
    const int16_t sub_x = (int16_t)sis_sub_x;
    const int16_t sub_y = (int16_t)sis_sub_y;
    const uint8_t mask = sis_supmask;
    int32_t vx = (int32_t)rec->vel_x.all;
    int32_t vy = (int32_t)rec->vel_y.all;

    /* 1: the wall to one side of x. */
    if (((int8_t)sis_dir0 != 0 && (int8_t)sis_dir0 < 3 && sub_x < 4
         && sis_height0 >= 4)
        || ((int8_t)sis_dir2 > 2 && dx == 1 && sis_height2 >= 4)) {
        vx = sis_abs32(vx);
    }

    /* 2: and to one side of y. */
    if (((int8_t)sis_dir1 != 0 && (int8_t)sis_dir1 < 3 && sub_y > 4
         && sis_height1 >= 4)
        || ((int8_t)sis_dir3 > 2 && dy == -1 && sis_height3 >= 4)) {
        vy = sis_negabs32(vy);
    }

    /* 3: the other side of x, which reads dir2 where arm 1 read dir0
     * and wants the sub-cell position on the far half. */
    if (((int8_t)sis_dir2 != 0 && (int8_t)sis_dir2 < 3 && sub_x > 4
         && sis_height2 >= 4)
        || ((int8_t)sis_dir0 > 2 && dx == -1 && sis_height0 >= 4)) {
        vx = sis_negabs32(vx);
    }

    /* 4: and the other side of y. */
    if (((int8_t)sis_dir3 != 0 && (int8_t)sis_dir3 < 3 && sub_y < 4
         && sis_height3 >= 4)
        || ((int8_t)sis_dir1 > 2 && dy == 1 && sis_height1 >= 4)) {
        vy = sis_abs32(vy);
    }

    /* 5: the first diagonal. The primary wants the record still inside
     * its tile on both axes and on one particular quarter of it; the
     * alternate wants both tiles to have changed, in any direction. */
    if ((((mask & 1u) != 0u) && dx != -1 && dy != 1 && sub_x < 4
         && sub_y > 4 && sis_height4 >= 4)
        || (((mask & 0x40u) != 0u) && dx != 0 && dy != 0
            && sis_height6 >= 4)) {
        vy = sis_negabs32(vy);
        vx = sis_abs32(vx);
    }

    /* 6: the second, pushing both components negative. */
    if ((((mask & 2u) != 0u) && dx != 1 && dy != 1 && sub_x > 4
         && sub_y > 4 && sis_height5 >= 4)
        || (((mask & 0x80u) != 0u) && dx != 0 && dy != 0
            && sis_height7 >= 4)) {
        vy = sis_negabs32(vy);
        vx = sis_negabs32(vx);
    }

    /* 7: the third. Its alternate bit is 4, not 3, and the height it
     * reads is arm 5's. */
    if ((((mask & 4u) != 0u) && dx != 1 && dy != -1 && sub_x > 4
         && sub_y < 4 && sis_height6 >= 4)
        || (((mask & 0x10u) != 0u) && dx != 0 && dy != 0
            && sis_height4 >= 4)) {
        vy = sis_abs32(vy);
        vx = sis_negabs32(vx);
    }

    /* 8: the fourth, pushing both components positive. */
    if ((((mask & 8u) != 0u) && dx != -1 && dy != -1 && sub_x < 4
         && sub_y < 4 && sis_height7 >= 4)
        || (((mask & 0x20u) != 0u) && dx != 0 && dy != 0
            && sis_height5 >= 4)) {
        vy = sis_abs32(vy);
        vx = sis_abs32(vx);
    }

    if ((uint32_t)vx != rec->vel_x.all) {
        sis_bounce_x[0] = 1;
        rec->pos_x.all = sis_save_x;
        rec->vel_x.all = (uint32_t)vx;
    }
    if ((uint32_t)vy != rec->vel_y.all) {
        sis_bounce_y[0] = 1;
        rec->pos_y.all = sis_save_y;
        rec->vel_y.all = (uint32_t)vy;
    }
    if (sis_bounce_x[0] != 0u || sis_bounce_y[0] != 0u) {
        sis_sound_request(0x34);
    }
}

/* $1CD00, tagged for tools/audit.py (FUN_0001cd00).
 *
 * THE PLANE COLLISION. A level's walls are sixteen planes in sis_planes
 * and the seven lists in sis_planetab group them; this walks one list
 * and resolves the record against the first plane it is close enough to.
 * Three outcomes per plane: slide along it, come straight back off it,
 * or die.
 *
 * TWO RECORDS AND A LIST INDEX, the first at $(0x8,A6) and the second at
 * $(0xC,A6), with the index the LAST BYTE of the long at $(0x10,A6).
 * $1CD26 gives up at once on an index of -1, which is how the caller
 * says this level has no planes.
 *
 * THE FIRST RECORD IS A PLAYER SLOT and the routine asks: $1CF76 and
 * $1CF82 compare the pointer against $400018 and $4000FA, which are
 * sis_slots[0] and sis_slots[1] on their $E2 stride, the same question
 * $25BAE asks. $29CCE is the only caller and holds a slot in A2.
 *
 * THE SECOND RECORD IS READ FOR ITS POSITION AND NOTHING ELSE, three
 * words at +$0C, +$10 and +$14, which is exactly what struct sis_mob_head
 * names. It is a separate argument from the first and the caller may
 * pass the same record twice.
 *
 * TWO TEST POINTS PER PLANE, FROM DIFFERENT ORIGINS. Both start from the
 * second record's three position words with 8 added to the first two and
 * nothing to the third; one then subtracts the published point and
 * sis_norm, the other subtracts the high words of sis_save_x,
 * sis_save_y and sis_save_gnd. The second is where the record was before
 * this frame's integration, so a pair that straddles the plane is a
 * crossing.
 *
 * EACH POINT HAS TO BE INSIDE THE BOX, and a plane is considered only if
 * at least one of the two is. The distance is then the normal dotted
 * with the point less the plane's origin, both products summed as longs
 * from `muls.w`.
 *
 * $400 IS THE SKIN. A plane is skipped when BOTH distances are $400 or
 * more and they share a sign: far on the same side is no contact. What
 * is left is three cases, decided by the SECOND point alone:
 *
 *   - $400 or more: the record is still clear of the plane, so the
 *     position goes back to the saved one and the velocity loses its
 *     component along the normal. The walk then CONTINUES, so a second
 *     plane in the list sees the velocity this one left.
 *   - under $400 and support_state is not 2, or the fall is short: the
 *     velocity is NEGATED and the position restored. The walk stops.
 *   - under $400, support_state is 2, and the drop from +$2A to the
 *     current ground is over $100000: the marble dies.
 *
 * THE NEGATION USES THE VELOCITY THE CALL ARRIVED WITH. $1CD32 copies
 * the three longs into the frame before the walk and $1CFBC negates
 * those, so a reverse after a slide undoes the slide as well. That is
 * what the frame copy is for and a port that negated the current
 * velocity would differ only on a list where both happen.
 *
 * THE FALL IS MEASURED AGAINST A SAVED GROUND, the long at +$2A that
 * $253BC writes from +$14 while support_state is zero. $1216A is an
 * absolute value, so a rise of over $100000 kills as surely as a drop.
 *
 * +$08 IS THE THIRD VELOCITY AND THIS ROUTINE IS WHY. players.h calls it
 * unk_08 for being cleared with the other two; here it is multiplied by
 * a plane normal's z, negated with the other two on a reverse, and has
 * the normal's z component taken out of it on a slide. Renaming the
 * field is project-sisyphus-uyqo. */
int32_t sis_plane_hit(struct sis_player_rec *rec,
                      const struct sis_mob_head *at, int32_t which)
{
    /* The velocity the call arrived with, which only the reverse uses. */
    const int32_t vx0 = (int32_t)rec->vel_x.all;
    const int32_t vy0 = (int32_t)rec->vel_y.all;
    const int32_t vz0 = (int32_t)rec->unk_08.all;
    const int16_t px = (int16_t)(at->pos_x.w.whole + 8);
    const int16_t py = (int16_t)(at->pos_y.w.whole + 8);
    const int16_t pz = at->ground.w.whole;
    /* Against the published point, and against where the record was. */
    const int16_t ax = (int16_t)(px - sis_pub_x);
    const int16_t ay = (int16_t)(py - sis_pub_y);
    const int16_t az = (int16_t)(pz - sis_norm);
    const int16_t bx = (int16_t)(px - (int16_t)(sis_save_x >> 16));
    const int16_t by = (int16_t)(py - (int16_t)(sis_save_y >> 16));
    const int16_t bz = (int16_t)(pz - (int16_t)(sis_save_gnd >> 16));
    const struct sis_plane *p;
    int last;

    if ((int8_t)which == -1) {
        return 0;
    }

    /* $1CDC2 loads the long and dereferences it; the table is ours now,
     * so the entry IS the pointer. The -1 above is what keeps this
     * index non-negative: $1CD26 is the ROM's only guard and it tests
     * for -1 exactly, so every other value the caller passes is a list
     * number. */
    p = sis_planetab[(int8_t)which];

    do {
        int16_t nx = p->nx;
        int16_t ny;
        int16_t nz;
        int in_a;
        int in_b;

        last = 0;
        if (nx > 0x800) {
            nx = (int16_t)(nx - 0x1000);
            last = 1;
        }
        ny = p->ny;
        nz = p->nz;

        in_a = (p->lo_x <= ax && ax <= p->hi_x && p->lo_y <= ay
                && ay <= p->hi_y && p->lo_z <= az && az <= p->hi_z);
        in_b = (p->lo_x <= bx && bx <= p->hi_x && p->lo_y <= by
                && by <= p->hi_y && p->lo_z <= bz && bz <= p->hi_z);

        if (in_a || in_b) {
            /* $1CEA6 does the z product first and adds the x and y into
             * it; the sum is of longs either way. */
            const int32_t da =
                muls_w(nz, (int16_t)(az - p->oz))
                + (muls_w(ny, (int16_t)(ay - p->oy))
                   + muls_w(nx, (int16_t)(ax - p->ox)));
            const int32_t db =
                muls_w(nz, (int16_t)(bz - p->oz))
                + (muls_w(ny, (int16_t)(by - p->oy))
                   + muls_w(nx, (int16_t)(bx - p->ox)));
            const uint32_t ma = absl_l((uint32_t)da);
            const uint32_t mb = absl_l((uint32_t)db);

            if ((int32_t)ma < 0x400 || (int32_t)mb < 0x400
                || (((uint32_t)db ^ (uint32_t)da) & 0x80000000u) != 0u) {
                if ((int32_t)mb < 0x400) {
                    if (rec->support_state == 2u
                        && sis_labs((int32_t)(rec->ground.all
                                              - rec->fall_from.all))
                           > 0x100000) {
                        sis_15884();
                        sis_sound_request(0x46);
                        if (rec == &sis_slots[0] || rec == &sis_slots[1]) {
                            rec->countdown = 100;
                            sis_rspawn(rec, 4);
                        } else {
                            /* $15BD0 takes the marble record; the four
                             * fields it reads of this one agree. */
                            sis_marble_despawn(
                                (struct sis_marble_rec *)(void *)rec, 1, 1);
                        }
                        return 1;
                    }
                    rec->vel_x.all = (uint32_t)(-vx0);
                    rec->vel_y.all = (uint32_t)(-vy0);
                    rec->unk_08.all = (uint32_t)(-vz0);
                    rec->pos_x.all = sis_save_x;
                    rec->pos_y.all = sis_save_y;
                    rec->ground.all = sis_save_gnd;
                    return 0;
                }

                rec->pos_x.all = sis_save_x;
                rec->pos_y.all = sis_save_y;
                rec->ground.all = sis_save_gnd;
                {
                    /* The velocity is READ AGAIN here rather than taken
                     * from the frame copy, so a second plane slides the
                     * velocity the first one left. Each component is
                     * shifted down seven and TRUNCATED TO A WORD before
                     * the product, and the sum is shifted down eight and
                     * truncated again before the three subtractions. */
                    const int16_t s = (int16_t)
                        ((muls_w(ny, (int16_t)((int32_t)rec->vel_y.all >> 7))
                          + muls_w(nx, (int16_t)((int32_t)rec->vel_x.all >> 7))
                          + muls_w(nz, (int16_t)((int32_t)rec->unk_08.all >> 7)))
                         >> 8);

                    rec->vel_x.all -= (uint32_t)muls_w(nx, s);
                    rec->vel_y.all -= (uint32_t)muls_w(ny, s);
                    rec->unk_08.all -= (uint32_t)muls_w(nz, s);
                }
            }
        }
        p++;
    } while (last == 0);

    return 0;
}

/* $1C676, tagged for tools/audit.py (FUN_0001c676).
 *
 * THE SUPPORT SCAN: rank the eight candidate heights around the tile a
 * record stands on. $121B8 calls it right after the position
 * integration, and $160F6 then picks which of the eight is the support.
 *
 * NO ARGUMENTS. $1C67A through $1C69E load every address as a literal,
 * so the entry takes nothing and leaves its answer in the cells.
 *
 * FOUR EDGES THEN EIGHT PEAKS. Each edge pair writes a direction code
 * and a height; each peak test is a grid cell STRICTLY above its three
 * neighbors, which lights a bit in the mask and publishes that cell as
 * the height. The eight peaks are four pairs, a low and a high test per
 * height cell, and the high test runs SECOND and overwrites: a cell that
 * somehow satisfied both would keep the second answer.
 *
 * THE NORMALIZATION COVERS ALL EIGHT, INCLUDING CELLS THIS CALL NEVER
 * WROTE. $1CA66 through $1CAAE subtract sis_norm from each of the eight
 * in turn whatever happened above, so a height left from the previous
 * frame is normalized again. diff_1c676 sentinels all eight for exactly
 * this reason. */
void sis_support_scan(void)
{
    const int16_t *g = sis_heightgrid;

    sis_supmask = 0u;
    sis_dir3 = 0u;
    sis_dir2 = 0u;
    sis_dir1 = 0u;
    sis_dir0 = 0u;

    /* The grid's sixteen words, named for the low byte of the address
     * each sits at, which is how the four eight-byte groups at $401C28,
     * $401C30, $401C38 and $401C40 were matched to the instructions. */
    {
        int16_t e28 = g[0], e2a = g[1], e2c = g[2], e2e = g[3];
        int16_t e30 = g[4], e32 = g[5], e34 = g[6], e36 = g[7];
        int16_t e38 = g[8], e3a = g[9], e3c = g[10], e3e = g[11];
        int16_t e40 = g[12], e42 = g[13], e44 = g[14], e46 = g[15];

        if (e2c != e2e || e42 != e40) {
            edge_pair(&sis_dir0, &sis_height0, e2c < e2e || e42 < e40,
                      e40, e42, e40 == e2e, (int16_t)(e2e - e40),
                      (int16_t)(e2c - e42), sis_sub_y);
        }
        if (e2c != e2a || e36 != e30) {
            edge_pair(&sis_dir1, &sis_height1, e2c < e2a || e36 < e30,
                      e2a, e2c, e30 == e2a, (int16_t)(e30 - e2a),
                      (int16_t)(e36 - e2c), sis_sub_x);
        }
        if (e38 != e3a || e36 != e34) {
            edge_pair(&sis_dir2, &sis_height2, e38 < e3a || e36 < e34,
                      e34, e36, e34 == e3a, (int16_t)(e34 - e3a),
                      (int16_t)(e36 - e38), sis_sub_y);
        }
        if (e38 != e3e || e42 != e44) {
            edge_pair(&sis_dir3, &sis_height3, e38 < e3e || e42 < e44,
                      e3e, e38, e44 == e3e, (int16_t)(e3e - e44),
                      (int16_t)(e38 - e42), sis_sub_x);
        }

        if (e2c < e28 && e2e < e28 && e2a < e28) {
            sis_supmask |= 1u;
            sis_height4 = e28;
        }
        if (e36 < e32 && e30 < e32 && e34 < e32) {
            sis_supmask |= 2u;
            sis_height5 = e32;
        }
        if (e38 < e3c && e3a < e3c && e3e < e3c) {
            sis_supmask |= 4u;
            sis_height6 = e3c;
        }
        if (e42 < e46 && e44 < e46 && e40 < e46) {
            sis_supmask |= 8u;
            sis_height7 = e46;
        }
        if (e28 < e2c && e2e < e2c && e2a < e2c) {
            sis_supmask |= 0x10u;
            sis_height4 = e2c;
        }
        if (e30 < e36 && e32 < e36 && e34 < e36) {
            sis_supmask |= 0x20u;
            sis_height5 = e36;
        }
        if (e3c < e38 && e3a < e38 && e3e < e38) {
            sis_supmask |= 0x40u;
            sis_height6 = e38;
        }
        if (e44 < e42 && e46 < e42 && e40 < e42) {
            sis_supmask |= 0x80u;
            sis_height7 = e42;
        }
    }

    sis_height0 = (int16_t)(sis_height0 - sis_norm);
    sis_height1 = (int16_t)(sis_height1 - sis_norm);
    sis_height2 = (int16_t)(sis_height2 - sis_norm);
    sis_height3 = (int16_t)(sis_height3 - sis_norm);
    sis_height4 = (int16_t)(sis_height4 - sis_norm);
    sis_height5 = (int16_t)(sis_height5 - sis_norm);
    sis_height6 = (int16_t)(sis_height6 - sis_norm);
    sis_height7 = (int16_t)(sis_height7 - sis_norm);
}

/* $18FD0, tagged for tools/audit.py (FUN_00018fd0).
 *
 * EXPAND THE REFERENCE WORDS. The level header's +$0C points at a
 * run-length stream of word pairs, a count then a value, and this walks
 * it into sis_refs: count copies of value, then the next pair, until a
 * count of zero ends it. One reference word per terrain row, which is
 * what $1CABA above indexes by row.
 *
 * A COUNT OF ZERO ENDS THE STREAM AND A NEGATIVE ONE DOES NOT. $18FE4
 * is `beq` on the count alone, so only zero stops the walk; a negative
 * count falls through, has its value read and consumed, and then writes
 * nothing, because $18FF0 compares a store counter starting at 0
 * against it with `bge` and leaves at once. A stream with a negative
 * count is therefore a pair of words skipped rather than a terminator
 * or a backward write, and nothing in the data has one.
 *
 * THE DESTINATION IS NOT BOUNDED BY THIS ROUTINE. The stream says how
 * far it writes and sis_refs is 160 words because the attract level's
 * stream sums to 160, measured at this entry without letting it run.
 * The map's note on the cell says so and says to widen it from another
 * measurement rather than a guess. */
void sis_refs_expand(void)
{
    const uint8_t *src = SIS_AT(sis_lvlrec->refs_ptr);
    int16_t *dst = sis_refs;

    for (;;) {
        const int16_t count = (int16_t)rd_be16(src);
        int16_t value;

        src += 2;
        if (count == 0) {
            return;
        }

        value = (int16_t)rd_be16(src);
        src += 2;

        if (count > 0) {
            int16_t n = count;

            do {
                *dst = value;
                dst++;
                n--;
            } while (n != 0);
        }
    }
}

/* The classes $160F6 treats as marble-like: everything else skips the
 * settle entirely and only the fall arm can fire. Spelled as the ROM's
 * own chain of compares at $16412 rather than as a range, because the
 * values are not contiguous. */
static int support_marble_class(int c)
{
    return c == 0 || c == 0x12 || c == 0x20 || c == 0x10 || c == 0x17
           || c == 0x18 || c == 0x3B || c == 0x32 || c == 0x33
           || c == 0x34 || c == 0x35 || c == 0x36 || c == 0x37
           || c == 0x2D || c == 0x2E || c == 0x38 || c == 0x39
           || c == 0x3A || c == 0x2F || c == 0x30 || c == 0x31;
}

/* $160F6, tagged for tools/audit.py (FUN_000160f6).
 *
 * WHAT THE MARBLE IS RESTING ON. The slot comes in at $8(A6) and the
 * ground height at $C(A6); it scans the display block's four
 * directions and four diagonals into an 8-BIT SUPPORT MASK, then
 * either settles the slot on that mask or decides the marble has
 * fallen.
 *
 * THE FOUR DIAGONALS GATE ON THE PREVIOUS MASK, which is what makes
 * the two halves of the scan different in kind: bits 0 to 3 test a
 * direction byte for being nonzero and under 3, while bits 4 to 7 test
 * a BIT OF sis_supmask and require both tile deltas to be exactly plus
 * or minus one. A diagonal is only support if the two sides beside it
 * already were.
 *
 * ITS ANCHOR IS THE RECORD'S +$2E PAIR, written and read. Settling
 * stores sis_tile_x and sis_tile_y there; the ride half then measures
 * back to them and only ranks heights while the marble is within one
 * tile of where it settled. players.h called that pair the fall tile
 * and named no reader at all - this is the reader, and the second
 * writer.
 *
 * THE RIDE PICKS THE LOWEST RANK, NOT THE LOWEST HEIGHT. Each set bit
 * contributes a height and up to two sub-tile positions; the position
 * is looked up in sis_support_rank and the SMALLEST ranked value wins,
 * carrying its own height with it. Only then is the difference folded
 * into the slot's ground, and only when it is positive.
 *
 * THE SOUND IS EXEMPT FOR TWO CLASSES. $45 is the fall cue and $16640
 * skips it for class $12 and class $20, which is why a differential
 * staging class $12 sees both arms stay shut.
 *
 * EACH HEIGHT IS READ INSIDE ITS OWN ARM, because that is where the ROM
 * reads it: $16170 and $1617A reach sis_height0 only once the direction
 * byte, the sub-tile position and the tile delta have all passed, and
 * the ride loop takes one height per set bit. Reading all eight in the
 * prologue cost 200 cycles a call, 999 against the ROM's 791, since one
 * or two arms fire and the ride half is gated twice over. */
void sis_support(struct sis_player_rec *slot, int32_t ground)
{
    const int16_t disp_30 = sis_prev_tile_x;
    const int16_t disp_32 = sis_prev_tile_y;
    const int16_t tile_x = (int16_t)sis_tile_x;
    const int16_t tile_y = (int16_t)sis_tile_y;
    const int16_t sub_x = (int16_t)sis_sub_x;
    const int16_t sub_y = (int16_t)sis_sub_y;
    const int support = (int)sis_supmask;
    const int c = (int)(int8_t)slot->cls;
    const int16_t s2 = (int16_t)(disp_30 - tile_x);
    const int16_t s3 = (int16_t)(disp_32 - tile_y);
    int mask = 0;

    if (sis_dir0 != 0 && sis_dir0 < 3 && sub_x < 4
        && s2 != 1 && sis_height0 < 4 && -1 < sis_height0) {
        mask |= 1;
    }
    if (sis_dir1 != 0 && sis_dir1 < 3 && 4 < sub_y
        && s3 != -1 && sis_height1 < 4 && -1 < sis_height1) {
        mask |= 2;
    }
    if (sis_dir2 != 0 && sis_dir2 < 3 && 4 < sub_x
        && s2 != -1 && sis_height2 < 4 && -1 < sis_height2) {
        mask |= 4;
    }
    if (sis_dir3 != 0 && sis_dir3 < 3 && sub_y < 4
        && s3 != 1 && sis_height3 < 4 && -1 < sis_height3) {
        mask |= 8;
    }
    if ((support & 1) != 0 && sub_x < 4 && 4 < sub_y && s2 == -1
        && s3 == 1 && sis_height4 < 4) {
        mask |= 0x10;
    }
    if ((support & 2) != 0 && 4 < sub_x && 4 < sub_y && s2 == 1
        && s3 == 1 && sis_height5 < 4) {
        mask |= 0x20;
    }
    if ((support & 4) != 0 && 4 < sub_x && sub_y < 4 && s2 == 1
        && s3 == -1 && sis_height6 < 4) {
        mask |= 0x40;
    }
    if ((support & 8) != 0 && sub_x < 4 && sub_y < 4 && s2 == -1
        && s3 == -1 && sis_height7 < 4) {
        mask |= 0x80;
    }

    if (mask == 0 || !support_marble_class(c)) {
        if (mask == 0 && (int)(int8_t)slot->support_state != 2) {
            slot->support_state = 0;
            slot->unk_08.all = 0;
            if (0x60000 < (int32_t)slot->ground.all - ground) {
                slot->support_state = 2;
                slot->fall_tile_x = tile_x;
                slot->fall_tile_y = tile_y;
                slot->unk_08.all = 0xFFFFA000u;
                if (c != 0x12 && c != 0x20) {
                    sis_sound_request(0x45);
                }
            }
        }
    } else {
        if ((int)(int8_t)slot->support_state == 0) {
            slot->support_mask = 0;
        }
        if ((int)(int8_t)slot->support_mask != mask
            && (int)(int8_t)slot->support_state != 2) {
            slot->support_state = 1;
            slot->fall_tile_x = tile_x;
            slot->fall_tile_y = tile_y;
            slot->support_mask = (uint8_t)mask;
            slot->unk_08.all = 0xFFFFA000u;
        }
    }

    if ((int)(int8_t)slot->support_state == 1) {
        int16_t d2 = (int16_t)(tile_x - slot->fall_tile_x);
        int16_t d3 = (int16_t)(tile_y - slot->fall_tile_y);
        int16_t best = -1;
        int16_t besth = 0;

        if (d2 < 0) {
            d2 = (int16_t)(-(int32_t)d2);
        }
        if (d3 < 0) {
            d3 = (int16_t)(-(int32_t)d3);
        }
        if (d2 < 2 && d3 < 2) {
            for (int b = 0; b != 8; b++) {
                const int u = (1 << b) & (int)(int8_t)slot->support_mask;
                int16_t h = 0;
                int s4 = 5;
                int s6 = 5;

                if (u == 1) {
                    h = sis_height0;
                    if (d2 == 0) {
                        s4 = (int)sub_x;
                    }
                } else if (u == 2) {
                    h = sis_height1;
                    if (d3 == 0) {
                        s4 = 7 - (int)sub_y;
                    }
                } else if (u == 4) {
                    h = sis_height2;
                    if (d2 == 0) {
                        s4 = 7 - (int)sub_x;
                    }
                } else if (u == 8) {
                    h = sis_height3;
                    if (d3 == 0) {
                        s4 = (int)sub_y;
                    }
                } else if (u == 0x10) {
                    h = sis_height4;
                    if (d2 != -1 && d3 != 1) {
                        s4 = (int)sub_x;
                        s6 = 7 - (int)sub_y;
                    }
                } else if (u == 0x20) {
                    h = sis_height5;
                    if (d2 != 1 && d3 != 1) {
                        s4 = 7 - (int)sub_x;
                        s6 = 7 - (int)sub_y;
                    }
                } else if (u == 0x40) {
                    h = sis_height6;
                    if (d2 != 1 && d3 != -1) {
                        s4 = 7 - (int)sub_x;
                        s6 = (int)sub_y;
                    }
                } else if (u == 0x80) {
                    h = sis_height7;
                    if (d2 != -1 && d3 != -1) {
                        s4 = (int)sub_x;
                        s6 = (int)sub_y;
                    }
                }
                if (s4 < 5 || s6 < 5) {
                    int cv;

                    if ((s6 < s4 && s4 < 5) || 4 < s6) {
                        cv = (int)(int8_t)at_b(SIS_SUPPORT_RANK_ADDR
                                               + (uint32_t)s4);
                    } else {
                        cv = (int)(int8_t)at_b(SIS_SUPPORT_RANK_ADDR
                                               + (uint32_t)s6);
                    }
                    if (best == -1 || cv < best) {
                        besth = h;
                        best = (int16_t)cv;
                    }
                }
            }
        }
        if (best == -1) {
            slot->support_state = 2;
            slot->unk_08.all = 0xFFFFA000u;
            if (c != 0x12 && c != 0x20) {
                sis_sound_request(0x45);
            }
        } else if (0 < (int)besth - (int)best) {
            slot->ground.all = (uint32_t)((int32_t)(besth - best) * 0x10000
                                          + (int32_t)slot->ground.all);
        }
    }
}
