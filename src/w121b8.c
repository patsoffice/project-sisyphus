/* Sisyphus $121B8 worker: the per-frame marble shell.
 *
 * Assembles the per-frame marble worker from its ported
 * pieces: the $29CCE dispatcher plus the
 * $1881C/$25E7C/$25DF6/$175C8/$1B9CC leaves. Scope is
 * the shell and its dispatch only; leaf behavior stays
 * covered by the leaf tests. Shares the t6g worker
 * accessors; lands in .text_c through the catch-all
 * until it is dealt a chunk of its own.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 */
#include "t6g.h"

#include "memmap.h"
#include "records.h"

/* THE SAME THREE DISPLAY-BLOCK FIELDS struct sis_t6g used to hand
 * over. $400684, $400688 and $40068C are the block's own save_x,
 * save_y and unk_0C at outer +$1A, +$1E and +$22; this file reached
 * them through `T6G_SAVE_X` and friends, which the board left zeroed.
 * See the note on struct sis_t6g in t6g.h. */
#define T6G_SAVE_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_x))
#define T6G_SAVE_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_y))
#define T6G_UNK_0C (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.unk_0C))

/* $121B8 primary test: the two player slots at the
 * respawn base. */
static int shell_primary(uint32_t slot, const struct sis_t6g *t)
{
    return slot == t->rsp.base0 || slot == t->rsp.base0 + 0xE2u;
}

/* $121B8 mode character: the slot +0x58 byte to a
 * $25E7C mode, or -1 to skip the fold. */
static int shell_mode(uint8_t c)
{
    if (c == 0x2Du || c == 0x2Eu || c == 0x3Bu)
        return 2;
    if (c == 0x38u || c == 0x39u || c == 0x3Au)
        return 4;
    if (c == 0x2Fu || c == 0x30u || c == 0x31u)
        return 3;
    if (c == 0x10u || c == 0x17u || c == 0x18u || c == 0x32u ||
        c == 0x33u || c == 0x34u || c == 0x35u || c == 0x36u ||
        c == 0x37u)
        return -1;
    return 0;
}

void sis_121b8(uint8_t *mem, uint32_t slot, const struct sis_121b8 *d)
{
    const struct sis_respawn *r = &d->t.rsp;
    /* The $400666/$400668 retarget flags, as pointers rather
     * than offsets. The shell clears them four times and folds
     * them three, and each of those ten accesses through an
     * offset in the struct is a load of the offset plus an
     * indexed byte op: eight bytes where a held pointer is
     * two. */
    uint8_t *f666 = SIS_AT(SIS_BOUNCE_X_ADDR);
    uint8_t *f668 = SIS_AT(SIS_BOUNCE_Y_ADDR);
    int primary;
    int32_t ground;
    int16_t svar;

    t6g_put32(mem, T6G_SAVE_X, t6g_u32(mem, slot + 0x0Cu));
    t6g_put32(mem, T6G_SAVE_Y, t6g_u32(mem, slot + 0x10u));
    t6g_put32(mem, T6G_UNK_0C, t6g_u32(mem, slot + 0x14u));
    t6g_put16(mem, d->g69a,
              (uint16_t)((int32_t)t6g_u32(mem, T6G_SAVE_X) >> 19));
    t6g_put16(mem, d->g69c,
              (uint16_t)((int32_t)t6g_u32(mem, T6G_SAVE_Y) >> 19));
    t6g_put16(mem, r->g696, 0xFFFFu);
    t6g_put16(mem, r->g698, 0xFFFFu);
    primary = shell_primary(slot, &d->t);
    sis_rbab2(mem, slot, r);
    ground = sis_rground(0, r);
    if (t6g_wrap32((uint32_t)ground - t6g_u32(mem, slot + 0x14u)) >
        0x100000) {
        if (primary) {
            sis_diesound();
            sis_sound(r->dis, r->latch, 0x46u);
            mem[slot + 0x57u] = 0x65u;
            sis_rspawn(mem, slot, 4, r);
        } else {
            /* 1, 1 FROM THE ROM, not from the old context. $12294 and
             * $126DE both push `pea $0001` twice before the jsr to
             * $15BD0, so both of this routine's kills clear AND grant.
             * The shell's `kil` had nobody wiring clear or grant, so on
             * the board they were zero and this kill did neither - the
             * host fixture set them to 1 and was right. */
            sis_killslot((struct sis_rec_head *)(mem + slot), 1, 1);
        }
        return;
    }
    t6g_put32(mem, slot + 0x0Cu,
              t6g_u32(mem, slot + 0x0Cu) + t6g_u32(mem, slot));
    t6g_put32(mem, slot + 0x10u,
              t6g_u32(mem, slot + 0x10u) + t6g_u32(mem, slot + 4u));
    t6g_put32(mem, slot + 0x14u,
              t6g_u32(mem, slot + 0x14u) + t6g_u32(mem, slot + 8u));
    sis_rbab2(mem, slot, r);
    sis_supflags();
    svar = t6g_wrap((int)t6g_s16(mem, r->g692) -
                    (int)t6g_s16(mem, r->g690) + 0x88);
    if ((svar < 4 && t6g_s32(mem, slot + 4u) < t6g_s32(mem, slot)) ||
        (svar > 0x11C && t6g_s32(mem, slot) < t6g_s32(mem, slot + 4u))) {
        uint32_t sum = t6g_u32(mem, slot) + t6g_u32(mem, slot + 4u);
        int32_t avg = (int32_t)sum >> 1;

        sis_swapvel((struct sis_rec_head *)(mem + slot));
        t6g_put32(mem, slot + 0x0Cu, t6g_u32(mem, T6G_SAVE_X));
        t6g_put32(mem, slot + 0x10u, t6g_u32(mem, T6G_SAVE_Y));
        t6g_put32(mem, slot + 0x0Cu,
                  t6g_u32(mem, slot + 0x0Cu) + (uint32_t)avg);
        t6g_put32(mem, slot + 0x10u,
                  t6g_u32(mem, slot + 0x10u) + (uint32_t)avg);
        sis_rbab2(mem, slot, r);
    }
    *f666 = 0;
    *f668 = 0;
    sis_bounce((struct sis_rec_head *)(mem + slot));
    /* sis_bounce sets these two through its own mem pointer,
     * which is why they are cleared first and read here;
     * cppcheck's value flow does not follow the aliasing and
     * calls the cleared value the only one. Same below. */
    // cppcheck-suppress knownConditionTrueFalse
    if (*f666 != 0 || *f668 != 0)
        sis_rbab2(mem, slot, r);
    *f666 = 0;
    *f668 = 0;
    sis_29cce(mem, slot, &d->w29);
    if (mem[slot + 0x58u] == 0x0Au || mem[slot + 0x1Au] == 4)
        return;
    // cppcheck-suppress knownConditionTrueFalse
    if (*f666 != 0 || *f668 != 0)
        sis_rbab2(mem, slot, r);
    *f666 = 0;
    *f668 = 0;
    if (sis_bc88((struct sis_marble_rec *)(mem + slot), mem,
                 &d->t.rsp) != 0)
        sis_rbab2(mem, slot, r);
    if (primary) {
        if (sis_caught(mem + slot, &d->cat) != 0)
            sis_rbab2(mem, slot, r);
        if (sis_175c8((struct sis_marble_rec *)(mem + slot), mem,
                      &d->t.rsp) != 0)
            sis_rbab2(mem, slot, r);
        if (sis_1881c((struct sis_marble_rec *)(mem + slot)) != 0)
            sis_rbab2(mem, slot, r);
        sis_snatch(mem + slot, &d->snt);
        sis_holes(mem + slot, &d->hol);
        if (mem[slot + 0x1Au] == 0x0Bu)
            return;
        sis_text(mem, slot, &d->txt);
    }
    {
        int32_t g2;
        int32_t dz;

        /* GROUND IS THE ARGUMENT NOW, as $16102 takes it. It was
         * the one context member this had to refill per call, and
         * the context itself is gone: sis_support names its four
         * cells directly, so there is nothing left to copy. */
        g2 = sis_rground(0, r);
        sis_support((struct sis_player_rec *)(mem + slot), g2);
        dz = sis_abs32(t6g_wrap32(t6g_u32(mem, slot + 0x14u) -
                                  t6g_u32(mem, T6G_UNK_0C)));
        if (dz > 0x80000 && mem[slot + 0x58u] == 0 &&
            t6g_s32(mem, slot + 8u) < 1) {
            mem[slot + 0x36u] = 2;
            t6g_put16(mem, slot + 0x2Eu, t6g_u16(mem, r->g696));
            t6g_put16(mem, slot + 0x30u, t6g_u16(mem, r->g698));
            t6g_put32(mem, slot + 8u, 0xFFFFA000u);
            sis_sound(r->dis, r->latch, 0x45u);
        }
        if (mem[slot + 0x36u] == 2) {
            if (t6g_wrap32((uint32_t)g2 -
                           t6g_u32(mem, slot + 0x14u)) < 0) {
                int32_t dd = t6g_wrap32(t6g_u32(mem, slot + 0x2Au) -
                                        t6g_u32(mem, slot + 0x14u));

                if (dd > 0x800000) {
                    if (primary) {
                        sis_diesound();
                        sis_sound(r->dis, r->latch, 0x46u);
                        mem[slot + 0x57u] = 0x64u;
                        sis_rspawn(mem, slot, 4, r);
                    } else {
                        /* 1, 1, as at the sibling call above: $126DE
                         * pushes `pea $0001` twice too. */
                        sis_killslot(
                            (struct sis_rec_head *)(mem + slot), 1, 1);
                    }
                    return;
                }
            } else {
                int32_t dd = sis_abs32(
                    t6g_wrap32(t6g_u32(mem, slot + 0x2Au) -
                               (uint32_t)g2));
                int16_t w;

                mem[slot + 0x36u] = 0;
                t6g_put32(mem, slot + 8u, 0);
                t6g_put32(mem, slot + 0x14u, (uint32_t)g2);
                w = (int16_t)(uint16_t)((uint32_t)dd >> 15u);
                sis_ranim(mem, slot, (int32_t)w, r);
                sis_sound(r->dis, r->latch, 0x46u);
                sis_sound(r->dis, r->latch, 0x5Du);
                if (t6g_u16(mem, SIS_LEVEL_ADDR) == 3 &&
                    mem[slot + 0x1Bu] == 4)
                    sis_sound(r->dis, r->latch, 0x10u);
                if (t6g_u16(mem, SIS_LEVEL_ADDR) == 0) {
                    int cls = (int)(int8_t)mem[slot + 0x1Bu];

                    if (cls == 1 || cls == 2 || cls == 3) {
                        int bvar = (int)(int8_t)(uint8_t)(mem[slot +
                                                             0x19u] +
                                                         1u);
                        int16_t s6 = -1;

                        if (((int)(int8_t)mem[d->ba3ba] & bvar) == 0) {
                            uint32_t rec;

                            mem[d->ba3ba] =
                                (uint8_t)((uint8_t)mem[d->ba3ba] |
                                          (uint8_t)bvar);
                            rec = d->hud98c +
                                  (uint32_t)((int32_t)(int8_t)mem[slot +
                                                                 0x19u] *
                                             12);
                            if (cls == 1)
                                s6 = t6g_wrap((int)t6g_s16(mem,
                                                          r->g692) -
                                              0x1E8);
                            else if (cls == 2)
                                s6 = t6g_wrap((int)t6g_s16(mem,
                                                          r->g692) -
                                              0x238);
                            else
                                s6 = t6g_wrap((int)t6g_s16(mem,
                                                          r->g690) -
                                              0x210);
                            t6g_put16(mem, rec, t6g_u16(mem, r->g690));
                            t6g_put16(mem, rec + 2u,
                                      t6g_u16(mem, r->g692));
                            t6g_put16(mem, rec + 4u,
                                      t6g_u16(mem, r->g694));
                            mem[rec + 10u] = 0;
                            if (cls == 3)
                                mem[rec + 10u] = 1;
                            sis_textpos((struct sis_hud_rec *)SIS_AT(rec));
                            sis_spawnrec(0x2A,
                                         (int)(int8_t)mem[slot + 0x19u],
                                         &d->spn);
                        }
                        if (s6 >= 0)
                            s6 = (int16_t)((uint16_t)s6 >> 2u);
                        s6 = t6g_wrap((int)s6 + 7);
                        if (s6 > 0x0D)
                            s6 = 0x0D;
                        if (s6 > 6)
                            sis_award((struct sis_player_rec *)(mem + slot),
                                      (unsigned int)s6);
                    }
                }
            }
        } else if (mem[slot + 0x36u] == 0) {
            t6g_put32(mem, slot + 0x14u, (uint32_t)g2);
        }
    }
    sis_rscroll(mem, slot, 0, r);
    if (primary && mem[slot + 0x1Au] != 1 && mem[slot + 0x1Au] != 5)
        sis_orient((struct sis_player_rec *)(mem + slot));
    {
        struct sis_sstate sst;

        sst.cur = d->sst.cur;
        sst.parity = d->sst.parity;
        sis_gate(mem + slot, primary, &sst, &d->sgt);
    }
    sis_tilt((struct sis_rec_head *)(mem + slot));
    if (mem[slot + 0x36u] == 0) {
        int mc = shell_mode(mem[slot + 0x58u]);

        if (mc >= 0)
            sis_25e7c((struct sis_rec_head *)(mem + slot), mc);
        if (primary && t6g_u16(mem, d->state390) != 1)
            sis_25df6((struct sis_rec_head *)(mem + slot));
    }
}
