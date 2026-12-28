/* The HUD records: $18A1E's projection and $189E2's walk over them.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "hud.h"

#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"

/* $18A1E, tagged for tools/audit.py (FUN_00018a1e).
 *
 * PROJECT ONE HUD RECORD. The same isometric projection four other
 * files already carry (sis_bird_project, sis_mini_project,
 * sis_enemy_project, sis_drive_project), with two differences that are
 * the whole of what is particular here.
 *
 * THE TRIPLE IS PLAIN WORDS. Every other record in the family keeps its
 * position as `union sis_fixed` and the projection reads `.w.whole`;
 * $18A3A, $18A3C and $18A48 read +$00, +$02 and +$04 as bare words, so
 * the HUD's triple is whole numbers and mobrec.h says so.
 *
 * THE STYLE BYTE IS AN EQUALITY AND NOT A SIGN TEST. $18A32 is
 * `cmpi.b #-1,(0xa,A0)` with a `beq`, so $80 and $7F both act and only
 * $FF returns. Reading it as "negative means idle" is the obvious wrong
 * port and diff_18a1e's P4 and P5 are a pair for exactly that.
 *
 * THE PUBLISHED CELLS ARE WRITTEN BEFORE THEY ARE READ, and that is not
 * an optimization to undo: $18A3A and $18A3C store into sis_pub_x and
 * sis_pub_y, and every read below comes back out of those cells rather
 * than from the record. Nothing in the routine reads the record's first
 * two words again. Keeping the two stores first is what lets a caller
 * downstream see the point this record published.
 *
 * THE CAST ON sis_camtotal IS DOCUMENTATION AND NOT ARITHMETIC. $18A4C
 * reads a WORD at $40097E, which is the low half of the long the cell
 * holds, so the cast says which half the ROM read; it changes no value,
 * because the row is truncated to a word at the end either way. Dropping
 * it compiles to a byte-identical hud.o, which is why no vector in
 * diff_18a1e can fail on it and none pretends to.
 *
 * 0.91x, 135 cycles against 147. */
void sis_hud_project(struct sis_hud_rec *rec)
{
    int16_t col;
    int16_t row;

    /* $18A32. */
    if (rec->style == 0xFFu) {
        return;
    }

    /* $18A3A-$18A3C. */
    sis_pub_x = rec->x;
    sis_pub_y = rec->y;

    /* $18A40-$18A64, the family's projection. */
    col = (int16_t)(sis_pub_y - sis_pub_x + 0x88);
    row = (int16_t)((int16_t)sis_camtotal + rec->z + 0x54);
    row = (int16_t)(row - (int16_t)(((int32_t)sis_pub_x
                                     + (int32_t)sis_pub_y) >> 1));

    /* $18A66-$18A7E: the column in the high half, the row in the low. */
    rec->screen.all = ((uint32_t)(uint16_t)col << 16)
                      | (uint32_t)(uint16_t)row;
}

/* $189E2, tagged for tools/audit.py (FUN_000189e2).
 *
 * WALK THE HUD RECORDS, on the first level only. One call site, in
 * sis_frame_drive, and the routine is a gate and a loop.
 *
 * THE GATE IS INVERTED FROM $1912C'S. $189E6 is `tst.w` on sis_level
 * with a `bne` straight to the exit, so the walk runs when the level
 * word is ZERO and on no other level; $1912C reads the same cell and
 * runs only when it holds 4. Both are in sis_frame_drive's eleven.
 *
 * THE COUNT IS sis_nslots AND THE COUNTER IS A BYTE. $18A0E sign
 * extends D2b before $18A10's `cmp.w`, and the branch back is `bne`
 * rather than `blt`, so a slot count above 127 would never terminate.
 * That is Atari's and it is left as it is: the cell holds 1 or 2.
 *
 * THE TEST COMES FIRST. $189F8 is a `bra` to the compare at $18A0C, so
 * a count of zero visits no record at all, which is why this is a while
 * and not the do-while sis_marble_walk takes beside it.
 *
 * 1.09x, 431 cycles against 393 at level word 0, where the gate is open
 * and both records are walked. */
void sis_hud_project_all(void)
{
    int8_t i = 0;

    /* $189E6. */
    if (sis_level != 0) {
        return;
    }

    while ((int16_t)i != (int16_t)sis_nslots) {
        sis_hud_project(&sis_hudrec[i]);
        i = (int8_t)(i + 1);
    }
}
