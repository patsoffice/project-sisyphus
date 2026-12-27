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
#include "romcall.h"  /* $1AD54 and $2FFB8, Atari's still */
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
        sis_rom_2ffb8((int32_t)(int8_t)at_b(SIS_TERRAINBANK_ADDR
                                             + (uint32_t)(int32_t)
                                                   (int16_t)sis_level));

        for (i = 0; i < (int32_t)nruns; i++) {
            sis_heartbeat[0]++;
            if ((i & 0xF) == 0) {
                word = (int16_t)rd_be16(bits);
                bits += 2;
            }
            sis_rom_1ad54((int32_t)SIS_OFF(runs), (int32_t)paint_row,
                          (int32_t)paint_col, (int32_t)height,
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

        sis_rom_2ffb8((int32_t)(int16_t)sis_access_idx_arg);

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
