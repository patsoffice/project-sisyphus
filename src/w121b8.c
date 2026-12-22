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
#include "collide.h"

#include "memmap.h"
#include "records.h"

/* THE SAME THREE DISPLAY-BLOCK FIELDS struct sis_rsp_fwd used to hand
 * over. $400684, $400688 and $40068C are the block's own save_x,
 * save_y and unk_0C at outer +$1A, +$1E and +$22; this file reached
 * them through `CL_SAVE_X` and friends, which the board left zeroed.
 * See the note on struct sis_rsp_fwd in t6g.h. */
#define CL_SAVE_X (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_x))
#define CL_SAVE_Y (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_y))
#define CL_UNK_0C (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.save_gnd))

/* $121B8 primary test: the two player slots at the
 * respawn base. */
static int shell_primary(uint32_t slot, const struct sis_rsp_fwd *t)
{
    return slot == t->rsp->base0 || slot == t->rsp->base0 + 0xE2u;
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

void sis_121b8(uint32_t slot, const struct sis_121b8 *d)
{
    const struct sis_respawn *r = d->t.rsp;
    /* THE RECORD, ONCE. Seventeen call sites in this routine cast
     * `mem + slot` to the shared prefix - sis_rbab2 nine times, then
     * sis_killslot twice, sis_swapvel, sis_bounce, sis_tilt,
     * sis_velfold and sis_slopepush - and spelling the cast at each of
     * them said nothing the first one did not. The kind-specific
     * calls below keep their own casts because they want a kind:
     * sis_pairswap and sis_acidhit a marble record, sis_support a
     * player. */
    struct sis_rec_head *hd = (struct sis_rec_head *)(void *)(SIS_AT(slot));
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

    at_put32(CL_SAVE_X, at_u32(slot + 0x0Cu));
    at_put32(CL_SAVE_Y, at_u32(slot + 0x10u));
    at_put32(CL_UNK_0C, at_u32(slot + 0x14u));
    at_put16(d->g69a, (uint16_t)((int32_t)at_u32(CL_SAVE_X) >> 19));
    at_put16(d->g69c, (uint16_t)((int32_t)at_u32(CL_SAVE_Y) >> 19));
    at_put16(r->g696, 0xFFFFu);
    at_put16(r->g698, 0xFFFFu);
    primary = shell_primary(slot, &d->t);
    sis_rbab2(hd);
    ground = sis_rground(0);
    if (cl_wrap32((uint32_t)ground - at_u32(slot + 0x14u)) >
        0x100000) {
        if (primary) {
            sis_diesound();
            sis_sound(r->dis, r->latch, 0x46u);
            *SIS_AT(slot + 0x57u) = 0x65u;
            sis_rspawn((struct sis_player_rec *)(void *)(SIS_AT(slot)), 4, r);
        } else {
            /* 1, 1 FROM THE ROM, not from the old context. $12294 and
             * $126DE both push `pea $0001` twice before the jsr to
             * $15BD0, so both of this routine's kills clear AND grant.
             * The shell's `kil` had nobody wiring clear or grant, so on
             * the board they were zero and this kill did neither - the
             * host fixture set them to 1 and was right. */
            sis_killslot(hd, 1, 1);
        }
        return;
    }
    at_put32(slot + 0x0Cu, at_u32(slot + 0x0Cu) + at_u32(slot));
    at_put32(slot + 0x10u, at_u32(slot + 0x10u) + at_u32(slot + 4u));
    at_put32(slot + 0x14u, at_u32(slot + 0x14u) + at_u32(slot + 8u));
    sis_rbab2(hd);
    sis_supflags();
    svar = cl_wrap((int)at_s16(r->g692) -
                    (int)at_s16(r->g690) + 0x88);
    if ((svar < 4 && (int32_t)at_u32(slot + 4u) < (int32_t)at_u32(slot)) ||
        (svar > 0x11C && (int32_t)at_u32(slot) < (int32_t)at_u32(slot + 4u))) {
        uint32_t sum = at_u32(slot) + at_u32(slot + 4u);
        int32_t avg = (int32_t)sum >> 1;

        sis_swapvel(hd);
        at_put32(slot + 0x0Cu, at_u32(CL_SAVE_X));
        at_put32(slot + 0x10u, at_u32(CL_SAVE_Y));
        at_put32(slot + 0x0Cu, at_u32(slot + 0x0Cu) + (uint32_t)avg);
        at_put32(slot + 0x10u, at_u32(slot + 0x10u) + (uint32_t)avg);
        sis_rbab2(hd);
    }
    *f666 = 0;
    *f668 = 0;
    sis_bounce(hd);
    /* sis_bounce sets these two through its own mem pointer,
     * which is why they are cleared first and read here;
     * cppcheck's value flow does not follow the aliasing and
     * calls the cleared value the only one. Same below. */
    // cppcheck-suppress knownConditionTrueFalse
    if (*f666 != 0 || *f668 != 0)
        sis_rbab2(hd);
    *f666 = 0;
    *f668 = 0;
    /* $121B8 still carries a bare slot of its own; the cast is the seam
     * until it takes the record too. */
    sis_proxwalk((struct sis_marble_rec *)(void *)(SIS_AT(slot)), &d->w29);
    if (at_b(slot + 0x58u) == 0x0Au || at_b(slot + 0x1Au) == 4)
        return;
    // cppcheck-suppress knownConditionTrueFalse
    if (*f666 != 0 || *f668 != 0)
        sis_rbab2(hd);
    *f666 = 0;
    *f668 = 0;
    if (sis_pairswap((struct sis_marble_rec *)(void *)(SIS_AT(slot)),
                 d->t.rsp) != 0)
        sis_rbab2(hd);
    if (primary) {
        if (sis_caught((struct sis_player_rec *)(void *)(SIS_AT(slot))) != 0)
            sis_rbab2(hd);
        if (sis_acidhit((struct sis_marble_rec *)(void *)(SIS_AT(slot)),
                      d->t.rsp) != 0)
            sis_rbab2(hd);
        if (sis_gatehit((struct sis_marble_rec *)(void *)(SIS_AT(slot))) != 0)
            sis_rbab2(hd);
        sis_snatch((struct sis_player_rec *)(void *)(SIS_AT(slot)));
        sis_holes((struct sis_player_rec *)(void *)(SIS_AT(slot)));
        if (at_b(slot + 0x1Au) == 0x0Bu)
            return;
        sis_text(slot, &d->txt);
    }
    {
        int32_t g2;
        int32_t dz;

        /* GROUND IS THE ARGUMENT NOW, as $16102 takes it. It was
         * the one context member this had to refill per call, and
         * the context itself is gone: sis_support names its four
         * cells directly, so there is nothing left to copy. */
        g2 = sis_rground(0);
        sis_support((struct sis_player_rec *)(void *)(SIS_AT(slot)), g2);
        dz = sis_abs32(cl_wrap32(at_u32(slot + 0x14u) -
                                  at_u32(CL_UNK_0C)));
        if (dz > 0x80000 && at_b(slot + 0x58u) == 0 &&
            (int32_t)at_u32(slot + 8u) < 1) {
            *SIS_AT(slot + 0x36u) = 2;
            at_put16(slot + 0x2Eu, at_u16(r->g696));
            at_put16(slot + 0x30u, at_u16(r->g698));
            at_put32(slot + 8u, 0xFFFFA000u);
            sis_sound(r->dis, r->latch, 0x45u);
        }
        if (at_b(slot + 0x36u) == 2) {
            if (cl_wrap32((uint32_t)g2 -
                           at_u32(slot + 0x14u)) < 0) {
                int32_t dd = cl_wrap32(at_u32(slot + 0x2Au) -
                                        at_u32(slot + 0x14u));

                if (dd > 0x800000) {
                    if (primary) {
                        sis_diesound();
                        sis_sound(r->dis, r->latch, 0x46u);
                        *SIS_AT(slot + 0x57u) = 0x64u;
                        sis_rspawn((struct sis_player_rec *)(void *)(SIS_AT(slot)), 4, r);
                    } else {
                        /* 1, 1, as at the sibling call above: $126DE
                         * pushes `pea $0001` twice too. */
                        sis_killslot(hd, 1, 1);
                    }
                    return;
                }
            } else {
                int32_t dd = sis_abs32(
                    cl_wrap32(at_u32(slot + 0x2Au) -
                               (uint32_t)g2));
                int16_t w;

                *SIS_AT(slot + 0x36u) = 0;
                at_put32(slot + 8u, 0);
                at_put32(slot + 0x14u, (uint32_t)g2);
                w = (int16_t)(uint16_t)((uint32_t)dd >> 15u);
                sis_ranim((struct sis_player_rec *)(void *)(SIS_AT(slot)),
                          (int32_t)w, r);
                sis_sound(r->dis, r->latch, 0x46u);
                sis_sound(r->dis, r->latch, 0x5Du);
                if (at_u16(SIS_LEVEL_ADDR) == 3 &&
                    at_b(slot + 0x1Bu) == 4)
                    sis_sound(r->dis, r->latch, 0x10u);
                if (at_u16(SIS_LEVEL_ADDR) == 0) {
                    int cls = (int)(int8_t)at_b(slot + 0x1Bu);

                    if (cls == 1 || cls == 2 || cls == 3) {
                        int bvar = (int)(int8_t)(uint8_t)(at_b(slot +
                                                             0x19u) +
                                                         1u);
                        int16_t s6 = -1;

                        if (((int)(int8_t)at_b(d->ba3ba) & bvar) == 0) {
                            uint32_t rec;

                            *SIS_AT(d->ba3ba) =
                                (uint8_t)((uint8_t)at_b(d->ba3ba) |
                                          (uint8_t)bvar);
                            rec = d->hud98c +
                                  (uint32_t)((int32_t)(int8_t)at_b(slot +
                                                                 0x19u) *
                                             12);
                            if (cls == 1)
                                s6 = cl_wrap((int)at_s16(r->g692) -
                                              0x1E8);
                            else if (cls == 2)
                                s6 = cl_wrap((int)at_s16(r->g692) -
                                              0x238);
                            else
                                s6 = cl_wrap((int)at_s16(r->g690) -
                                              0x210);
                            at_put16(rec, at_u16(r->g690));
                            at_put16(rec + 2u, at_u16(r->g692));
                            at_put16(rec + 4u, at_u16(r->g694));
                            *SIS_AT(rec + 10u) = 0;
                            if (cls == 3)
                                *SIS_AT(rec + 10u) = 1;
                            sis_textpos((struct sis_hud_rec *)SIS_AT(rec));
                            sis_spawnrec(0x2A,
                                         (int)(int8_t)at_b(slot + 0x19u));
                        }
                        if (s6 >= 0)
                            s6 = (int16_t)((uint16_t)s6 >> 2u);
                        s6 = cl_wrap((int)s6 + 7);
                        if (s6 > 0x0D)
                            s6 = 0x0D;
                        if (s6 > 6)
                            sis_award((struct sis_player_rec *)(void *)(SIS_AT(slot)),
                                      (unsigned int)s6);
                    }
                }
            }
        } else if (at_b(slot + 0x36u) == 0) {
            at_put32(slot + 0x14u, (uint32_t)g2);
        }
    }
    sis_rscroll((struct sis_scroll_rec *)hd, 0);
    if (primary && at_b(slot + 0x1Au) != 1 && at_b(slot + 0x1Au) != 5)
        sis_orient((struct sis_player_rec *)(void *)(SIS_AT(slot)));
    /* A DEAD COPY STOOD HERE. It copied `d->sst` into a local, handed
     * the local to sis_gate, and threw the result away - so the
     * shell's own copy was updated by nothing and read by nothing.
     * struct sis_sstate is gone and sis_gate keeps the state in the
     * two RAM cells the ROM uses. */
    sis_gate((struct sis_rec_head *)(void *)(SIS_AT(slot)), primary, &d->sgt);
    sis_tilt(hd);
    if (at_b(slot + 0x36u) == 0) {
        int mc = shell_mode(at_b(slot + 0x58u));

        if (mc >= 0)
            sis_velfold(hd, mc);
        if (primary && at_u16(d->state390) != 1)
            sis_slopepush(hd);
    }
}
