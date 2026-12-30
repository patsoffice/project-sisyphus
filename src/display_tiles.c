/* The playfield tile layer: $12174, the clear.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <stdint.h>

#include "cpuops.h" /* SIS_REG, to keep the clear's counter in a register */
#include "display_tiles.h"
#include "membus.h"
#include "memmap.h"

/* What the terrain build reaches. */
#include "level.h"    /* struct sis_level_header, the band's shape */
#include "recmap.h"   /* sis_lvlrec, sis_refs and sis_tsearch_bounds */
#include "romcall.h"  /* $2FFB8, Atari's still */
#include "slapstic.h"  /* sis_bank_read, $2FFB8 */
#include "sysctl.h"   /* sis_bank_select, which $1AD54 tails into */
#include "romdata.h"  /* sis_pf_rowbase, the playfield's row bases */
#include "tsearch.h"  /* sis_tclassify and struct sis_tilegroup */

/* $12174, tagged for tools/audit.py (FUN_00012174).
 *
 * CLEAR THE PLAYFIELD. $800 longs from $A00000, which is the whole 64
 * by 64 tile plane: 4096 cells of a word each, the extent the cell's
 * own note derives from the row table at $1EB3A rather than from this
 * loop.
 *
 * $121A6'S TWIN, down to the instruction. Atari wrote the pair twice
 * with the base and the count changed and nothing else, which is why
 * the two ports read alike: a `lea`, a `move.w` of the count, a
 * `clr.l (A0)+` and a `dbf`. The shared shape is Atari's and not a
 * helper waiting to be factored out; one of them clears color RAM on a
 * board that decodes 2048 bytes there, and the other clears tile RAM on
 * a board that decodes 8192, and the two counts answer to different
 * hardware.
 *
 * THE COUNTER IS PINNED FOR THE REASON $121A6'S IS. Left to itself GCC
 * drops the counter and tests the pointer against the end address with
 * `cmpa.l #$A02000`, which costs more per iteration than the `subq.w`
 * and `bne` a pinned D0 gets. cycles_planted carries the measurement
 * for both. */
void sis_tiles_clear(void)
{
    SIS_REG(uint32_t, a, "a0") = SIS_PLAYFIELD_ADDR;
    SIS_REG(uint16_t, n, "d0") = (uint16_t)(SIS_PLAYFIELD_LEN / 4u);

    do {
        at_put32(a, 0);
        a += 4u;
        n--;
    } while (n != 0u);
}

/* $12186, tagged for tools/audit.py (FUN_00012186).
 *
 * CLEAR A COLUMN BAND OF THE TILE PLANE, which is what sits between
 * sis_tiles_clear above and sis_palette_clear in src/palette.c: all
 * three are clears Atari wrote from the same four instructions, and
 * $1139A calls this one in the middle of the level teardown, after the
 * palette goes and before the text and motion objects do.
 *
 * WHAT IT ACTUALLY COVERS, because "a strided clear" hides the shape.
 * A row of the plane is 64 cells of a word, so 128 bytes. This starts
 * at byte 6 - cell THREE - clears 18 longs, which is 36 cells, then
 * skips $38 and starts the next row. Sixty-four rows of that is cells
 * 3 through 38 of every row and the whole 8192-byte span from
 * $A00006, with 56 of every 128 bytes left alone. The band is a
 * COLUMN RANGE and not the whole plane, which is the one thing a port
 * can get wrong while still looking right: clearing 8192 contiguous
 * bytes passes any check that only looks at what was cleared.
 *
 * BOTH COUNTERS ARE OFF BY ONE FROM THE IMMEDIATES. `dbf` runs until
 * its counter passes -1, so #$11 is EIGHTEEN longs and #$3F is
 * SIXTY-FOUR rows.
 *
 * THE INNER COUNT IS RELOADED INSIDE THE OUTER LOOP. $12190 is the
 * outer loop's target, not $12194, so every row gets a fresh 18. A
 * port that hoisted the reload clears the first row and then runs off
 * the end of the plane.
 *
 * THE REGISTERS ARE PINNED FOR THE REASON sis_tiles_clear's ARE. Left
 * alone GCC tests the pointer against an end address instead of
 * counting down, which costs more per iteration than the `subq.w` and
 * `bne` a pinned counter gets.
 *
 * THE ROW POINTER IS SEPARATE FROM THE WALKING ONE, AND THAT IS NOT
 * STYLE. Written the way the ROM reads - one pointer, advanced by $38
 * after the inner loop - gcc kept the row base alive by copying the
 * walking pointer into A1 on EVERY INNER ITERATION and reconstructing
 * the advance as `lea %a1@(60)`. Correct, and 18 extra `moveal`s a row
 * over 64 rows. Giving the row its own register and advancing it by
 * 128 hoists the copy out: the inner loop is now `clr.l (a0)+`, a
 * `subq.w` and a `bne`, against Atari's `clr.l (a0)+` and `dbf`. Three
 * instructions against two is the floor here, because gcc has no way
 * to emit `dbf`. */
void sis_tiles_clear_cols(void)
{
    SIS_REG(uint32_t, row, "a1") = SIS_PLAYFIELD_ADDR + 6u;
    SIS_REG(uint16_t, rows, "d1") = 64u;

    do {
        SIS_REG(uint32_t, a, "a0") = row;
        SIS_REG(uint16_t, n, "d0") = 18u;

        do {
            at_put32(a, 0);
            a += 4u;
            n--;
        } while (n != 0u);

        row += 128u;
        rows--;
    } while (rows != 0u);
}

/* $17044, tagged for tools/audit.py (FUN_00017044).
 *
 * STAMP THE TITLE LOGO into the playfield: six rows of twenty words
 * from sis_titletiles, laid at $A00116 with $58 added after each row
 * so the destination advances a full 128-byte playfield row while
 * only 40 of those bytes are written. The 88 bytes between rows are
 * left exactly as they were.
 *
 * ITS ONE CALLER IS sis_attract_step's state 2, the HIGH ROLLERS
 * screen, which spawns three drifting marbles and shows the score
 * table before stamping this.
 *
 * THE TABLE IS COPIED AND NOT COMPUTED. The first two words ascend
 * and then stop; tools/romdata.py checks the frame-and-lettering
 * layout on every build, which is what a doc line reading as though
 * the whole run ascends cost us before.
 *
 * AND IT IS A C ARRAY NOW, not a read out of $19F04. That cell was the
 * one ROM address src/ reached that our own image never carried: it
 * sits inside $18000-$1D35B, where sys1.ld puts our code.
 *
 * BOTH SIDES WALK AS CURSORS, which is what membus.h asks for and
 * what the ROM does: `move.w (A1)+,(A0)+`. Spelling the destination
 * as an ADDRESS instead cost 8 bytes over Atari, GCC turning the
 * inner move into a six-byte double-indexed store rather than a
 * two-byte post-increment.
 *
 * 46 BYTES AGAINST ATARI'S 40, and the gap is this loop's shape
 * rather than anything above it. GCC strength-reduces the two
 * cursors into ONE byte offset indexing both, so the inner move
 * stays six bytes wide whatever the C says. SIS_REG on the two
 * pointers was measured and makes it WORSE, 54 bytes, so it is not
 * here: pinning is the lever when a value spills, and nothing
 * spills in a loop this small.
 *
 * Both counters count UP and are compared against their bound, which
 * is $17058's `cmpi.b #$14` and $17064's `cmpi.b #6`, so the inner
 * loop runs 20 times and the outer 6. */
void sis_title_stamp(void)
{
    const uint16_t *src = &sis_titletiles[0][0];
    uint8_t *dst = SIS_AT(SIS_PLAYFIELD_ADDR + 0x116u);
    uint8_t rows = 0u;

    do {
        uint8_t cols = 0u;

        do {
            wr_be16(dst, *src);
            src++;
            dst += 2;
            cols++;
        } while (cols != 0x14u);

        dst += 0x58;
        rows++;
    } while (rows != 6u);
}

/* $28D02, tagged for tools/audit.py (FUN_00028d02).
 *
 * THE SEAM STASHED AND STAMPED WHILE THE GAME IS HELD. Its only caller
 * is sis_service_poll, which calls it with 1, masks interrupts, spins
 * on the service switch while petting the watchdog, adds sixty seconds
 * to each active slot, and calls it again with 0. So the marker this
 * stamps is what is on the playfield for exactly as long as the switch
 * is held.
 *
 * SAVING ALSO WRITES, which is the half a port forgets. $28D4A reads a
 * word aside and $28D4C immediately replaces it with the row index,
 * then +$10, +$20 and +$30 for the other three. A save that only copied
 * would leave the seam unmarked and the board would disagree on the
 * first row. The order within each word matters too: the stash READ
 * comes before the stamp WRITE at the same address.
 *
 * THE ARGUMENT IS ITS LOW BYTE ONLY. $28D06 reads sp@(15), which is the
 * pushed long's last byte once the movem has put eight on the stack, so
 * a direction of $100 restores rather than saves. Neither call site can
 * produce one, and the byte is what the ROM tests.
 *
 * THE SIGN EXTENSION IS MASKED AWAY. $28D10's `ext.l` widens the scroll
 * word signed and $28D12 then ands with $0000FFF8, so a negative scroll
 * comes back as a small positive offset rather than reaching below the
 * base. Written out because reading the two instructions in isolation
 * says the opposite.
 *
 * THE STRIDE IS THE PLAYFIELD'S OWN $80. Four words take eight bytes
 * and $28D76 adds the remaining $78 to each cursor, so a row step is
 * 128 whichever branch ran. Both cursors wrap INDEPENDENTLY and after
 * each row, unsigned against the cell's last byte, by subtracting its
 * whole length - and the second cursor starts already wrapped when the
 * scroll is high enough, which is why the wrap before the loop is only
 * on that one. */
void sis_seam_stash(int32_t save)
{
    const uint8_t dir = (uint8_t)save;
    /* $28D0A-$28D22. The x16 is an `asl.l #3` and an add of the value
     * to itself, which reads as x8 until the second instruction. */
    uint32_t a = SIS_PLAYFIELD_ADDR + 0x440u
                 + (((uint32_t)(int32_t)(int16_t)sis_yscroll & 0xFFF8u)
                    * 16u);
    /* $28D24-$28D2C. The gap is the ROM's own literal. */
    uint32_t b = a + 0x1000u;
    int16_t row;

    if (b > SIS_PLAYFIELD_ADDR + SIS_PLAYFIELD_LEN - 1u) {
        b -= SIS_PLAYFIELD_LEN;
    }

    row = 0;
    do {
        if (dir != 0u) {
            /* $28D4A-$28D6A. */
            at_put16(b, at_u16(a));
            b += 2u;
            at_put16(a, (uint16_t)row);
            a += 2u;
            at_put16(b, at_u16(a));
            b += 2u;
            at_put16(a, (uint16_t)(row + 0x10));
            a += 2u;
            at_put16(b, at_u16(a));
            b += 2u;
            at_put16(a, (uint16_t)(row + 0x20));
            a += 2u;
            at_put16(b, at_u16(a));
            b += 2u;
            at_put16(a, (uint16_t)(row + 0x30));
            a += 2u;
        } else {
            /* $28D6E-$28D74. */
            int16_t k = 0;

            do {
                at_put16(a, at_u16(b));
                a += 2u;
                b += 2u;
                k++;
            } while (k != 4);
        }

        /* $28D76-$28DA8. */
        b += 0x78u;
        if (b > SIS_PLAYFIELD_ADDR + SIS_PLAYFIELD_LEN - 1u) {
            b -= SIS_PLAYFIELD_LEN;
        }
        a += 0x78u;
        if (a > SIS_PLAYFIELD_ADDR + SIS_PLAYFIELD_LEN - 1u) {
            a -= SIS_PLAYFIELD_LEN;
        }
        row++;
    } while (row != 0x10);
}

/* $1A9CC, tagged for tools/audit.py (FUN_0001a9cc).
 *
 * PACK ONE PAINTER ROW. Eight values at `src` on an EIGHT-BYTE stride,
 * squeezed into ten bytes as 10-bit big-endian fields, six rounds of it
 * with the source advancing $40 a round. docs/ab-ram.md reads the
 * caller as the painter: $1A444 hands this the cell buffer at $400A9C
 * advancing 352 bytes a row, and a destination of $A00000 plus the row
 * table's entry, so the ten bytes a round land in a playfield row.
 *
 * TEN BITS, AND THE SHIFTS ARE WHY. Eighty bits is exactly the ten
 * bytes a full round writes, and every shift in the routine lines the
 * eight values up end to end with none left over: $1A9DA puts the
 * first at bits 22 to 31, $1A9E2's `ror.l #4` splits the second across
 * the long's halves at 12 to 21, $1A9EC lands the third at 2 to 11 and
 * $1A9F0's `or.b` the fourth's TOP TWO at 0 and 1. The second long
 * resumes with the fourth's remaining eight and the word finishes the
 * seventh's low six beside the eighth. A field of any other width
 * would leave a gap or an overlap at one of those seams.
 *
 * NOTHING IS MASKED, SO THIS IS WORD ARITHMETIC AND NOT A BITFIELD
 * PACK. The ROM shifts whole words and ORs them; a value with a bit
 * above 9 set runs into its neighbor rather than being truncated, and
 * the port has to do the same. Written as the ROM writes it, one
 * `uint16_t` step at a time, rather than as a tidy expression over
 * masked fields.
 *
 * THE THREE `&` MASKS BELOW ARE DOCUMENTATION AND NOT ARITHMETIC. They
 * are where the ROM uses a ROTATE instead: `ror.l #4` on a zero-extended
 * word leaves the low four bits at the long's top, and `swap` brings
 * them back as bits 12 to 15, so the field width comes from the rotate
 * distance. Spelling it as `(s1 & 0xF) << 12` says the same thing, and
 * the `uint16_t` cast is what enforces it: widening the mask by a bit
 * pushes that bit to 16, where the cast drops it. Tested, which is why
 * it is written down - the teeth list for this routine carries three
 * mask-widening mutations as EQUIVALENT rather than uncaught, and
 * dropping a mask altogether passes too.
 *
 * WHAT THE VALUES ARE: PALETTE INDICES, not heights. Ten bits is the
 * width of the board's shared 1024-entry index space - alpha at $000,
 * motion at $100, playfield at $200, translucent at $300 - and
 * diff_1a9cc.rhai measured it rather than reading it off: $3FF in all
 * eight source slots of a live call came back as ten $FF bytes with
 * nothing past them, so the eighty bits carry no gap and no spill. A
 * playfield CELL is a different thing, one word of hflip, a 7-bit PROM
 * lookup and the low byte of a tile code, which is what this packer was
 * called for years before that measurement.
 *
 * THE LAST ROUND IS CUT SHORT MID-FIELD. $1A9F6 tests the round
 * counter AFTER the first long is stored, so round five writes four
 * bytes and returns: three whole values and the top two bits of a
 * fourth, 54 bytes in all. The stream is therefore 43 fields and two
 * bits, not a whole number of values, which is the shape of the
 * consumer and not an accident of this loop. */
void sis_paint_row(uint32_t dst, uint32_t src)
{
    int16_t round = 0;

    for (;;) {
        const uint16_t s0 = rd_be16(SIS_AT(src));
        const uint16_t s1 = rd_be16(SIS_AT(src + 0x08u));
        const uint16_t s2 = rd_be16(SIS_AT(src + 0x10u));
        const uint16_t s3 = rd_be16(SIS_AT(src + 0x18u));
        /* $1A9E2's rotate puts the second value's low four bits at the
         * long's top and its high six in the low word; the `or.w` adds
         * the first value beside them and $1A9E6's swap brings the
         * pair down. */
        uint32_t d0 = ror_l((uint32_t)s1, 4);

        d0 |= (uint32_t)(uint16_t)(s0 << 6);
        d0 = swap_w(d0);
        d0 |= (uint32_t)(uint16_t)(s2 << 2);
        /* $1A9F0 is `or.b (0x18,A1),D0b`: it reads the BYTE at +$18, not
         * the word, and reaches the long's low byte only. Read as a byte
         * here too. `s3 >> 8` is the same value and costs three
         * instructions to the one this takes, the word already being in
         * a register for the next long rather than for this one. */
        d0 |= (uint32_t)at_b(src + 0x18u);
        at_put32(dst, d0);
        dst += 4u;

        if (round == 5) {
            return;
        }

        {
            const uint16_t s4 = rd_be16(SIS_AT(src + 0x20u));
            const uint16_t s5 = rd_be16(SIS_AT(src + 0x28u));
            const uint16_t s6 = rd_be16(SIS_AT(src + 0x30u));

            /* The seventh value is rotated ONCE and read TWICE: its low
             * word joins this long and $1AA24's swap brings its high six
             * bits down to start the trailing word. */
            uint32_t d1 = ror_l((uint32_t)s6, 6);

            d0 = ror_l((uint32_t)s4, 2);
            d0 |= (uint32_t)(uint16_t)(s3 << 8);
            d0 = swap_w(d0);
            d0 |= (uint32_t)(uint16_t)(s5 << 4);
            d0 |= (uint32_t)(uint16_t)d1;
            at_put32(dst, d0);
            dst += 4u;

            /* THE EIGHTH VALUE IS READ HERE AND NOT WITH THE OTHERS.
             * $1AA26 reads it at the end, after both longs are stored,
             * and reading it early costs a stack slot: with four words
             * and two rotations live at once GCC spills one, which adds
             * a `subq.l #4,SP` to the prologue and a word store per
             * round. */
            d1 = swap_w(d1);
            d1 |= (uint32_t)rd_be16(SIS_AT(src + 0x38u));
            at_put16(dst, (uint16_t)d1);
            dst += 2u;
        }

        src += 0x40u;
        round++;
    }
}

/* THE PAINT BUFFER, AND IT IS THE RECORD BLOCK'S OWN BYTES. $400A9C
 * through $401C47 has two tenants in time: while a level is being built
 * it is a flat grid of struct sis_tilegroup, 24 rows of
 * SIS_TCLASS_GROUPS, and once the level runs it is the drive, actor,
 * acid, enemy, mini and bird arrays recmap.h declares there. The
 * builder zeroes all of it on the way out, which is what hands the
 * records a clean block; build/memmap.h's note on sis_driverec has the
 * frame windows that were watched to establish it.
 *
 * SPELLED FROM THE RECORD BASE rather than as its own cell, because a
 * second cell over the same bytes is exactly the overlap the map
 * rejects, and rightly: there is one block here and two readings of
 * it. */
#define TILEBUF_ADDR SIS_DRIVEREC_ADDR
#define TILEBUF_ROWS 24
#define TILEBUF_ROW_BYTES ((uint32_t)SIS_TCLASS_GROUPS \
                           * sizeof(struct sis_tilegroup))

/* ATARI'S OWN LINK FRAME, and that is the justification for gathering
 * these rather than passing them. $1AD54 opens with `link.w A6,-0x1c`
 * and keeps exactly this set in those 28 bytes, because two copies of
 * the paint nest read them; the alternatives here are a helper with
 * twelve parameters or the same forty lines transcribed twice.
 *
 * NOT A CONTEXT STRUCT. Nothing in it is an address the caller chose:
 * the group block is a map cell the body reaches directly, and `sbase`
 * and `sp` are the height stream this strip's own `top` selected. */
struct strip_frame {
    int16_t col0;               /* A6-$02 */
    int16_t col1;               /* A6-$04, (col0 - 1) + cspan */
    int16_t row0;               /* A6-$08 */
    int16_t row1;               /* A6-$06, (row0 - 1) + rspan */
    int16_t diag0;              /* D5, the caller's second argument */
    int16_t rowbase;            /* D4, its third */
    int16_t diags;              /* its fourth, the diagonal bound */
    int16_t base;               /* A6-$0C */
    int16_t negate;             /* A6-$0A, `dir & 8` */
    const uint8_t *sbase;       /* A6-$1C, for the wrap */
    const uint8_t *sp;          /* A2 */
};

/* $1AD54. PAINT ONE STRIP OF THE HEIGHT FIELD, then ask for the bank the
 * next one reads from.
 *
 * A STRIP IS A RECTANGLE IN (column, row) AND A DIAGONAL BAND ON SCREEN.
 * The walk covers col0..colN by row0..rowN, and each cell is projected:
 * the DIAGONAL is `row + col - diag0` and the SCREEN ROW is
 * `(diag >> 1) + (rowbase - col)`. Both are clipped, and a clipped cell
 * is skipped but STILL CONSUMES ITS SAMPLE - see strip_cell.
 *
 * EACH SAMPLE LANDS IN ONE, TWO OR ALL FOUR of a group's corner words,
 * by where the cell sits in the strip. The nine cases are a 3x3 over
 * (first column, interior, last column) x (first row, interior, last
 * row), and the corner the sample takes is the one FACING INTO the
 * strip: a cell on the first column writes the two corners on that side
 * and leaves its neighbor's, which is what makes adjacent strips meet
 * rather than overwrite. A single-cell strip is first and last on both
 * axes, so it writes corner[2] alone.
 *
 * THE FOUR CORNERS WIND. corner[0] is the high-column high-row corner
 * and the indices go round the group, not across it: the ROW half of the
 * index FLIPS with the column, which is why the nine cases are written
 * out rather than computed from two booleans. Reading them as a
 * (col,row) pair gets four of the nine wrong and all four are interior
 * edges, where a wrong corner is a seam one tile wide.
 *
 * THE WALK HAS TWO ORDERS and the direction picks which. $1AECE sends
 * directions 4 to 7 into a second copy of the whole nest with the loops
 * swapped. Atari's two copies are the same forty instructions twice,
 * which is a compiler unswitching one loop; what differs is the axis the
 * STREAM advances along, and that is observable in the paint, so the
 * order is kept rather than collapsed.
 *
 * THE LOOPS END ON INEQUALITY. $1AFDE and $1AFEA are `bne`, not a
 * comparison, so a step that misses the end walks forever. That is safe
 * only because every entry of sis_steps is +1 or -1 and the end is set
 * exactly one step past: colN + 1 going up, col0 - 1 going down. It is
 * also why the step pair is READ rather than derived from the direction
 * bits - directions 1 and 5 share their low two bits and do not share
 * their steps.
 *
 * THE FLAG WORD IS A BANK REQUEST. The tail hands it to $2BC5C, whose
 * port is sis_bank_select: bit 0 from the start column's parity, bit 1
 * from the spans, $10 and a bank number from `base`, $80 and the table
 * index from `top`. It is assembled even when nothing is painted, which
 * is the whole of what a strip with its visibility bit clear does.
 *
 * NO `mem` AND NO BASE. The group block is SIS_DRIVEREC_ADDR, which the
 * builder borrows for the whole of a level build; build/memmap.h's note
 * on that cell has the frame windows.
 *
 * ONE FIELD'S SIGNEDNESS CANNOT BE OBSERVED, and this was measured on
 * the board rather than argued. `cspan` is read SIGNED, by the `ext.w`
 * at $1AD94, and a port reading it unsigned agrees with this one on
 * every vector diff_1ad54.rhai carries. The reason is that Atari's own
 * walk cannot survive a negative span: the loops end on inequality, so a
 * `cspan` of -1 puts colN two below col0 and neither step direction ever
 * lands on the end. Measured at directions 0 and 2, spans of -1 and -128
 * both take the watchdog where +4 returns. The signed reading is kept
 * because it is Atari's; the honest statement is that no call which
 * returns can tell the two readings apart.
 *
 * EVERYTHING ELSE IN HERE IS COVERED. diff_1ad54.rhai reports a
 * difference for each of the nine quadrant cases taken on its own, for
 * either clip arm skipping the stream, for the loop orders exchanged,
 * for the step pair computed from the direction bits instead of read,
 * and for the `& 1` missing from the row bound.
 *
 * 0.78x, 22,365 cycles against the ROM's 28,563, planted on level 1's
 * first strip: a 7x7 square, so 49 cells through the body below.
 *
 * ALWAYS_INLINE IS WHAT BOUGHT THAT, and it is not a flourish. As an
 * out-of-line static this measured 1.26x, 36,269 cycles, because every
 * cell paid a jsr, three pushed arguments and an rts that Atari's code
 * does not: its two copies of the nest have the body INSIDE them, which
 * is a compiler unswitching one loop. Inlining here puts the body in
 * both copies the same way, so the attribute restores the ROM's shape
 * rather than overriding the compiler's judgment about this one. */
static inline __attribute__((always_inline))
void strip_cell(struct strip_frame *f, int16_t col,
                           int16_t row)
{
    /* $1AEE4: the diagonal, and $1AEEA/$1AEF4 clip it at both ends. The
     * bound test is `cmpa.w` then `bge`, so it is SIGNED and excludes
     * the bound itself. */
    const int16_t diag = (int16_t)((int16_t)(row + col) - f->diag0);

    if (diag >= 0 && diag < f->diags) {
        /* $1AEFC: `asr.w #1` on the diagonal, so it rounds toward
         * MINUS infinity on an odd negative - which the clip above has
         * already ruled out, and the shift is kept signed anyway. */
        const int16_t srow = (int16_t)((int16_t)(diag >> 1)
                                       + (int16_t)(f->rowbase - col));

        /* $1AF16: 22 rows, one fewer on an ODD diagonal. The ROM builds
         * that bound in LONG arithmetic from `moveq #$16` and compares
         * with `cmp.l`, which is why the row is widened here too. */
        if (srow >= 0
            && (int32_t)srow < (int32_t)0x16 - (int32_t)(diag & 1)) {
            /* Through void *, like sis_terrain_build's own cast below:
             * SIS_AT is a cast on m68k and an offset into the image on
             * the host, and -Wcast-align objects to the direct form. */
            struct sis_tilegroup *const grp =
                &((struct sis_tilegroup *)(void *)SIS_AT(TILEBUF_ADDR))
                     [(int32_t)diag * SIS_TCLASS_GROUPS + (int32_t)srow];
            /* $1AF40: the negate arm computes `base - sample` rather
             * than `base + -sample`. The two agree on every value a
             * byte can hold, including $80, because the subtraction is
             * done at word width. */
            /* THROUGH uint16_t BOTH WAYS, because the wrap is the
             * behavior: $1AF4E and $1AF56 are `sub.w` and `add.w`, so a
             * base near a word's end and a sample of 127 wrap rather
             * than widen. Signed overflow in C is undefined and
             * clang-tidy objects to the bare narrowing, which is the
             * same objection spelled twice. */
            // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
            const uint16_t s = (uint16_t)(int16_t)(int8_t)*f->sp;
            const int16_t v =
                (int16_t)(f->negate != 0
                              ? (uint16_t)((uint16_t)f->base - s)
                              : (uint16_t)(s + (uint16_t)f->base));

            if (col == f->col0) {
                if (row == f->row0) {
                    grp->corner[2] = v;                 /* $1AF66 */
                } else if (row == f->row1) {
                    grp->corner[3] = v;                 /* $1AF7C */
                } else {
                    grp->corner[2] = v;                 /* $1AF74 */
                    grp->corner[3] = v;
                }
            } else if (col != f->col1) {
                if (row == f->row0) {
                    grp->corner[1] = v;                 /* $1AF8E */
                    grp->corner[2] = v;
                } else if (row != f->row1) {
                    grp->corner[0] = v;                 /* $1AF9C */
                    grp->corner[1] = v;
                    grp->corner[2] = v;
                    grp->corner[3] = v;
                } else {
                    grp->corner[0] = v;                 /* $1AFA6 */
                    grp->corner[3] = v;
                }
            } else {
                if (row == f->row0) {
                    grp->corner[1] = v;                 /* $1AFB4 */
                } else if (row != f->row1) {
                    grp->corner[0] = v;                 /* $1AFC0 */
                    grp->corner[1] = v;
                } else {
                    grp->corner[0] = v;                 /* $1AFC6 */
                }
            }
        }
    }

    /* $1AFC8, AND EVERY CLIP ARM ABOVE BRANCHES HERE. A cell outside the
     * window still consumes its byte, so a port that returned early from
     * the clip would paint the next in-range cell from the wrong sample
     * - and would agree with this one on any strip that never leaves the
     * window. The sentinel is tested AFTER the step and compared as a
     * zero-extended long against $80, so the sentinel byte is never used
     * as a sample and a sample of -128 is the terminator. */
    ++f->sp;
    if (*f->sp == 0x80u) {
        f->sp = f->sbase;
    }
}

/* $1AD54's own body, tagged for tools/audit.py (FUN_0001ad54). */
void sis_strip_paint(const struct sis_strip_rec *rec, int32_t diag0,
                     int32_t rowbase, int32_t diags, int32_t visible)
{
    /* SIGN-EXTENDED, by the `ext.w` at $1AE08. clang-tidy asks for a
     * cast through unsigned char here, which would be the one thing this
     * must not do; src/bios.c suppresses the same check for the same
     * reason at three descriptor reads. */
    // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
    const int16_t top = rec->top;
    const int16_t base = (int16_t)rd_be16(rec->base);
    uint16_t flags = 0;

    /* $1AD7A tests bit 0 of the RAW byte, before the sign extension that
     * follows it, and sets the bit when the column is EVEN. */
    if ((rec->col0 & 1) == 0) {
        flags |= 1u;
    }
    /* $1ADB8 adds the two spans as LONGS, after sign-extending cspan and
     * zero-extending rspan, and takes bit 2 of the sum. At byte width
     * the carry out of bit 7 would be lost; the operands cannot reach
     * that far, so the width is Atari's rather than required. */
    if ((((int32_t)rec->rspan + (int32_t)rec->cspan) & 4) != 0) {
        flags |= 2u;
    }
    /* $1ADEC: bit 1 of `base` brings in $10 AND its own bits 2 and 3,
     * which sis_bank_select reads as the bank number. */
    if ((base & 2) != 0) {
        flags |= (uint16_t)((base & 0xC) + 0x10);
    }
    /* $1AE0A and $1AE1A, both off the sign-extended `top`. */
    if ((top & 0x80) != 0) {
        flags |= 0x80u;
    }
    flags |= (uint16_t)(top & 0x60);

    /* $1AE24 reads the LOW WORD of the fifth argument. The caller pulls
     * one bit out of a mask word per strip, so a strip whose bit is
     * clear paints nothing and asks for its bank anyway. */
    if ((int16_t)visible != 0) {
        const uint16_t dir = (uint16_t)(rec->dir & 7u);
        /* $1AE64: the direction indexes sis_steps by four, as a pair of
         * words. READ, NOT DERIVED: directions 1 and 5 share their low
         * two bits and hold different pairs. */
        const int16_t stepc = at_s16(SIS_STEPS_ADDR + (uint32_t)dir * 4u);
        const int16_t stepr = at_s16(SIS_STEPS_ADDR + (uint32_t)dir * 4u
                                     + 2u);
        /* $1AE3E: two dereferences, the header's +$20 table and then the
         * entry `top & $1F` picks out of it. */
        const uint32_t tab = rd_be32(sis_lvlrec->streams_ptr);
        const uint8_t *const sbase =
            SIS_AT(at_u32(tab + (uint32_t)(top & 0x1F) * 4u));
        struct strip_frame f;
        int16_t cstart;
        int16_t cend;
        int16_t rstart;
        int16_t rend;
        int16_t col;
        int16_t row;

        /* Sign-extended by $1AD6C's `ext.w`, where row0 below is masked
         * to a byte by $1AD8E. The suppression is the same one as on
         * `top` above. */
        // NOLINTNEXTLINE(bugprone-signed-char-misuse,cert-str34-c)
        f.col0 = rec->col0;
        f.row0 = rec->row0;
        f.col1 = (int16_t)((int16_t)(f.col0 - 1) + rec->cspan);
        f.row1 = (int16_t)((int16_t)(f.row0 - 1) + rec->rspan);
        f.diag0 = (int16_t)diag0;
        f.rowbase = (int16_t)rowbase;
        f.diags = (int16_t)diags;
        f.base = base;
        f.negate = (int16_t)(rec->dir & 8u);
        f.sbase = sbase;
        f.sp = sbase;

        /* $1AE7C and $1AEA4: a negative step starts at the FAR end and
         * stops one past the near one. */
        if (stepc < 0) {
            cstart = f.col1;
            cend = (int16_t)(f.col0 - 1);
        } else {
            cstart = f.col0;
            cend = (int16_t)(f.col1 + 1);
        }
        if (stepr < 0) {
            rstart = f.row1;
            rend = (int16_t)(f.row0 - 1);
        } else {
            rstart = f.row0;
            rend = (int16_t)(f.row1 + 1);
        }

        /* $1AECE is `moveq #4,D2; cmp.w D3w,D2w; ble`, so four and above
         * take the column-outer nest. */
        /* BOTH BOUNDS ARE TESTED BEFORE THE FIRST PASS. $1AED8 and
         * $1AEE0 branch straight to their tests, so a span of ZERO puts
         * start and end together and paints nothing at all. A do-while
         * here would paint a whole row instead, and it agrees with this
         * on every strip the game actually carries; measured on the
         * board, a 1x1 strip paints its corner and a 0x0 strip paints
         * nothing, both reaching the bank request.
         *
         * WHAT DOES RUN AWAY IS A NEGATIVE COLUMN SPAN. `cspan` of -1
         * puts colN two below col0, a +1 step never lands on the end,
         * and the walk leaves the block: on the board that one takes
         * the watchdog. diff_1a444.rhai's fixture avoids it by staging
         * a real span, though the note there names a zero span as the
         * cause. */
        if (dir < 4u) {
            for (row = rstart; row != rend; row = (int16_t)(row + stepr)) {
                for (col = cstart; col != cend;
                     col = (int16_t)(col + stepc)) {
                    strip_cell(&f, col, row);
                }
            }
        } else {
            for (col = cstart; col != cend; col = (int16_t)(col + stepc)) {
                for (row = rstart; row != rend;
                     row = (int16_t)(row + stepr)) {
                    strip_cell(&f, col, row);
                }
            }
        }
    }

    /* $1B114: the bank request, sign-extended to a long. $2BC5C's answer
     * is discarded here and at $1A53A above, which sis_bank_select's own
     * comment records. */
    (void)sis_bank_select((int16_t)flags);
}

/* $1A444, tagged for tools/audit.py (FUN_0001a444).
 *
 * THE TERRAIN BUILD, BAND BY BAND. Each pass of the outer loop clears
 * the paint buffer, paints every strip record into it through $1AD54,
 * applies a patch list of single cells, classifies each row through
 * $1AA38, and writes out pairs of rows to the playfield through
 * $1A9CC. The level's bit stream says which of the two paint arms each
 * strip takes, and the stream itself is what ends the loop.
 *
 * THE STREAM IS ONE WALK ACROSS EVERY BAND. $1A462 reads the pointer
 * once, before the loop, and each band eats its own run bits and then a
 * patch list of (position, value) pairs. A list ends on $FFFE or
 * $FFFF, and WHICH ONE DECIDES WHETHER THE LEVEL IS DONE: both leave
 * the patch loop, and only $FFFF leaves the band loop. Two terminators
 * that differ in one bit are easy to read as one.
 *
 * THE BAND HEIGHT IS 24 ROWS OR WHAT IS LEFT. $1A4B4 compares the
 * band's top against the level's row bound less 24 in LONG arithmetic
 * and takes the remainder in WORD arithmetic, so a level whose rows are
 * not a multiple of 24 finishes on a short band.
 *
 * THE BANK IS ARMED TWICE PER BAND, at $1A4EC with a byte from
 * sis_terrainbank and at $1A5B0 with sis_access_idx_arg. $2FFB8 is a
 * dummy read at $80080 + n * 32, which is the slapstic selecting a ROM
 * bank: the strip records and the class table are read through that
 * window, so the two calls are part of what the loops mean rather than
 * bookkeeping around them.
 *
 * THE FINAL CLEAR IS COMPUTED FROM THE BLOCK'S ENDS, $401C48 less the
 * base over four, which is 1,131 longs: the whole record block through
 * the height grid. The per-band clear is $420 longs, which is 24 rows
 * of 22 groups exactly and 300 bytes short of the whole.
 *
 * ONE LINE HERE CANNOT BE GOT WRONG. The short-band test reads `band >
 * rows - 24`, and writing it `>=` changes nothing: at a band top of
 * exactly rows - 24 the remainder IS 24, so both readings paint a full
 * band. The teeth run reports it as a hole and it is not one; thirty of
 * the other thirty-three breakages fail the differential and three do
 * not compile.
 *
 * NO BOARD ROW. The build spans about 180 frames at every level start
 * (the frame windows are in build/memmap.h's note on sis_driverec), so
 * the effects oracle drops every probe as crossed and a cycle count
 * would be $1AD54 and the ten bands. diff_1a444.rhai is the check: it
 * stages a level record above the block, drives the bands from a
 * hand-written stream, and reads the two loops' arguments at
 * sis_tclassify and sis_paint_row. */
void sis_terrain_build(void)
{
    uint8_t *const cells = SIS_AT(TILEBUF_ADDR);
    /* The same bytes as longs, for the two clears. SIS_AS takes an
     * ADDRESS and this is already a pointer: spelling it SIS_AS(uint32_t,
     * cells) compiles on m68k, where SIS_AT is a cast, and adds a pointer
     * to a pointer on the host, where it is an offset into the image. */
    uint32_t *const words = (uint32_t *)(void *)cells;
    const struct sis_level_header *const hdr = sis_lvlrec;
    const int16_t nruns = (int16_t)rd_be16(hdr->runs);
    const int16_t rows = (int16_t)rd_be16(hdr->rows);
    const uint8_t *bits = SIS_AT(rd_be32(hdr->bits_ptr));
    const int16_t *refs = sis_refs;
    int16_t word = 0;
    int16_t top = -0x18;
    int32_t i;

    sis_tsearch_bounds[1] = sis_tsearch_bounds[0]
                            + (int32_t)(int16_t)rd_be16(hdr->classes) - 1;

    do {
        const int16_t band = (int16_t)(top + 0x18);
        const int16_t paint_row = (int16_t)(band + 0x15);
        const int16_t paint_col = (int16_t)((int16_t)(band >> 1) + 0x15);
        const uint8_t *runs;
        uint8_t *cellp;
        int16_t height = 0x18;

        if ((int32_t)band > (int32_t)rows - 0x18) {
            height = (int16_t)(rows - band);
        }

        for (i = 0; i < 0x420; i++) {
            words[i] = 0;
        }

        runs = SIS_AT(rd_be32(hdr->runs_ptr));
        sis_bank_read((int32_t)(int8_t)at_b(SIS_TERRAINBANK_ADDR
                                             + (uint32_t)(int32_t)
                                                   (int16_t)sis_level));

        for (i = 0; i < (int32_t)nruns; i++) {
            sis_heartbeat[0]++;
            if ((i & 0xF) == 0) {
                word = (int16_t)rd_be16(bits);
                bits += 2;
            }
            sis_strip_paint((const struct sis_strip_rec *)(const void *)
                                runs,
                            (int32_t)paint_row, (int32_t)paint_col,
                            (int32_t)height,
                            ((int32_t)word >> (i & 0xF)) & 1);
            runs += 8;
        }

        /* $1A550: the patch list, a position word then a value word.
         * The position is the row in its high byte and the column in
         * its low, which the ROM turns into a group index the same way
         * the classifier strides rows. */
        for (;;) {
            const int32_t pos = (int32_t)(word = (int16_t)rd_be16(bits));

            bits += 2;
            if ((pos & 0xFFFE) == 0xFFFE) {
                break;
            }
            wr_be16(cells + (uint32_t)((((pos >> 8) & 0xFF)
                                            * (int32_t)SIS_TCLASS_GROUPS
                                        + (pos & 0xFF))
                                       * (int32_t)sizeof(
                                             struct sis_tilegroup)),
                    rd_be16(bits));
            bits += 2;
        }

        sis_bank_read((int32_t)(int16_t)sis_access_idx_arg);

        cellp = cells;
        for (i = 0; i < (int32_t)height; i++) {
            sis_heartbeat[0]++;
            sis_tclassify(i & 1, (int32_t)*refs,
                          (struct sis_tilegroup *)(void *)cellp);
            refs++;
            cellp += TILEBUF_ROW_BYTES;
        }

        cellp = cells;
        for (i = 0; i < (int32_t)(int16_t)(height >> 1); i++) {
            const int32_t slot = ((int32_t)band >> 1) + i;

            sis_paint_row(SIS_PLAYFIELD_ADDR
                              + (uint32_t)(int32_t)
                                    (int16_t)sis_pf_rowbase[slot],
                          SIS_OFF(cellp));
            cellp += 2u * TILEBUF_ROW_BYTES;
        }

        top = band;
    } while (word != -1);

    for (i = 0; i < (int32_t)((SIS_SND_LATCH_ADDR - TILEBUF_ADDR) / 4u);
         i++) {
        words[i] = 0;
    }
}
