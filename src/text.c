/* Cartridge text path: class transition engine.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each table record is six bytes: two scroll bytes, a loop
 * limit byte, and two class bytes. The sign of the first
 * byte picks which scroll pair the record watches; the inner
 * loop walks from the watched value to the limit, and the
 * record fires when its range covers the new pair but not
 * the current one.
 */
#include "text.h"

#include "membus.h"
#include "memmap.h"
#include "records.h"

/* Thin wrappers over src/membus.h, matching the moves in t6g,
 * dchain, slots, respawn, script and bios: the byte assembly used
 * to opt this TU out of SIS_NATIVE_MEMBUS at every one of its 23
 * call sites.
 *
 * THEY ARE GONE, and their own note said why: "every call site passes
 * the image base with a context field or a record address as the
 * offset, so the audit sees the true address". An offset that is the
 * true address is an address, and membus.h's at_* set takes it
 * without a base. */

/* THE FOURTH ROUTINE TO BUILD THIS PACK, and the fourth to stop being
 * handed the cells. {$400690, $400692, $40097E} is the display pair and
 * the height word; sis_1778e, sis_textpos and sis_199d6 all reach them
 * absolutely, and this one's context held nothing else, so struct
 * sis_18972 is gone the way struct sis_199d6 went.
 *
 * TYPED ON THE ROW RECORD, whose `order` at +$C is what the pack lands
 * in - and whose low half at +$E the caller reads straight back to pick
 * a sound table. */
void sis_18972(struct sis_row_rec *rec)
{
    int16_t x = (int16_t)((uint16_t)(int16_t)(int8_t)rec->tile_x << 3);
    int16_t y = (int16_t)((uint16_t)(int16_t)(int8_t)rec->tile_y << 3);
    int16_t hi;
    int16_t lo;
    int32_t half;

    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x), (uint16_t)x);
    at_put16(SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y), (uint16_t)y);
    /* The ROM reads the two cells back rather than reusing the
     * registers, which comes to the same thing. */
    hi = (int16_t)((uint16_t)y - (uint16_t)x + 0x88u);
    /* Arithmetic, and on the 32-bit sum: a negative total has to
     * halve toward minus infinity the way ASR.L does. */
    half = ((int32_t)y + (int32_t)x) >> 1;
    lo = (int16_t)((uint16_t)at_u16(SIS_H97E_ADDR)
                   + (uint16_t)rec->height + 0x54u
                   - (uint16_t)(int16_t)half);
    /* The low word is masked before the high word is added, so a
     * negative one cannot borrow into it. */
    rec->order = ((uint32_t)(uint16_t)hi << 16) | (uint32_t)(uint16_t)lo;
}

/* NO ARGUMENTS AT ALL, which is what $189E2 itself takes: its prologue
 * is `movem.l {D3 D2}` and then straight to work. All three addresses
 * are instruction immediates - `tst.w (0x00400394).l` at $189E6 for the
 * gate, `move.l #0x40098c,D3` at $189F0 for the record base, and
 * `cmp.w (0x00400396).l,D0w` at $18A10 for the count - and all three
 * are map cells, so the context had nothing in it that was not already
 * named. rom3_189e2 is a bare jmp as a result.
 *
 * THE RECORDS ARE sis_hud_rec, indexed rather than stepped by a $0C
 * literal: $189FC adds 12 to D3 each pass, which is that record's own
 * sizeof. */
/* -O2 EARNS ITS PLACE HERE, measured both ways: 411 cycles at -Os
 * against the ROM's 385, and 245 with this - 1.06x to 0.63x. That fits
 * the pattern the other four record: -O2 pays on a LOOP and loses on
 * straight-line arithmetic, and this is a loop whose body is one call. */
__attribute__((optimize("O2")))
void sis_189e2(void)
{
    uint8_t i = 0;

    if (at_u16(SIS_LEVEL_ADDR) != 0u)
        return;
    while ((int16_t)(int8_t)i != (int16_t)at_u16(SIS_NSLOTS_ADDR)) {
        sis_textpos((struct sis_hud_rec *)SIS_AT(SIS_HUDREC_ADDR) + i);
        i = (uint8_t)(i + 1u);
    }
}

/* ONE ARGUMENT, WHICH IS THE ROM'S OWN, and no calls at all - this is
 * the cleanest leaf substituted so far. $18A22 takes the record at
 * (0x10,SP) behind three pushed registers and that is its whole frame;
 * $18A26 and $18A2C load $400692 and $400690 as immediates and $18A4C
 * reads $40097E absolutely. The context carried exactly those three
 * and nothing else, so dropping it leaves rom3_18a1e a bare jmp.
 *
 * THE TWO POSITION CELLS ARE WRITTEN AND THEN READ BACK, which is not
 * a redundancy to optimize away: the ROM stores the record's words to
 * $400690/$400692 and then reads those cells rather than the registers
 * it had them in, so a caller watching the pair sees them land. The
 * read-back is kept for that reason. */
void sis_textpos(struct sis_hud_rec *r)
{
    /* The two cells by name rather than through held pointers: the
     * wrappers these went through took a base and an offset of 0,
     * which is an address written the long way. */
    const uint32_t ga = SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x);
    const uint32_t gb = SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y);
    uint16_t a;
    uint16_t b;
    uint16_t hi;
    int32_t avg;
    uint16_t lo;

    if ((int8_t)r->live == -1)
        return;
    at_put16(ga, rd_be16(r->pos_x));
    at_put16(gb, rd_be16(r->pos_y));
    a = at_u16(ga);
    b = at_u16(gb);
    hi = (uint16_t)((uint16_t)(b - a) + 0x88u);
    avg = ((int32_t)(int16_t)a + (int32_t)(int16_t)b) >> 1;
    lo = (uint16_t)(rd_be16(r->height) + at_u16(SIS_H97E_ADDR) +
                    0x54u - (uint16_t)avg);
    wr_be32(r->order, ((uint32_t)hi << 16) | lo);
}

/* Attrition path: queue the respawn request, stage the award,
 * park the engine fields, and ring the class sound. */
static void text_attrish(uint32_t slot,
                         const struct sis_text *t, int state,
                         uint8_t saved)
{
    uint8_t id = at_b(slot + 0x19);
    uint32_t v = (uint32_t)id + (state > 0 ? 2u : 0u) + 4u;

    if (at_b(t->attr) == 0xFF && at_b(slot + 0x18) != 2) {
        *SIS_AT(t->attr) = id;
        sis_qpush(t->qcur, t->qcapv, (uint8_t)v);
        sis_award((struct sis_player_rec *)(void *)(SIS_AT(slot)),
                  (unsigned int)(uint8_t)(state * 2 + 3));
    }
    *SIS_AT(slot + 0x6D) = at_b(slot + 0x6E);
    *SIS_AT(slot + 0x6E) = 0xFF;
    sis_diesound();
    *SIS_AT(slot + 0x1A) = 6;
    if (state == 0 && (saved == 3 || saved == 4)) {
        at_put32(slot, 0);
        at_put32(slot + 4, 0);
    } else {
        at_put32(slot, (uint32_t)((int32_t)(int8_t)at_b(t->vel0 + (uint32_t)state) << 16));
        at_put32(slot + 4, (uint32_t)((int32_t)(int8_t)at_b(t->vel1 + (uint32_t)state) << 16));
    }
    *SIS_AT(slot + 0x57) = 0x1E;
    sis_sound(t->loop.dis, t->loop.latch,
              (uint8_t)at_u32(t->sndtab + (uint32_t)at_b(slot + 0x19) * 4u));
}

/* Class-4 record loop in state 3: record control for mode 4,
 * flavor script plants with a class sound for mode 2. */
static void text_loop4(const struct sis_text *t)
{
    /* THE $56 STRIDE IS THE DRIVE ARRAY, the same walk sis_scriptereq
     * spells, and naming it is what lets sis_script take the record. */
    struct sis_drive_rec *tab = SIS_AS(struct sis_drive_rec, t->rec);
    unsigned int i;

    for (i = 0; i < SIS_DRIVE_COUNT; i++) {
        struct sis_drive_rec *r = tab + i;

        if (r->h.status != 1)
            continue;
        if (r->h.mode == 4) {
            /* sis_recctl still takes the bare offset. */
            sis_recctl(SIS_OFF(r), 1, 0);
        } else if (r->h.mode == 2) {
            uint32_t cls;

            if (r->flavor == 0x0B)
                r->script_pc = t->scr0b2;
            else if (r->flavor == 0x0D)
                r->script_pc = t->scr0d2;
            else
                continue;
            cls = r->h.spawn_attr;
            sis_sound(t->loop.dis, t->loop.latch,
                      (uint8_t)at_u32(t->stab2 + (cls - 0x1E) * 4u));
            sis_script(r, &t->loop);
        }
    }
}

void sis_text(uint32_t slot,
              const struct sis_text *t)
{
    int state = (int)(int16_t)at_u16(t->state);
    int16_t a1 = (int16_t)at_u16(t->s696);
    int16_t a4 = (int16_t)at_u16(t->s698);
    int16_t c0 = (int16_t)at_u16(t->s69a);
    int16_t c1 = (int16_t)at_u16(t->s69c);
    uint8_t saved;
    uint32_t base;
    uint32_t a0;

    if (a1 == c0 && a4 == c1)
        return;
    saved = at_b(slot + 0x1B);
    base = at_u32(t->tab + (uint32_t)(uint16_t)(state * 4));
    a0 = base - 6u;
    for (;;) {
        int d5;
        int d6;
        int lim;
        int d3;
        int local;
        int hit;

        a0 += 6u;
        d5 = (int)(int8_t)at_b(a0);
        d6 = (int)(int8_t)at_b(a0 + 1);
        lim = (int)(int8_t)at_b(a0 + 2);
        d6 = d6 < 0 ? -d6 : d6;
        if (d5 < 0) {
            d3 = 1;
            local = -d5;
            hit = d6 == a4 || d6 == c1;
        } else {
            d3 = 0;
            local = d6;
            hit = d5 == a1 || d5 == c0;
        }
        if (hit) {
            int found_cur = 0;
            int found_new = 0;
            int a;

            for (a = local; a <= lim; a++) {
                int l6 = a;
                int l8 = a;

                if (d3)
                    l8 = d6;
                else
                    l6 = d5;
                if (l6 == a1 && l8 == a4)
                    found_cur = 1;
                if (l6 == c0 && l8 == c1)
                    found_new = 1;
            }
            if (found_new && !found_cur) {
                int take3 = d3 ? a4 <= d6 : a1 <= d5;
                uint8_t cls = take3 ? at_b(a0 + 3) : at_b(a0 + 4);

                *SIS_AT(slot + 0x1B) = cls;
                if (cls == 0xFF) {
                    text_attrish(slot, t, state, saved);
                } else if (cls == 4 && state == 3) {
                    text_loop4(t);
                }
                if (at_b(slot + 0x1B) == saved)
                    return;
                sis_scriptereq(
                    (const struct sis_player_rec *)(const void *)(SIS_AT(slot)),
                    &t->req);
                return;
            }
        }
        if (at_b(a0 + 3) == 0xFF && at_b(a0 + 4) == 0xFF)
            return;
    }
}
