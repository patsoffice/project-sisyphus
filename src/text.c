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
 * call sites. Names stay so the diff stays reviewable.
 *
 * The base-plus-offset forms: every call site passes the image base
 * with a context field or a record address as the offset, so the
 * audit sees the true address. */
static inline uint16_t text_u16(const uint8_t *mem, uint32_t off)
{
    return rd_w(mem, off);
}

static inline uint32_t text_u32(const uint8_t *mem, uint32_t off)
{
    return rd_l(mem, off);
}

static inline void text_put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    wr_w(mem, off, v);
}

static inline void text_put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    wr_l(mem, off, v);
}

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

    at_put16(SIS_DISPBLOCK_ADDR + 0x26u, (uint16_t)x);
    at_put16(SIS_DISPBLOCK_ADDR + 0x28u, (uint16_t)y);
    /* The ROM reads the two cells back rather than reusing the
     * registers, which comes to the same thing. */
    hi = (int16_t)((uint16_t)y - (uint16_t)x + 0x88u);
    /* Arithmetic, and on the 32-bit sum: a negative total has to
     * halve toward minus infinity the way ASR.L does. */
    half = ((int32_t)y + (int32_t)x) >> 1;
    lo = (int16_t)((uint16_t)at_u16(SIS_H97E_ADDR)
                   + (uint16_t)rd_be16(rec->height) + 0x54u
                   - (uint16_t)(int16_t)half);
    /* The low word is masked before the high word is added, so a
     * negative one cannot borrow into it. */
    wr_be32(rec->order,
            ((uint32_t)(uint16_t)hi << 16) | (uint32_t)(uint16_t)lo);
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
    uint8_t *ga = SIS_AT(SIS_DISPBLOCK_ADDR + 0x26u);
    uint8_t *gb = SIS_AT(SIS_DISPBLOCK_ADDR + 0x28u);
    uint16_t a;
    uint16_t b;
    uint16_t hi;
    int32_t avg;
    uint16_t lo;

    if ((int8_t)r->live == -1)
        return;
    text_put16(ga, 0, rd_be16(r->pos_x));
    text_put16(gb, 0, rd_be16(r->pos_y));
    a = text_u16(ga, 0);
    b = text_u16(gb, 0);
    hi = (uint16_t)((uint16_t)(b - a) + 0x88u);
    avg = ((int32_t)(int16_t)a + (int32_t)(int16_t)b) >> 1;
    lo = (uint16_t)(rd_be16(r->height) +
                    text_u16(SIS_AT(SIS_H97E_ADDR), 0) +
                    0x54u - (uint16_t)avg);
    wr_be32(r->order, ((uint32_t)hi << 16) | lo);
}

/* Attrition path: queue the respawn request, stage the award,
 * park the engine fields, and ring the class sound. */
static void text_attrish(uint8_t *mem, uint32_t slot,
                         const struct sis_text *t, int state,
                         uint8_t saved)
{
    uint8_t id = mem[slot + 0x19];
    uint32_t v = (uint32_t)id + (state > 0 ? 2u : 0u) + 4u;

    if (mem[t->attr] == 0xFF && mem[slot + 0x18] != 2) {
        mem[t->attr] = id;
        sis_qpush(t->qcur, t->qcapv, (uint8_t)v);
        sis_award((struct sis_player_rec *)(mem + slot),
                  (unsigned int)(uint8_t)(state * 2 + 3));
    }
    mem[slot + 0x6D] = mem[slot + 0x6E];
    mem[slot + 0x6E] = 0xFF;
    sis_diesound();
    mem[slot + 0x1A] = 6;
    if (state == 0 && (saved == 3 || saved == 4)) {
        text_put32(mem, slot, 0);
        text_put32(mem, slot + 4, 0);
    } else {
        text_put32(mem, slot,
                   (uint32_t)((int32_t)(int8_t)mem[t->vel0 +
                                                   (uint32_t)state] << 16));
        text_put32(mem, slot + 4,
                   (uint32_t)((int32_t)(int8_t)mem[t->vel1 +
                                                   (uint32_t)state] << 16));
    }
    mem[slot + 0x57] = 0x1E;
    sis_sound(t->loop.dis, t->loop.latch,
              (uint8_t)text_u32(mem, t->sndtab +
                                     (uint32_t)mem[slot + 0x19] * 4u));
}

/* Class-4 record loop in state 3: record control for mode 4,
 * flavor script plants with a class sound for mode 2. */
static void text_loop4(uint8_t *mem, const struct sis_text *t)
{
    unsigned int i;

    for (i = 0; i < 25; i++) {
        uint32_t r = t->rec + i * 0x56u;

        if (mem[r + 0x18] != 1)
            continue;
        if (mem[r + 0x1A] == 4) {
            sis_recctl(r, 1, 0);
        } else if (mem[r + 0x1A] == 2) {
            uint32_t cls;

            if (mem[r + 0x1F] == 0x0B)
                text_put32(mem, r + 0x36, t->scr0b2);
            else if (mem[r + 0x1F] == 0x0D)
                text_put32(mem, r + 0x36, t->scr0d2);
            else
                continue;
            cls = mem[r + 0x1B];
            sis_sound(t->loop.dis, t->loop.latch,
                      (uint8_t)text_u32(mem, t->stab2 +
                                             (cls - 0x1E) * 4u));
            sis_script(r, &t->loop);
        }
    }
}

void sis_text(uint8_t *mem, uint32_t slot,
              const struct sis_text *t)
{
    int state = (int)(int16_t)text_u16(mem, t->state);
    int16_t a1 = (int16_t)text_u16(mem, t->s696);
    int16_t a4 = (int16_t)text_u16(mem, t->s698);
    int16_t c0 = (int16_t)text_u16(mem, t->s69a);
    int16_t c1 = (int16_t)text_u16(mem, t->s69c);
    uint8_t saved;
    uint32_t base;
    uint32_t a0;

    if (a1 == c0 && a4 == c1)
        return;
    saved = mem[slot + 0x1B];
    base = text_u32(mem, t->tab + (uint32_t)(uint16_t)(state * 4));
    a0 = base - 6u;
    for (;;) {
        int d5;
        int d6;
        int lim;
        int d3;
        int local;
        int hit;

        a0 += 6u;
        d5 = (int)(int8_t)mem[a0];
        d6 = (int)(int8_t)mem[a0 + 1];
        lim = (int)(int8_t)mem[a0 + 2];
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
                uint8_t cls = take3 ? mem[a0 + 3] : mem[a0 + 4];

                mem[slot + 0x1B] = cls;
                if (cls == 0xFF) {
                    text_attrish(mem, slot, t, state, saved);
                } else if (cls == 4 && state == 3) {
                    text_loop4(mem, t);
                }
                if (mem[slot + 0x1B] == saved)
                    return;
                sis_scriptereq(
                    (const struct sis_player_rec *)(mem + slot),
                    &t->req);
                return;
            }
        }
        if (mem[a0 + 3] == 0xFF && mem[a0 + 4] == 0xFF)
            return;
    }
}
