/* Sisyphus $29CCE worker: the marble proximity worker
 * and its $1BC88 slot swap, $1CD00 plane projection,
 * $2648C publish, and $13A98 bounded RNG leaves.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 */
#include "t6g.h"

#include "slots.h"

static uint16_t t6g_u16(const uint8_t *mem, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) |
                      mem[off + 1]);
}

static int16_t t6g_s16(const uint8_t *mem, uint32_t off)
{
    return (int16_t)t6g_u16(mem, off);
}

static uint32_t t6g_u32(const uint8_t *mem, uint32_t off)
{
    return ((uint32_t)mem[off] << 24) |
           ((uint32_t)mem[off + 1] << 16) |
           ((uint32_t)mem[off + 2] << 8) | mem[off + 3];
}

static int32_t t6g_s32(const uint8_t *mem, uint32_t off)
{
    return (int32_t)t6g_u32(mem, off);
}

static void t6g_put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1] = (uint8_t)v;
}

static void t6g_put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1] = (uint8_t)(v >> 16);
    mem[off + 2] = (uint8_t)(v >> 8);
    mem[off + 3] = (uint8_t)v;
}

/* Wrap a computed value to a signed word, as add.w/sub.w do. */
static int16_t t6g_wrap(int v)
{
    return (int16_t)(uint16_t)v;
}

/* Wrap a computed value to a signed long. */
static int32_t t6g_wrap32(int64_t v)
{
    return (int32_t)(uint32_t)v;
}

void sis_2648c(uint8_t *mem, uint32_t slot, uint32_t g684,
               uint32_t g688, uint32_t g68c)
{
    t6g_put32(mem, slot + 0x0Cu, g684);
    t6g_put32(mem, slot + 0x10u, g688);
    t6g_put32(mem, slot + 0x14u, g68c);
}

uint16_t sis_randb(uint16_t *state, uint16_t n)
{
    uint32_t mask = 0xFFFF0000u;
    uint16_t work = n;
    uint16_t mixed;
    uint16_t shifted;

    for (;;) {
        mixed = (uint16_t)(((uint16_t)(*state & 0xFFu) ^
                            (uint16_t)((*state >> 8) & 0xFFu)) &
                           0xFFu);
        if (mixed == 0)
            mixed = 0x40u;
        *state = (uint16_t)(((uint16_t)(*state << 1)) |
                            (uint16_t)((mixed >> 6) & 1u));
        mask = (mask << 1) | (mask >> 31);
        shifted = (uint16_t)(work >> 1);
        work = shifted;
        if (shifted == 0)
            break;
    }

    if (n == 0)
        return *state;

    {
        uint16_t r =
            (uint16_t)((uint16_t)(mask & 0xFFFFu) & *state);

        while ((int16_t)r >= (int16_t)n)
            r = (uint16_t)(r - n);
        return r;
    }
}

/* Proximity metric shared with the $17CB8 scan: max +
 * 3 * (min >> 3) on the word-wrapped (|d| << 4) values. */
static uint16_t t6g_metric(uint16_t ax, uint16_t ay)
{
    uint16_t x = (uint16_t)(ax << 4);
    uint16_t y = (uint16_t)(ay << 4);

    if (x <= y)
        return (uint16_t)(y + 3u * (uint16_t)(x >> 3));
    return (uint16_t)(x + 3u * (uint16_t)(y >> 3));
}

/* Velocity step through the $24AD6 byte table. Both
 * halves compare the slot +0x0C/+0x10 against the
 * candidate: above means the negated table impulse,
 * otherwise the slot keeps its own published velocity. */
static int32_t t6g_step(const uint8_t *mem, uint32_t base,
                        uint32_t slot, uint32_t cand,
                        uint32_t coff, uint32_t ad6t, int differ)
{
    uint16_t w = (uint16_t)t6g_u16(mem, base);
    int32_t mag;

    w = (uint16_t)(w >= 0x8000u ? 0x10000u - w : w);
    mag = (int32_t)(int8_t)mem[ad6t + w] << 12;
    if (differ)
        mag *= 4;
    if (t6g_s32(mem, slot + coff) > t6g_s32(mem, cand + coff))
        return -mag;
    return t6g_s32(mem, slot + coff);
}

int sis_bc88(uint8_t *mem, uint32_t slot, const struct sis_t6g *t)
{
    const struct sis_respawn *r = &t->rsp;
    uint16_t cnt = t6g_u16(mem, t->cnt394);
    unsigned int n = (cnt == 1 || cnt == 3 || cnt == 5) ? 4u : 2u;
    int16_t g690 = t6g_s16(mem, r->g690);
    int16_t g692 = t6g_s16(mem, r->g692);
    int16_t g694 = t6g_s16(mem, r->g694);
    int found = 0;
    unsigned int i;

    for (i = 0; i < n; i++) {
        uint32_t cand = t6g_u32(mem, t->ac6t + i * 4u);
        int16_t dx;
        int16_t dy;
        int16_t dz;
        int d3;
        int d2;
        int32_t d0;
        int32_t d1;

        if (cand == slot)
            continue;
        if (mem[cand + 0x18u] != 1)
            continue;
        dx = t6g_wrap((int)g690 - (int)t6g_s16(mem, cand + 0x0Cu));
        dy = t6g_wrap((int)g692 - (int)t6g_s16(mem, cand + 0x10u));
        dz = t6g_wrap((int)g694 - (int)t6g_s16(mem, cand + 0x14u));
        if (dx < -7 || dx > 7)
            continue;
        if (dy < -7 || dy > 7)
            continue;
        if (dz < -14 || dz > 14)
            continue;
        if (mem[cand + 0x1Au] == 4 || mem[cand + 0x1Au] == 2 ||
            mem[cand + 0x1Au] == 0xBu)
            continue;
        if (mem[slot + 0x58u] == 0xAu)
            continue;
        if (t6g_metric((uint16_t)(dx < 0 ? -dx : dx),
                       (uint16_t)(dy < 0 ? -dy : dy)) >= 0x70u)
            continue;
        found = 1;
        d3 = (slot == r->base0 || slot == r->base0 + 0xE2u);
        d2 = (cand == r->base0 || cand == r->base0 + 0xE2u);
        t6g_put32(mem, slot + 0x0Cu,
                  t6g_u32(mem, t->g684));
        t6g_put32(mem, slot + 0x10u,
                  t6g_u32(mem, t->g688));
        t6g_put32(mem, slot + 0x14u,
                  t6g_u32(mem, t->g68C));
        {
            uint32_t s0 = t6g_u32(mem, slot);
            uint32_t s4 = t6g_u32(mem, slot + 4u);

            t6g_put32(mem, slot, t6g_u32(mem, cand));
            t6g_put32(mem, slot + 4u, t6g_u32(mem, cand + 4u));
            t6g_put32(mem, cand, s0);
            t6g_put32(mem, cand + 4u, s4);
        }
        d0 = t6g_step(mem, slot, slot, cand, 0x0Cu,
                      t->ad6t, d3 != d2);
        t6g_put32(mem, slot,
                  (uint32_t)t6g_wrap32((int64_t)t6g_u32(mem, slot) -
                                       (int64_t)d0));
        d1 = t6g_step(mem, slot + 4u, slot, cand, 0x10u,
                      t->ad6t, d3 != d2);
        t6g_put32(mem, slot + 4u,
                  (uint32_t)t6g_wrap32((int64_t)t6g_u32(mem,
                                                        slot + 4u) -
                                       (int64_t)d1));
        d0 = t6g_step(mem, cand, slot, cand, 0x0Cu,
                      t->ad6t, d3 != d2);
        t6g_put32(mem, cand,
                  (uint32_t)t6g_wrap32((int64_t)t6g_u32(mem,
                                                        cand) +
                                       (int64_t)d0));
        d1 = t6g_step(mem, cand + 4u, slot, cand, 0x10u,
                      t->ad6t, d3 != d2);
        t6g_put32(mem, cand + 4u,
                  (uint32_t)t6g_wrap32((int64_t)t6g_u32(mem,
                                                        cand + 4u) +
                                       (int64_t)d1));
        if (!d3) {
            if (t6g_s16(mem, slot + 0x6Cu) == -1)
                t6g_put16(mem, slot + 0x6Cu, 0x96u);
            mem[slot + 0x1Au] = 0x24u;
            mem[slot + 0x56u] =
                (uint8_t)(mem[slot + 0x56u] + 0x14u);
            sis_retarget(mem + slot, mem);
        }
        if (!d2) {
            if (t6g_s16(mem, cand + 0x6Cu) == -1)
                t6g_put16(mem, cand + 0x6Cu, 0x96u);
            mem[cand + 0x1Au] = 0x24u;
            mem[cand + 0x56u] =
                (uint8_t)(mem[cand + 0x56u] + 0x14u);
            sis_retarget(mem + cand, mem);
        }
        if (!d3 || !d2)
            sis_sound(mem, r->dis, r->latch, 0x32u);
        else
            sis_sound(mem, r->dis, r->latch, 0x37u);
        if (t6g_wrap((int)t6g_s16(mem, r->g694) -
                     (int)t6g_s16(mem, cand + 0x14u)) < 0)
            continue;
        if (!mem[slot + 0x36u])
            continue;
        if (!d2) {
            struct sis_kill k = r->kill;

            k.clear = 0;
            k.grant = 1;
            sis_killslot(mem + cand, mem, &k);
            mem[cand + 0x18u] = 2;
            sis_rspawn(mem, cand, 2, r);
        } else {
            sis_diesound(mem, r->dis, r->latch, t->cnt394);
            sis_rspawn(mem, cand, 2, r);
        }
    }
    return found;
}

/* $1CD00 bound window: lo <= v <= hi, signed bytes. */
static int t6g_win(int v, int lo, int hi)
{
    return lo <= v && v <= hi;
}

int sis_cd00(uint8_t *mem, uint32_t slot, uint32_t rec, uint32_t flag,
             const struct sis_t6g *t)
{
    const struct sis_respawn *r = &t->rsp;
    int16_t s11 = t6g_wrap((int)t6g_s16(mem, rec + 0x0Cu) + 8);
    int16_t s12 = t6g_wrap((int)t6g_s16(mem, rec + 0x10u) + 8);
    int16_t x1 = t6g_wrap((int)s11 - (int)t6g_s16(mem, r->g690));
    int16_t y1 = t6g_wrap((int)s12 - (int)t6g_s16(mem, r->g692));
    int16_t z1 =
        t6g_wrap((int)t6g_s16(mem, rec + 0x14u) - (int)t6g_s16(mem,
                                                              r->g694));
    int16_t x2 = t6g_wrap((int)s11 - (int)t6g_s16(mem, t->g684));
    int16_t y2 = t6g_wrap((int)s12 - (int)t6g_s16(mem, t->g688));
    int16_t z2 = t6g_wrap((int)t6g_s16(mem, rec + 0x14u) -
                          (int)t6g_s16(mem, t->g68C));
    uint32_t a0;

    if ((flag & 0xFFu) == 0xFFu)
        return 0;
    a0 = t6g_u32(mem, t->c5et + (flag & 0xFFu) * 4u);
    for (;;) {
        int16_t word = (int16_t)t6g_u16(mem, a0);
        int e6 = 0;
        int in1;
        int in2;

        if (word > 0x800) {
            word = t6g_wrap(word - 0x1000);
            e6 = 1;
        }
        in1 = t6g_win(x1, (int8_t)mem[a0 + 6u],
                      (int8_t)mem[a0 + 7u]) &&
              t6g_win(y1, (int8_t)mem[a0 + 8u],
                      (int8_t)mem[a0 + 9u]) &&
              t6g_win(z1, (int8_t)mem[a0 + 0xAu],
                      (int8_t)mem[a0 + 0xBu]);
        in2 = t6g_win(x2, (int8_t)mem[a0 + 6u],
                      (int8_t)mem[a0 + 7u]) &&
              t6g_win(y2, (int8_t)mem[a0 + 8u],
                      (int8_t)mem[a0 + 9u]) &&
              t6g_win(z2, (int8_t)mem[a0 + 0xAu],
                      (int8_t)mem[a0 + 0xBu]);
        if (in1 || in2) {
            /* Every factor is a 16-bit muls.w operand;
             * the sum wraps the low 32 bits like add.l. */
            int32_t d5 = t6g_wrap32(
                (int64_t)t6g_s16(mem, a0 + 4u) *
                    t6g_wrap(z1 - (int)(int8_t)mem[a0 + 0x0Eu]) +
                (int64_t)t6g_s16(mem, a0 + 2u) *
                    t6g_wrap(y1 - (int)(int8_t)mem[a0 + 0x0Du]) +
                (int64_t)word *
                    t6g_wrap(x1 - (int)(int8_t)mem[a0 + 0x0Cu]));
            int32_t d6 = t6g_wrap32(
                (int64_t)t6g_s16(mem, a0 + 4u) *
                    t6g_wrap(z2 - (int)(int8_t)mem[a0 + 0x0Eu]) +
                (int64_t)t6g_s16(mem, a0 + 2u) *
                    t6g_wrap(y2 - (int)(int8_t)mem[a0 + 0x0Du]) +
                (int64_t)word *
                    t6g_wrap(x2 - (int)(int8_t)mem[a0 + 0x0Cu]));
            int32_t a5 = d5 < 0 ? t6g_wrap32(0 - (int64_t)d5) : d5;
            int32_t a6 = d6 < 0 ? t6g_wrap32(0 - (int64_t)d6) : d6;

            if (a5 < 0x400 || a6 < 0x400 ||
                (((uint32_t)d5 ^ (uint32_t)d6) & 0x80000000u) != 0u) {
                if (a6 >= 0x400) {
                    /* muls.w reads the low word of the
                     * shifted long. */
                    int32_t v0 = (int32_t)(int16_t)(uint16_t)(uint32_t)
                        (t6g_s32(mem, slot) >> 7);
                    int32_t v1 = (int32_t)(int16_t)(uint16_t)(uint32_t)
                        (t6g_s32(mem, slot + 4u) >> 7);
                    int32_t v2 = (int32_t)(int16_t)(uint16_t)(uint32_t)
                        (t6g_s32(mem, slot + 8u) >> 7);
                    int32_t s = t6g_wrap32((int64_t)v0 * word +
                                           (int64_t)v1 * t6g_s16(mem,
                                                                 a0 + 2u) +
                                           (int64_t)v2 * t6g_s16(mem,
                                                                 a0 + 4u));
                    int32_t d0;

                    s = (int32_t)(int16_t)(uint16_t)(uint32_t)(s >> 8);
                    t6g_put32(mem, slot + 0x0Cu,
                              t6g_u32(mem, t->g684));
                    t6g_put32(mem, slot + 0x10u,
                              t6g_u32(mem, t->g688));
                    t6g_put32(mem, slot + 0x14u,
                              t6g_u32(mem, t->g68C));
                    d0 = t6g_wrap32((int64_t)word * s);
                    t6g_put32(mem, slot,
                              (uint32_t)t6g_wrap32((int64_t)t6g_s32(mem,
                                                                   slot) -
                                                   (int64_t)d0));
                    d0 = t6g_wrap32((int64_t)t6g_s16(mem,
                                                    a0 + 2u) * s);
                    t6g_put32(mem, slot + 4u,
                              (uint32_t)t6g_wrap32((int64_t)t6g_s32(mem,
                                                                   slot +
                                                                   4u) -
                                                   (int64_t)d0));
                    d0 = t6g_wrap32((int64_t)t6g_s16(mem,
                                                    a0 + 4u) * s);
                    t6g_put32(mem, slot + 8u,
                              (uint32_t)t6g_wrap32((int64_t)t6g_s32(mem,
                                                                   slot +
                                                                   8u) -
                                                   (int64_t)d0));
                } else if (mem[slot + 0x36u] != 2) {
                    t6g_put32(mem, slot,
                              0u - t6g_u32(mem, slot));
                    t6g_put32(mem, slot + 4u,
                              0u - t6g_u32(mem, slot + 4u));
                    t6g_put32(mem, slot + 8u,
                              0u - t6g_u32(mem, slot + 8u));
                    t6g_put32(mem, slot + 0x0Cu,
                              t6g_u32(mem, t->g684));
                    t6g_put32(mem, slot + 0x10u,
                              t6g_u32(mem, t->g688));
                    t6g_put32(mem, slot + 0x14u,
                              t6g_u32(mem, t->g68C));
                    return 0;
                } else {
                    int32_t dd = sis_abs32(t6g_wrap32((int64_t)t6g_s32(mem,
                                                                      slot +
                                                                      0x14u) -
                                                     (int64_t)t6g_s32(mem,
                                                                      slot +
                                                                      0x2Au)));

                    if (dd <= 0x100000) {
                        t6g_put32(mem, slot,
                                  0u - t6g_u32(mem, slot));
                        t6g_put32(mem, slot + 4u,
                                  0u - t6g_u32(mem, slot + 4u));
                        t6g_put32(mem, slot + 8u,
                                  0u - t6g_u32(mem, slot + 8u));
                        t6g_put32(mem, slot + 0x0Cu,
                                  t6g_u32(mem, t->g684));
                        t6g_put32(mem, slot + 0x10u,
                                  t6g_u32(mem, t->g688));
                        t6g_put32(mem, slot + 0x14u,
                                  t6g_u32(mem, t->g68C));
                        return 0;
                    }
                    sis_diesound(mem, r->dis, r->latch,
                                 t->cnt394);
                    sis_sound(mem, r->dis, r->latch, 0x46u);
                    if (slot == r->base0 ||
                        slot == r->base0 + 0xE2u) {
                        mem[slot + 0x57u] = 0x64u;
                        sis_rspawn(mem, slot, 4, r);
                        return 1;
                    } else {
                        /* $15BD0 takes the live slot, not
                         * the $400684 velocity source. */
                        struct sis_kill k = r->kill;

                        k.clear = 1;
                        k.grant = 1;
                        sis_killslot(mem + slot, mem, &k);
                        return 1;
                    }
                }
            }
        }
        a0 += 0x10u;
        if (e6)
            return 0;
    }
}
