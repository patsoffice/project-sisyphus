/* Round setup: the pair that arms the player slots for a round.
 * See src/setup.h for what this module is and why it exists. */
#include "setup.h"

#include "level.h" /* struct sis_level_header, which sis_lvlrec derefs to */

#include "membus.h"
#include "memmap.h"
#include "olist.h"   /* sis_spawn */
#include "phys.h"    /* sis_windrose, sis_orient, sis_gate */
#include "records.h"
#include "respawn.h" /* sis_rbab2, sis_rground, sis_rscroll */
#include "sysctl.h"

void sis_setup(void)
{
    uint16_t s;

    for (s = 0; s != sis_nslots; s++) {
        struct sis_player_rec *rec = &sis_slots[s];

        if (rec->h.status != 3)
            rec->h.status = 0;
        if (rec->h.status != 0) {
            rec->def_cur[2] = 0xFF;
            rec->def_cur[3] = 0xFF;
            /* THE START CELL out of the level record, whose +$14 is
             * `start[2][2]`, X high byte then Y low byte per player.
             * $259E2 is `movea.l ($400474).l,A0`, which is the deref
             * the sis_lvlrec accessor does; the ROM then reads the
             * pair as one word and splits it, so the >> 8 and & $FF a
             * transcription needs ARE these two array elements.
             *
             * CELL CENTER, not corner: a cell is $80000 wide and the
             * $40000 is the half that centers the marble in it. */
            rec->h.pos_x.all =
                (uint32_t)((int32_t)sis_lvlrec->start[s][0] * 0x80000 + 0x40000);
            rec->h.pos_y.all =
                (uint32_t)((int32_t)sis_lvlrec->start[s][1] * 0x80000 + 0x40000);
            /* $25A3A AND $25A40, the display block's tile pair, which
             * `hi_addr` and `lo_addr` stood in for - two host addresses
             * a fixture chose ($604 and $606) where the ROM writes two
             * instruction literals. The order is the ROM's: tile_y
             * first. */
            sis_tile_y = 0xFFFF;
            sis_tile_x = 0xFFFF;
            sis_rbab2(&rec->h);
            rec->h.ground.all = (uint32_t)sis_rground(0);
            rec->score_acc = 0;
            rec->h.spawn_attr = 0;
            rec->h.unk_08.all = 0;
            rec->h.vel_y.all = 0;
            rec->h.vel_x.all = 0;
            rec->countdown = 0;
            rec->drag = 0;
            rec->h.mode = 0;
            rec->h.status = 1;
            rec->script_5A = 0;
            rec->support_state = 0;
            rec->cls = 0;
            rec->unk_CB = 0;
            rec->flag_d8 = 0;
            rec->effect_on = 0;
            rec->unk_D1 = 0;
            /* $25AA4 AND $25AA8, in the ROM's order. These two were
             * twelve unnamed bytes and a pair of wr_be32 calls until
             * the stores themselves showed they are long fields: see
             * the note on unk_22 in src/records.h. */
            rec->unk_26 = 0;
            rec->unk_22 = 0;
            sis_windrose(rec, sis_windrose_x, sis_windrose_y);
            sis_rscroll((struct sis_scroll_rec *)(void *)rec, 0);
            sis_orient(rec);
            sis_gate(&rec->h, s < 2, &sis_board_sight);
            sis_spawn(sis_olist, sis_dlist, 1, rec->h.index);
            /* THE LEVEL, zero based: the bonus word survives from
             * level 3 on. */
            if ((int16_t)sis_level < 2)
                rec->bonus_units = 0;
            rec->unk_6C = 9;
            rec->def_cur[0] = 0xFF;
            if (sis_level == 3) {
                rec->cls = rec->h.index == 0 ? 0x17 : 0x18;
                rec->unk_59 = 0xFF;
            }
        }
    }
}

/* Player-slot reset: two stride-0xE2 slots, then the tail
 * cells. The count word compares signed, matching the
 * 68010 CMP.W; the dead arm leaves +0x1A alone. Lands in
 * .text.atl: chunk B holds the rest of slots.o and is
 * nearly full, so sys1.ld deals this routine a slice of
 * the chunk G slack. */
/* NO ARGUMENTS AT ALL, WHICH IS WHAT THE ROM HAS. $10456 reads
 * nothing off its frame: $1045A loads $400018 as an immediate and
 * every one of the thirteen cells after it is a literal too. The
 * context was the largest left in the port and ALL of it was ours, so
 * dropping it leaves `void` in and out and rom3_10456 a bare jmp.
 *
 * NAMING THE CELLS IS WHAT MADE THIS POSSIBLE, and it was the work:
 * only $400018 and $40098C were in the map, so eight cells went in
 * first, each sized by the instruction that establishes its width and
 * described by the routines that xref it. Two pairs fell out of that
 * - $4003DC with $4003E0, and the three at $400654 - because they
 * abut their neighbors exactly. See tools/memmap.py.
 *
 * THE COUNT COMPARES SIGNED, matching $10472's CMP.W, and the dead
 * arm leaves +$1A alone. Lands in .text.atl: chunk B holds the rest
 * of slots.o and is nearly full, so sys1.ld deals this routine a
 * slice of the chunk G slack. */
SIS_PLACE(".text.atl")
void sis_slotreset(void)
{
    int16_t n = (int16_t)rd_be16(SIS_AT(SIS_NSLOTS_ADDR));
    unsigned int c;

    for (c = 0; c < 2; c++) {
        uint8_t *s = SIS_AT(SIS_SLOTS_ADDR + c * 0xE2u);

        wr_be32(s + 0xBC, 0);
        wr_be16(s + 0xD2, 0);
        s[0x19] = (uint8_t)c;
        if ((int16_t)c < n) {
            s[0x18] = 3;
            s[0x1A] = 6;
        } else {
            s[0x18] = 0;
        }
        /* +$A AND NOT +0, WHICH THIS PORT HAD WRONG. $104AA is
         * `move.b #-1,(0xa,A0,D0.l)` with A0 = $40098C and D0 = c*12,
         * so the bytes written are $400996 and $4009A2 - the
         * displacement is in the extension word $080A, which is easy
         * to read past. The port wrote $40098C and $400998 instead,
         * and NOTHING CAUGHT IT: diff_10456 drives the ROM entry and
         * has the right pair, while the host vectors staged and
         * asserted at the port's offset. A fixture written from the
         * port agrees with the port. */
        *SIS_AT(SIS_HUDREC_ADDR + 0xAu + c * 12u) = 0xFF;
    }
    *SIS_AT(SIS_RAM_3A4_ADDR) = 0xFF;
    *SIS_AT(SIS_RAM_3BA_ADDR) = 0;
    *SIS_AT(SIS_RAM_3DC_ADDR + 4u) = 0;
    wr_be32(SIS_AT(SIS_RAM_010_ADDR), 0);
    *SIS_AT(SIS_RAM_3E8_ADDR) = 1;
    *SIS_AT(SIS_RAM_398_ADDR) =
        (uint8_t)(*SIS_AT(SIS_RAM_3DC_ADDR) & 0x30u);
    *SIS_AT(SIS_RAM_654_ADDR) = 0;
    *SIS_AT(SIS_RAM_654_ADDR + 2u) = 0;
    *SIS_AT(SIS_RAM_654_ADDR + 4u) = 0;
}
