/* The two playfield painters: $1344C, the pending-draw commit, and
 * $16F6C, the level build's row painter.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE, AND THE REASON IS MEASURED. $1344C started out appended
 * to display_tiles.c, which is where the tile layer lives and where it
 * reads naturally. Adding it there recompiled the rest of that unit:
 * sis_terrain_build went from $1FC bytes to $1FA, GCC having made a
 * different choice once the file was longer, and
 * tests/phosphor/diff_1a444.rhai then failed on its band count while
 * every vector of diff_1344c.rhai still passed. The routine never ran
 * in that fixture - withdrawing the substitution did not fix it, and
 * padding the early return with nops did not either. A separate unit
 * leaves display_tiles.c byte for byte what it was.
 *
 * THE TWO BELONG TOGETHER, which is why $16F6C joined rather than
 * starting a third unit. Both paint the playfield, both decode through
 * $1A668, both index sis_tile_bits and sis_tile_pens, and both wrap the
 * same $A00000-$A01FFF window - differently, which is a thing a reader
 * should be able to see side by side.
 *
 * ADDING IT MOVED sis_upload BY TWO BYTES, $1E4 to $1E6, and GCC also
 * outlined the $2FFB8 call into a six-byte `jmp` trampoline once a third
 * call site appeared. Both were checked rather than assumed: every
 * other function in the image kept its size, and nothing reads
 * sis_upload's stack frame, which is the thing that made the
 * display_tiles.c attempt fail. diff_1344c and diff_1a444 both still
 * pass. The trampoline is not a regression either - `jsr (A2)` is
 * cheaper than `jsr abs.l` on the 68010, so the three sites pay about
 * eight cycles each for it.
 */

#include <stdint.h>

#include "upload.h"

#include "membus.h"
#include "memmap.h"

#include "level.h"    /* struct sis_level_header, for the $19 path's tables */
#include "mobrec.h"   /* struct sis_drawreq and struct sis_drive_rec */
#include "recmap.h"   /* the typed cells: sis_lvlrec, sis_level, the bank args */
#include "tile.h"     /* sis_decode_tile, $1A668, the row both paths decode through */
#include "romcall.h"
#include "slapstic.h"  /* sis_bank_read, $2FFB8 */  /* $2FFB8 and $2FF40, Atari's still */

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
    sis_bank_read((int32_t)(int16_t)at_u16(SIS_ACCESS_FIXED_ARG_ADDR));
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
                sis_decode_tile(dest,
                              SIS_TILE_BITS_ADDR +
                              (uint32_t)(int32_t)(int16_t)at_u16(tilep),
                              SIS_OFF(sis_tile_pens) + at_b(penp));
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
    sis_bank_read((int32_t)(int16_t)at_u16(SIS_ACCESS_IDX_ARG_ADDR));
}

/* $16F6C, tagged for tools/audit.py (FUN_00016F6C).
 *
 * THE LEVEL BUILD'S ROW PAINTER: a column of playfield rows decoded
 * straight into video RAM, one $1A668 call per row. $1A236 and $10504
 * are the two callers, both of them after taking the screen down.
 *
 * THE NAME IS RECLAIMED. old-ports/tile.c carried this as sis_16f6c
 * beside a second port of its loop called sis_paint_rows, and
 * tools/coverage.py records that the split was never real: both are
 * retired, so the clearer of the two names is free for the whole of it.
 *
 * THREE BANK CALLS, AND NOT A MATCHED PAIR. $16F80 selects with
 * sis_access_fixed_arg, $16F90 hands sis_access_idx_arg to $2FF40 - a
 * different routine, which writes into the Slapstic window rather than
 * reading it - and $17036 restores with sis_access_idx_arg through
 * $2FFB8 again. The old port made none of them, because it took the two
 * table bases as parameters instead of reading them here.
 *
 * LEVEL 4 IS THE ONLY LEVEL THAT SHIFTS, and $16FAC compares the level
 * word for EQUALITY, so every other value of it takes the plain run,
 * 5 included - which is R3 of the differential. The header's +$12 extra,
 * documented in level.h, then moves both source tables by
 * (extra >> 3) - 1 entries, grows the run from $20 rows to $21, and
 * steps the destination back one. That shift is signed and routinely
 * negative: a zero extra gives -1 and walks both tables backward.
 *
 * THE ROW COUNTER IS A BYTE: $16FE4 clears D2b and $17028 compares it
 * against D3b, which moveq set to $20 and addq.b raised to $21.
 *
 * tests/phosphor/diff_16f6c.rhai pins the row set, the count and the
 * start. It cannot reach the decoded pixels, because $800E4 is inside
 * the Slapstic window and that reads open bus in the emulator; see
 * sis_tile_bits in the map.
 */
void sis_paint_rows(void)
{
    const struct sis_level_header *hdr;
    uint32_t tiles;
    uint32_t pens;
    uint32_t dest = SIS_PLAYFIELD_ADDR + 6u;
    uint8_t rows = 0x20u;
    uint8_t n;

    /* $16F80 and $16F90. */
    sis_bank_read((int32_t)(int16_t)sis_access_fixed_arg);
    sis_bank_write_at((int32_t)(int16_t)sis_access_idx_arg);

    /* $16F96: the header pointer is read after the calls, not before. */
    hdr = sis_lvlrec;
    tiles = rd_be32(hdr->tilesrc_ptr);
    pens = rd_be32(hdr->pensrc_ptr);

    /* $16FAC. */
    if (sis_level == 4u) {
        const int16_t adj =
            (int16_t)(((int16_t)rd_be16(hdr->extra) >> 3) - 1);

        tiles = (uint32_t)((int32_t)tiles + (int32_t)adj * 2);
        pens = (uint32_t)((int32_t)pens + (int32_t)adj);
        rows = (uint8_t)(rows + 1u);
        /* $16FD0: back one row, and then the wrap. */
        dest -= 0x80u;
        if ((int32_t)dest < (int32_t)SIS_PLAYFIELD_ADDR) {
            dest += SIS_PLAYFIELD_LEN;
        }
    }

    for (n = 0u; n != rows; ++n) {
        /* $16FEE then $16FF8: the pen byte zero-extends and the tile
         * word sign-extends. */
        const uint32_t pen = SIS_OFF(sis_tile_pens) + at_b(pens);
        const uint32_t bits = SIS_TILE_BITS_ADDR +
            (uint32_t)(int32_t)(int16_t)at_u16(tiles);

        pens += 1u;
        tiles += 2u;
        sis_decode_tile(dest, bits, pen);
        /* $1700E: forward one row, and then the wrap. */
        dest += 0x80u;
        if ((int32_t)dest >
            (int32_t)(SIS_PLAYFIELD_ADDR + SIS_PLAYFIELD_LEN - 1u)) {
            dest -= SIS_PLAYFIELD_LEN;
        }
    }

    /* $17036: the restore, off the index cell again. */
    sis_bank_read((int32_t)(int16_t)sis_access_idx_arg);
}
