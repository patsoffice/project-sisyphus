/* $1344C, the pending-draw commit.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE, AND THE REASON IS MEASURED. This started out appended
 * to display_tiles.c, which is where the tile layer lives and where it
 * reads naturally. Adding it there recompiled the rest of that unit:
 * sis_terrain_build went from $1FC bytes to $1FA, GCC having made a
 * different choice once the file was longer, and
 * tests/phosphor/diff_1a444.rhai then failed on its band count while
 * every vector of diff_1344c.rhai still passed. The routine never ran
 * in that fixture - withdrawing the substitution did not fix it, and
 * padding the early return with nops did not either. A separate unit
 * leaves display_tiles.c byte for byte what it was.
 */

#include <stdint.h>

#include "upload.h"

#include "membus.h"
#include "memmap.h"

#include "level.h"    /* struct sis_level_header, for the $19 path's tables */
#include "mobrec.h"   /* struct sis_drawreq and struct sis_drive_rec */
#include "romcall.h"  /* $2FFB8 and $1A668, Atari's still */

/* $1344C, tagged for tools/audit.py (FUN_0001344C).
 *
 * THE PENDING-DRAW COMMIT. sis_draw_frame holds a request or a null;
 * this paints that request's strip into the tile layer, copies the word
 * run behind it into sis_rlinks, publishes sis_drawn_frame and clears
 * the head again. $10504 clears all three cells before calling it,
 * which is why a null has to mean NO REQUEST rather than a request for
 * nothing.
 *
 * THE EARLY RETURN IS BEFORE THE BANK CALL. $13456 tests the cell and
 * $13466 only then selects the window, so an idle frame costs the test
 * and nothing else. The two $2FFB8 calls are not symmetric: the entry
 * one takes sis_access_fixed_arg and the exit one sis_access_idx_arg,
 * two different cells, which is why this reads as a select and a
 * restore rather than a save and a restore.
 *
 * EVERY EXIT RUNS THE TAIL. $1347A, $134D2 and $134DA all branch to
 * $13610, so a request that fails the gate or whose window is empty
 * still gets its word run copied and still clears the head. Only the
 * null test returns early. A port that tucked the tail inside the
 * painting arm would strand a request forever.
 *
 * THE ROW COUNT IS A BYTE AND THE WINDOW IS WORD-WIDE. $134B2 moves the
 * shifted scroll delta into D6w and everything after is word
 * arithmetic that wraps there, while $13530 narrows the count again
 * through D4b. docs/level-format.md and project-sisyphus-y30z carry
 * why that matters: a wider type does not clip the same way.
 *
 * tests/phosphor/diff_1344c.rhai pins the raw path on the board. The
 * $19 path cannot be pinned there, because its tile source is inside
 * the Slapstic window and that reads open bus in the emulator; see
 * sis_tile_bits in the map.
 *
 * ITS ROW IS COST-ONLY, with `abtest: false`, and the measurement is
 * the reason: over the first 1170 frames of attract this is entered 400
 * times and the request is live on EXACTLY ONE of them, gate 1 with
 * flavor $11. An A/B of the state would agree that a null stayed null
 * 399 times out of 400 and would keep agreeing if both painting arms
 * were deleted. The cost is a fair question at 400 calls, and the
 * answer is 0.88x: ROM 219 cycles against our 193, because Atari's null
 * path pays a movem.l of ten registers in and out and ours pays a
 * compare and an rts. Faster than the ROM, which is rare enough here to
 * be worth saying.
 *
 * SO THE BEHAVIOR IS PINNED BY diff_1344c.rhai ALONE, which stages a
 * request rather than waiting for one. Re-measure before trusting a row
 * here rather than assuming a hot caller means a hot routine. */
void sis_upload(void)
{
    const struct sis_drawreq *fr;
    const struct sis_drive_rec *rec;
    uint32_t tail;
    uint8_t rows = 0u;
    uint32_t dest = 0u;
    uint32_t block = 0u;
    uint8_t width = 0u;
    int16_t s8 = 0;
    int painted = 0;

    /* $13456. */
    if (at_u32(SIS_DRAW_FRAME_ADDR) == 0u) {
        return;
    }
    fr = SIS_AS_CONST(struct sis_drawreq, at_u32(SIS_DRAW_FRAME_ADDR));

    /* $13466. */
    sis_rom_2ffb8((int32_t)(int16_t)at_u16(SIS_ACCESS_FIXED_ARG_ADDR));
    rec = SIS_AS_CONST(struct sis_drive_rec, at_u32(SIS_DRAW_REC_ADDR));

    /* $13472: only draw_as 1 paints. */
    if (rec->draw_as == 1u) {
        const struct sis_level_header *const hdr =
            SIS_AS_CONST(struct sis_level_header, at_u32(SIS_LVLREC_ADDR));
        int16_t span;
        int16_t s1;
        int16_t s2;

        /* $1347E: the strip, which the $19 path leaves unadvanced
         * because its index is the pointer's own low word. */
        block = rd_be32(fr->block);
        if (rec->flavor == 0x19u) {
            /* $1348A. */
            width = 0x24u;
            span = 0x1E;
        } else {
            /* $13490: BOTH ARE BYTES, and the span is read signed
             * because $134CC sign-extends it before the compare. */
            width = at_b(block);
            span = (int8_t)at_b(block + 1u); /* NOLINT(bugprone-signed-char-misuse,cert-str34-c) */
            block += 2u;
        }

        /* $134A8: the shift is 32-bit and $134B2 then truncates to a
         * word, so the two subtractions below wrap at 16 bits. */
        s1 = (int16_t)((int16_t)(((int32_t)at_u32(SIS_CAMTOTAL_ADDR) -
                                  (int32_t)(int16_t)rd_be16(hdr->origin)) >> 3) -
                       rec->draw_rowoff - 1);
        /* $134BA: copied as a word, cleared if negative. */
        s8 = (int16_t)(s1 < 0 ? 0 : s1);
        /* $134C4: negated as a LONG and then taken as a word, which is
         * not the same as negating the word. */
        s2 = (int16_t)(-(int32_t)s1);
        if (s2 < 0) {
            s2 = 0;
        }

        /* $134CC and $134D6: the two gates, both of which fall through
         * to the tail rather than returning. */
        if (span > s8 && s2 < 0x21) {
            /* $134DE: the scroll cell is read as a word and shifted
             * right by three, so it counts eighths of a row. */
            const int32_t pg =
                (int32_t)(int16_t)at_u16(SIS_YSCROLL_ADDR) >> 3;
            int16_t win;

            dest = (uint32_t)(((pg + (int32_t)s2 - 1) * 128) +
                              (int32_t)rec->draw_col * 2 +
                              (int32_t)SIS_PLAYFIELD_ADDR + 6);
            /* $1350A: a signed compare against the base. */
            if ((int32_t)dest < (int32_t)SIS_PLAYFIELD_ADDR) {
                dest += SIS_PLAYFIELD_LEN;
            }

            /* $13520: the window is clamped as a word and the count
             * narrowed to a byte. */
            win = (int16_t)(span - s1);
            if (win > 0x21) {
                win = 0x21;
            }
            rows = (uint8_t)((uint8_t)(win + s1) - (uint8_t)s8);
            painted = 1;
        }
    }

    if (painted != 0) {
        unsigned n;

        if (rec->flavor == 0x19u) {
            /* $1353E: LEVEL 6'S HEADER, AND A LITERAL. The directory's
             * last long is fetched with `movea.l ($2BE14),A0` rather
             * than by index, so this path reads level 6's tables
             * whatever level is running. */
            const struct sis_level_header *const lvl6 =
                SIS_AS_CONST(struct sis_level_header,
                             at_u32(SIS_LEVEL_DIR_ADDR + 5u * 4u));
            /* $13544: the index is the low word of the strip's own
             * ADDRESS, taken from the register rather than read
             * through it. */
            uint32_t tilep = rd_be32(lvl6->tilesrc_ptr) +
                (uint32_t)(((int32_t)(int16_t)block + (int32_t)s8) * 2);
            uint32_t penp = rd_be32(lvl6->pensrc_ptr) + 0x4Eu +
                (uint32_t)(uint16_t)s8;

            for (n = 0; n != rows; ++n) {
                /* $1356E. */
                if ((int32_t)dest >
                    (int32_t)(SIS_PLAYFIELD_ADDR + SIS_PLAYFIELD_LEN - 1u)) {
                    dest -= SIS_PLAYFIELD_LEN;
                }
                /* $1358C: the pen stream's byte is an INDEX into
                 * sis_tile_pens, and $13596's word an index into
                 * sis_tile_bits. */
                sis_rom_1a668(dest,
                              SIS_TILE_BITS_ADDR +
                              (uint32_t)(int32_t)(int16_t)at_u16(tilep),
                              SIS_TILE_PENS_ADDR + at_b(penp));
                penp += 1u;
                tilep += 2u;
                /* $135AE: a whole row, because the callee paints one. */
                dest += 0x80u;
            }
        } else {
            /* $135C4: the payload starts past the two header bytes and
             * then skips s8 whole rows. The width is sign-extended for
             * this multiply and taken as a raw byte for the loop. */
            uint32_t src = block +
                (uint32_t)((int32_t)(int16_t)(int8_t)width * (int32_t)s8 * 2);

            for (n = 0; n != rows; ++n) {
                uint8_t k;

                /* $135D4. */
                if ((int32_t)dest >
                    (int32_t)(SIS_PLAYFIELD_ADDR + SIS_PLAYFIELD_LEN - 1u)) {
                    dest -= SIS_PLAYFIELD_LEN;
                }
                for (k = 0u; k != width; ++k) {
                    at_put16(dest, at_u16(src));
                    dest += 2u;
                    src += 2u;
                }
                /* $135F6: the rest of the row, in words. */
                dest += (uint32_t)((0x40 -
                                    (int32_t)(int16_t)(int8_t)width) * 2);
            }
        }

        /* $1360A: the frame last actually drawn, which outlives the
         * request and is written only on the painting path. */
        at_put32(SIS_DRAWN_FRAME_ADDR, at_u32(SIS_DRAW_FRAME_ADDR));
    }

    /* $13610: the tail runs on every path that got this far. */
    tail = rd_be32(fr->tail);
    if (tail != 0u) {
        /* $13620: the index word is doubled into sis_rlinks, then the
         * count, then the words. */
        uint32_t at = SIS_RLINKS_ADDR +
            (uint32_t)((int32_t)(int16_t)at_u16(tail) * 2);
        const int16_t n = (int16_t)at_u16(tail + 2u);
        uint32_t src = tail + 4u;
        uint8_t i = 0u;

        /* $1363A: A BYTE COUNTER AGAINST A WORD COUNT, sign-extended
         * for the compare, so a count past 127 does not terminate the
         * way a wider counter would. */
        while ((int16_t)(int8_t)i != n) {
            at_put16(at, at_u16(src));
            at += 2u;
            src += 2u;
            i++;
        }
    }

    /* $13642. */
    at_put32(SIS_DRAW_FRAME_ADDR, 0);
    /* $1364E: the restore, off the OTHER bank cell. */
    sis_rom_2ffb8((int32_t)(int16_t)at_u16(SIS_ACCESS_IDX_ARG_ADDR));
}
