/* Sisyphus $29CCE worker: the marble proximity worker
 * and its $1BC88 slot swap, $1CD00 plane projection,
 * $2648C publish, and $13A98 bounded RNG leaves, plus
 * the $29CCE dispatcher entry over the record table
 * and the $121B8 per-frame marble worker shell.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later.
 */
#include "t6g.h"

#include "slots.h"

uint16_t t6g_u16(const uint8_t *mem, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) |
                      mem[off + 1]);
}

int16_t t6g_s16(const uint8_t *mem, uint32_t off)
{
    return (int16_t)t6g_u16(mem, off);
}

uint32_t t6g_u32(const uint8_t *mem, uint32_t off)
{
    return ((uint32_t)mem[off] << 24) |
           ((uint32_t)mem[off + 1] << 16) |
           ((uint32_t)mem[off + 2] << 8) | mem[off + 3];
}

int32_t t6g_s32(const uint8_t *mem, uint32_t off)
{
    return (int32_t)t6g_u32(mem, off);
}

void t6g_put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1] = (uint8_t)v;
}

void t6g_put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1] = (uint8_t)(v >> 16);
    mem[off + 2] = (uint8_t)(v >> 8);
    mem[off + 3] = (uint8_t)v;
}

/* Wrap a computed value to a signed word, as add.w/sub.w do. */
int16_t t6g_wrap(int v)
{
    return (int16_t)(uint16_t)v;
}

/* Wrap a computed value to a signed long. */
int32_t t6g_wrap32(int64_t v)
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

    for (;;) {
        uint16_t mixed;
        uint16_t shifted;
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
 * otherwise the plain table impulse. */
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
    return mag;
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

/* $29CCE continue set: slot +0x58 values that keep the
 * record loop going instead of breaking to the sound
 * tail and flag fold. */
static int s29_cont(uint8_t c)
{
    switch (c) {
    case 0x00:
    case 0x10:
    case 0x3B:
    case 0x17:
    case 0x18:
    case 0x32:
    case 0x33:
    case 0x34:
    case 0x35:
    case 0x36:
    case 0x37:
    case 0x2D:
    case 0x2E:
    case 0x38:
    case 0x39:
    case 0x3A:
    case 0x2F:
    case 0x30:
    case 0x31:
        return 1;
    default:
        return 0;
    }
}

/* $29CCE sound set: slot +0x58 values compared for the
 * $43/$44 tail sounds. */
static int s29_sndset(uint8_t c)
{
    switch (c) {
    case 0x10:
    case 0x17:
    case 0x18:
    case 0x32:
    case 0x33:
    case 0x34:
    case 0x35:
    case 0x36:
    case 0x37:
        return 1;
    default:
        return 0;
    }
}

/* $29CCE steering fold over adjusted words, matching
 * the $1BC88 metric and the divs.w quotients. The
 * divisor is never zero here (every site skips the
 * zero metric) and the quotients always fit: the
 * metric is at least 16 times the largest input
 * magnitude, so plain division matches the ROM. */
static void s29_steer(uint8_t *mem, uint32_t slot, int d6,
                      int a0y, int neg, int sh)
{
    uint16_t m = t6g_metric((uint16_t)(d6 < 0 ? -(int64_t)d6 : d6),
                            (uint16_t)(a0y < 0 ? -(int64_t)a0y : a0y));
    int16_t s19 = 0;
    int16_t s23 = 0;

    if (m != 0) {
        int32_t dvd0 =
            (int32_t)((uint32_t)(uint16_t)d6 << 16u);
        int32_t dvd1 =
            (int32_t)((uint32_t)(uint16_t)a0y << 16u);
        int32_t dvs = (int32_t)(int16_t)m;

        if (neg) {
            dvd0 = (int32_t)(0u - (uint32_t)dvd0);
            dvd1 = (int32_t)(0u - (uint32_t)dvd1);
        }
        s19 = (int16_t)(dvd0 / dvs);
        s23 = (int16_t)(dvd1 / dvs);
    }
    t6g_put32(mem, slot,
              (uint32_t)t6g_wrap32((int64_t)t6g_s32(mem, slot) +
                                   ((int64_t)s19 << sh)));
    t6g_put32(mem, slot + 4u,
              (uint32_t)t6g_wrap32((int64_t)t6g_s32(mem, slot + 4u) +
                                   ((int64_t)s23 << sh)));
}

/* $29CCE spawn-4 gate shared by the $0B/$0D inner arms:
 * plant $65 and run the full setup through $25BAE. */
static void s29_spawn4(uint8_t *mem, uint32_t slot,
                       const struct sis_respawn *t)
{
    mem[slot + 0x57u] = 0x65u;
    sis_rspawn(mem, slot, 4, t);
}

void sis_29cce(uint8_t *mem, uint32_t slot,
               const struct sis_29cce *d)
{
    const struct sis_respawn *r = &d->t.rsp;
    int16_t g690 = t6g_s16(mem, r->g690);
    int16_t g692 = t6g_s16(mem, r->g692);
    int16_t g694 = t6g_s16(mem, r->g694);
    int16_t g696 = t6g_s16(mem, r->g696);
    int16_t g698 = t6g_s16(mem, r->g698);
    int16_t g68c = t6g_s16(mem, d->t.g68C);
    uint8_t saved = mem[slot + 0x58u];
    uint32_t i;

    mem[slot + 0x58u] = 0;
    for (i = 0; i < d->nrec; i++) {
        uint32_t rec = d->rec + i * 0x56u;
        int16_t rc;
        int16_t r10;
        int d6;
        int a0y;
        int d1;
        int d2;
        int s10;

        if (mem[rec + 0x18u] == 0)
            continue;
        rc = t6g_s16(mem, rec + 0x0Cu);
        r10 = t6g_s16(mem, rec + 0x10u);
        d6 = (int)t6g_wrap((int)rc - (int)g690);
        a0y = (int)t6g_wrap((int)r10 - (int)g692);
        d1 = (int)t6g_wrap((rc >> 3) - (int)g696);
        d2 = (int)t6g_wrap((r10 >> 3) - (int)g698);
        s10 = (int)g694;
        switch (mem[rec + 0x1Fu]) {
        case 0x05: {
            uint16_t m = t6g_metric((uint16_t)(d6 < 0 ? -(int64_t)d6 : d6),
                                    (uint16_t)(a0y < 0 ? -(int64_t)a0y : a0y));

            if (m < 0x38u) {
                mem[d->f668] = 1;
                mem[d->f666] = 1;
                sis_sound(mem, r->dis, r->latch, 0x42u);
            }
            break;
        }
        case 0x0A: {
            uint16_t st;

            if (mem[rec + 0x1Au] == 0) {
                t6g_put32(mem, slot + 0x0Cu,
                          t6g_u32(mem, d->t.g684));
                t6g_put32(mem, slot + 0x10u,
                          t6g_u32(mem, d->t.g688));
                break;
            }
            if (d6 < -8 || 8 <= d6 || a0y < -8 || 8 <= a0y)
                break;
            if (t6g_s32(mem, slot + 8u) != 0)
                break;
            if (t6g_u32(mem, rec + 0x3Eu) !=
                t6g_u32(mem, rec + 0x46u))
                break;
            if (t6g_s16(mem, rec + 0x1Cu) != 0)
                break;
            st = t6g_u16(mem, d->randst);
            if (t6g_u16(mem, r->kill.cnt) == 2) {
                int id = 1 - (int)(int8_t)mem[slot + 0x19u];
                uint32_t ent =
                    t6g_u32(mem, d->eff6 +
                                 (uint32_t)((int32_t)id * 4));

                if (mem[ent + 0x18u] == 1 &&
                    mem[ent + 0x58u] == 0x0Au) {
                    sis_2648c(mem, slot,
                              t6g_u32(mem, d->t.g684),
                              t6g_u32(mem, d->t.g688),
                              t6g_u32(mem, d->t.g68C));
                    t6g_put32(mem, slot + 4u, 0);
                    t6g_put32(mem, slot, 0);
                    break;
                }
            }
            t6g_put32(mem, slot + 0x0Cu,
                      t6g_u32(mem, rec + 0x0Cu));
            t6g_put32(mem, slot + 0x10u,
                      t6g_u32(mem, rec + 0x10u));
            t6g_put32(mem, slot + 0x14u,
                      (uint32_t)((int64_t)t6g_u32(mem, slot + 0x14u) -
                                 0x30000));
            t6g_put32(mem, slot + 8u, 0xA0000u);
            {
                uint16_t r0 = sis_randb(&st, 0x2000u);
                uint16_t r1;

                t6g_put32(mem, slot,
                          (uint32_t)((int32_t)r0 - 0x1000));
                r1 = sis_randb(&st, 0xA000u);
                t6g_put32(mem, slot + 4u,
                          (uint32_t)(-0x25000 - (int32_t)r1));
            }
            t6g_put16(mem, d->randst, st);
            mem[slot + 0x36u] = 2;
            sis_diesound(mem, r->dis, r->latch,
                         d->t.cnt394);
            mem[slot + 0x1Au] = 3;
            mem[slot + 0x58u] = 0x0Au;
            mem[slot + 0x59u] = 0x0Fu;
            t6g_put32(mem, rec + 0x36u, d->scr0a);
            sis_script(mem, rec, &d->script);
            break;
        }
        case 0x0B: {
            if (mem[rec + 0x1Au] == 0)
                break;
            if (t6g_u32(mem, rec + 0x46u) != 0x22016u)
                break;
            if (d6 < -12 || 27 < d6 || a0y < -32 ||
                -9 < a0y) {
                if (d6 < -12 || 27 < d6 || a0y < -8 ||
                    15 < a0y || 0x3FC4 <= s10)
                    break;
                int l16 = (int)t6g_wrap((int)rc -
                                        (int)t6g_s16(mem, d->t.g684));
                int l18 = (int)t6g_wrap((int)r10 -
                                        (int)t6g_s16(mem, d->t.g688));
                if (l16 < -12 || 27 < l16 || l18 < -8 ||
                    15 < l18 || 0x3FC3 < g68c) {
                    mem[d->f666] = 1;
                    mem[d->f668] = 1;
                } else {
                    s29_spawn4(mem, slot, r);
                }
                break;
            }
            if (d6 < 0 || 15 < d6 || a0y < -15 ||
                -10 < a0y) {
                s29_steer(mem, slot, d6 - 8, a0y + 12, 0,
                          2);
                break;
            }
            mem[slot + 0x1Au] = 10;
            mem[slot + 0x57u] = 0x20u;
            mem[slot + 0x58u] = mem[rec + 0x19u];
            break;
        }
        case 0x0C: {
            uint32_t a5 = t6g_u32(mem, rec + 0x3Eu);
            uint32_t a1 = t6g_u32(mem, a5);
            int s16;
            int s17;
            int s6;
            int s18;
            int l16;
            int l18;

            if (mem[rec + 0x1Au] == 0)
                break;
            s16 = 3 - (int)(int8_t)mem[a1 + 4u];
            s17 = 3 - (int)(int8_t)mem[a1 + 5u];
            s6 = -((int)(int8_t)mem[a1 + 4u] +
                   (int)(int8_t)mem[a1 + 6u] + 3);
            s18 = -((int)(int8_t)mem[a1 + 5u] +
                    (int)(int8_t)mem[a1 + 7u] + 3);
            if (d6 < s6 || s16 <= d6 || a0y < s18 ||
                s17 <= a0y) {
                mem[d->f666] = 1;
                mem[d->f668] = 1;
                break;
            }
            l16 = (int)t6g_wrap((int)rc -
                                (int)t6g_s16(mem, d->t.g684));
            l18 = (int)t6g_wrap((int)r10 -
                                (int)t6g_s16(mem, d->t.g688));
            if (l16 < s6 || s16 <= l16 || l18 < s18 ||
                s17 <= l18) {
                mem[d->f666] = 1;
                mem[d->f668] = 1;
                break;
            }
            {
                int e6 = d6 + 4;
                int e0 = a0y + 4;
                uint16_t m =
                    t6g_metric((uint16_t)(e6 < 0 ? -(int64_t)e6 : e6),
                               (uint16_t)(e0 < 0 ? -(int64_t)e0 : e0));
                int16_t s19;
                int16_t s23;

                if (m == 0) {
                    s19 = 0x1000;
                    s23 = 0;
                } else {
                    int32_t dvd0 = (int32_t)(0u - ((uint32_t)(uint16_t)e6
                                                  << 16u));
                    int32_t dvd1 = (int32_t)(0u - ((uint32_t)(uint16_t)e0
                                                  << 16u));
                    int32_t dvs = (int32_t)(int16_t)m;

                    s19 = (int16_t)(dvd0 / dvs);
                    s23 = (int16_t)(dvd1 / dvs);
                }
                t6g_put32(mem, slot,
                          (uint32_t)((int32_t)s19 << 6));
                t6g_put32(mem, slot + 4u,
                          (uint32_t)((int32_t)s23 << 6));
            }
            if (mem[slot + 0x1Au] != 1) {
                mem[slot + 0x5Fu] = 0;
                mem[slot + 0x60u] = 2;
                t6g_put32(mem, slot + 0x5Au, d->scr0c);
                sis_sound(mem, r->dis, r->latch, 0x39u);
            }
            mem[slot + 0x1Au] = 1;
            sis_ranim(mem, slot, 0, r);
            mem[slot + 0x57u] = 0x3Cu;
            mem[slot + 0x56u] = 0;
            break;
        }
        case 0x0D: {
            if (mem[rec + 0x1Au] == 0)
                break;
            if (t6g_u32(mem, rec + 0x46u) != 0x220A6u)
                break;
            if (d6 < -32 || -9 < d6 || a0y < -12 ||
                27 < a0y) {
                if (d6 < -8 || 15 < d6 || a0y < -12 ||
                    27 < a0y || 0x3FC4 <= s10)
                    break;
                int l16 = (int)t6g_wrap((int)rc -
                                        (int)t6g_s16(mem, d->t.g684));
                int l18 = (int)t6g_wrap((int)r10 -
                                        (int)t6g_s16(mem, d->t.g688));
                if (l16 < -12 || 27 < l16 || l18 < -8 ||
                    15 < l18 || 0x3FC3 < g68c) {
                    mem[d->f666] = 1;
                    mem[d->f668] = 1;
                } else {
                    s29_spawn4(mem, slot, r);
                }
                break;
            }
            if (d6 < -15 || -10 < d6 || a0y < 0 ||
                15 < a0y) {
                s29_steer(mem, slot, d6 + 12, a0y - 8, 0,
                          2);
                break;
            }
            mem[slot + 0x1Au] = 10;
            mem[slot + 0x57u] = 0x20u;
            mem[slot + 0x58u] = mem[rec + 0x19u];
            break;
        }
        case 0x10:
            if (d1 < 0 || 15 < d1 || d2 < 0 || 13 < d2)
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x12: {
            struct sis_kill k;
            int prox;
            int pick;
            int32_t gnd;

            if (d1 < -2 || 2 < d1 || d2 < -1 || 4 < d2 ||
                s10 <= 0x3F40)
                break;
            if (d1 >= 0 && d1 <= 2 && d2 >= 0 &&
                d2 <= 3) {
                mem[slot + 0x58u] = mem[rec + 0x1Fu];
                mem[slot + 0x59u] = 0xFFu;
            }
            if (s10 > 0x3F77 &&
                sis_cd00(mem, slot, rec, 0, &d->t) != 0)
                return;
            if (d1 < 0)
                break;
            if (s10 >= 0x3F60) {
                t6g_put32(mem, slot + 4u, 0);
                t6g_put32(mem, slot, 0);
                break;
            }
            if (slot != r->base0 &&
                slot != r->base0 + 0xE2u) {
                k = r->kill;
                k.clear = 1;
                k.grant = 1;
                sis_killslot(mem + slot, mem, &k);
                break;
            }
            mem[slot + 0x36u] = 0;
            mem[slot + 0x59u] = 0x12u;
            t6g_put32(mem, slot, 0x40000u);
            t6g_put32(mem, slot + 4u, 0);
            prox = sis_rprox(mem, slot, 0x20C, 0x264, 0x70,
                             r);
            pick = prox != 0 ? 0x204 : 0x20C;
            t6g_put32(mem, slot + 0x0Cu,
                      (uint32_t)((int32_t)pick << 16));
            t6g_put32(mem, slot + 0x10u, 0x2640000u);
            sis_rbab2(mem, slot, r);
            gnd = sis_rground(mem, 0, r);
            t6g_put32(mem, slot + 0x14u, (uint32_t)gnd);
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x1Au] = 3;
            sis_diesound(mem, r->dis, r->latch,
                         d->t.cnt394);
            sis_sound(mem, r->dis, r->latch, 0x35u);
            break;
        }
        case 0x13:
        case 0x14: {
            int prox;
            int pick;
            int32_t gnd;

            if (d6 < -24 || 31 < d6 || a0y < -16 ||
                23 < a0y)
                break;
            if (d2 != 0 || d1 < 0 || 2 < d1) {
                if (sis_cd00(mem, slot, rec, 2, &d->t) !=
                    0)
                    return;
                break;
            }
            mem[slot + 0x59u] = 0x12u;
            t6g_put32(mem, slot, 0);
            t6g_put32(mem, slot + 4u, 0x40000u);
            prox = sis_rprox(mem, slot, 0x29C, 0x2E4, 0x70,
                             r);
            pick = prox != 0 ? 0x2DC : 0x2E4;
            t6g_put32(mem, slot + 0x0Cu, 0x29C0000u);
            t6g_put32(mem, slot + 0x10u,
                      (uint32_t)((int32_t)pick << 16));
            sis_rbab2(mem, slot, r);
            gnd = sis_rground(mem, 0, r);
            t6g_put32(mem, slot + 0x14u, (uint32_t)gnd);
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x1Au] = 3;
            sis_diesound(mem, r->dis, r->latch,
                         d->t.cnt394);
            sis_sound(mem, r->dis, r->latch, 0x35u);
            break;
        }
        case 0x15:
            if (d6 < -24 || 39 < d6 || a0y < -24 ||
                39 < a0y || 0x3F40 <= s10)
                break;
            if (sis_cd00(mem, slot, rec, 1, &d->t) != 0)
                return;
            break;
        case 0x16:
            if (d6 < -16 || 31 < d6 || a0y < -16 ||
                23 < a0y)
                break;
            if (sis_cd00(mem, slot, rec, 3, &d->t) != 0)
                return;
            break;
        case 0x17:
            if (d1 != 0 || d2 < -17 || 0 < d2)
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x18:
            if (d1 < -17 || 0 < d1 || d2 != 0)
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x1A: {
            int32_t p1 = t6g_s32(mem, slot + 4u);

            if (a0y < -7 || 31 < a0y || d6 < -11 ||
                -1 < d6)
                break;
            if (((a0y >= -7 && a0y <= -1) && p1 < 0) ||
                ((a0y >= 25 && a0y <= 31) && p1 > 0))
                mem[d->f668] = 1;
            mem[d->f666] = 1;
            sis_sound(mem, r->dis, r->latch, 0x42u);
            break;
        }
        case 0x1B: {
            int32_t p0 = t6g_s32(mem, slot);

            if (d6 < -7 || 31 < d6 || a0y < -11 ||
                -1 < a0y)
                break;
            if (((d6 >= -7 && d6 <= -1) && p0 < 0) ||
                ((d6 >= 25 && d6 <= 31) && p0 > 0))
                mem[d->f666] = 1;
            mem[d->f668] = 1;
            sis_sound(mem, r->dis, r->latch, 0x42u);
            break;
        }
        case 0x1C: {
            int32_t p0 = t6g_s32(mem, slot);

            if (d6 < -7 || 31 < d6 || a0y < -7 || 3 < a0y)
                break;
            if (((d6 >= -7 && d6 <= -1) && p0 < 0) ||
                ((d6 >= 25 && d6 <= 31) && p0 > 0))
                mem[d->f666] = 1;
            mem[d->f668] = 1;
            sis_sound(mem, r->dis, r->latch, 0x42u);
            break;
        }
        case 0x1D: {
            int32_t p1 = t6g_s32(mem, slot + 4u);

            if (a0y < -7 || 31 < a0y || d6 < -7 || 3 < d6)
                break;
            if (((a0y >= -7 && a0y <= -1) && p1 < 0) ||
                ((a0y >= 25 && a0y <= 31) && p1 > 0))
                mem[d->f668] = 1;
            mem[d->f666] = 1;
            sis_sound(mem, r->dis, r->latch, 0x42u);
            break;
        }
        case 0x1E: {
            int32_t p0 = t6g_s32(mem, slot);

            if (d6 < -11 || 93 < d6 || a0y < -13 ||
                -1 < a0y)
                break;
            if (((d6 >= -11 && d6 <= -5) && p0 < 0) ||
                ((d6 >= 87 && d6 <= 93) && p0 > 0))
                mem[d->f666] = 1;
            mem[d->f668] = 1;
            sis_sound(mem, r->dis, r->latch, 0x42u);
            break;
        }
        case 0x1F: {
            int32_t p1 = t6g_s32(mem, slot + 4u);

            if (a0y < -11 || 83 < a0y || d6 < -13 ||
                -1 < d6)
                break;
            if (((a0y >= -11 && a0y <= -5) && p1 < 0) ||
                ((a0y >= 77 && a0y <= 83) && p1 > 0))
                mem[d->f668] = 1;
            mem[d->f666] = 1;
            sis_sound(mem, r->dis, r->latch, 0x42u);
            break;
        }
        case 0x20: {
            int prox;
            int pick;
            int32_t gnd;

            if (d1 < -2 || 2 < d1 || d2 < -1 || 4 < d2 ||
                s10 <= 0x3F80)
                break;
            if (d1 >= 0 && d1 <= 2 && d2 >= 0 &&
                d2 <= 3) {
                mem[slot + 0x58u] = mem[rec + 0x1Fu];
                mem[slot + 0x59u] = 0xFFu;
            }
            if (s10 > 0x3FAF &&
                sis_cd00(mem, slot, rec, 0, &d->t) != 0)
                return;
            if (d1 < 0)
                break;
            if (s10 >= 0x3FA0) {
                t6g_put32(mem, slot + 4u, 0);
                t6g_put32(mem, slot, 0);
                break;
            }
            mem[slot + 0x36u] = 0;
            mem[slot + 0x59u] = 0x12u;
            t6g_put32(mem, slot, 0);
            t6g_put32(mem, slot + 4u, 0xFFFC0000u);
            prox = sis_rprox(mem, slot, 0x26C, 0x254, 0x70,
                             r);
            pick = prox != 0 ? 0x25C : 0x254;
            t6g_put32(mem, slot + 0x0Cu, 0x26C0000u);
            t6g_put32(mem, slot + 0x10u,
                      (uint32_t)((int32_t)pick << 16));
            sis_rbab2(mem, slot, r);
            gnd = sis_rground(mem, 0, r);
            t6g_put32(mem, slot + 0x14u, (uint32_t)gnd);
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x1Au] = 3;
            sis_diesound(mem, r->dis, r->latch,
                         d->t.cnt394);
            sis_sound(mem, r->dis, r->latch, 0x35u);
            break;
        }
        case 0x21:
            if (d1 < -1 || 3 < d1 || d2 < -1 || 2 < d2 ||
                0x3F60 <= s10)
                break;
            if (sis_cd00(mem, slot, rec, 4, &d->t) != 0)
                return;
            break;
        case 0x22: {
            uint16_t st = t6g_u16(mem, d->randst);
            uint16_t rr;
            int prox;
            int pick;
            int32_t gnd;

            if (d1 != 1 || d2 != 1)
                break;
            if (s10 >= 0x3F95) {
                /* Faithful-dead: the independent t6g_model.py
                 * d29_arm_22 reproduces this same dead nesting
                 * from the ROM, so the port keeps it. */
                // cppcheck-suppress oppositeInnerCondition
                if (s10 == 0x3F74)
                    t6g_put32(mem, slot + 0x14u,
                              (uint32_t)((int64_t)t6g_u32(mem, slot +
                                                         0x14u) +
                                         0x20000));
                t6g_put32(mem, slot + 8u,
                          (uint32_t)((int64_t)t6g_u32(mem, slot + 8u) +
                                     0x9000));
                t6g_put32(mem, slot + 4u, 0);
                t6g_put32(mem, slot, 0);
                mem[slot + 0x36u] = 2;
                break;
            }
            mem[slot + 0x36u] = 0;
            mem[slot + 0x59u] = 0x12u;
            t6g_put32(mem, slot, 0);
            t6g_put32(mem, slot + 4u, 0xFFFC0000u);
            rr = sis_randb(&st, 2);
            t6g_put16(mem, d->randst, st);
            if (rr == 0) {
                prox = sis_rprox(mem, slot, 0x2AC, 0x2B0,
                                 0x70, r);
                pick = prox != 0 ? 0x2DC : 0x2AC;
            } else {
                prox = sis_rprox(mem, slot, 0x2DC, 0x2B0,
                                 0x70, r);
                pick = prox != 0 ? 0x2AC : 0x2DC;
            }
            t6g_put32(mem, slot + 0x0Cu,
                      (uint32_t)((int32_t)pick << 16));
            t6g_put32(mem, slot + 0x10u, 0x2B00000u);
            sis_rbab2(mem, slot, r);
            gnd = sis_rground(mem, 0, r);
            t6g_put32(mem, slot + 0x14u, (uint32_t)gnd);
            t6g_put32(mem, d->t.g68C, (uint32_t)gnd);
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x1Au] = 3;
            sis_diesound(mem, r->dis, r->latch,
                         d->t.cnt394);
            sis_sound(mem, r->dis, r->latch, 0x36u);
            break;
        }
        case 0x23:
        case 0x24:
            if (d6 < -16 || 31 < d6 || a0y < -24 ||
                39 < a0y)
                break;
            if (sis_cd00(mem, slot, rec, 5, &d->t) != 0)
                return;
            break;
        case 0x25: {
            uint16_t st = t6g_u16(mem, d->randst);
            uint16_t rr;
            int prox;
            int pick;
            int32_t gnd;

            if (d1 < 0 || 1 < d1 || d2 < 0 || 1 < d2 ||
                0x3FE0 <= s10)
                break;
            mem[slot + 0x36u] = 0;
            sis_sound(mem, r->dis, r->latch, 0x46u);
            mem[slot + 0x59u] = 0x12u;
            t6g_put32(mem, slot, 0x40000u);
            t6g_put32(mem, slot + 4u, 0);
            rr = sis_randb(&st, 2);
            t6g_put16(mem, d->randst, st);
            if (rr == 0) {
                prox = sis_rprox(mem, slot, 0xF0, 0x140,
                                 0x70, r);
                pick = prox != 0 ? 0x100 : 0x140;
            } else {
                prox = sis_rprox(mem, slot, 0xF0, 0x100,
                                 0x70, r);
                pick = prox != 0 ? 0x140 : 0x100;
            }
            t6g_put32(mem, slot + 0x0Cu, 0xF00000u);
            t6g_put32(mem, slot + 0x10u,
                      (uint32_t)((int32_t)pick << 16));
            sis_rbab2(mem, slot, r);
            gnd = sis_rground(mem, 0, r);
            t6g_put32(mem, slot + 0x14u, (uint32_t)gnd);
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x1Au] = 3;
            sis_diesound(mem, r->dis, r->latch,
                         d->t.cnt394);
            sis_sound(mem, r->dis, r->latch, 0x35u);
            break;
        }
        case 0x26:
        case 0x27:
            if (d6 < -24 || 39 < d6 || a0y < -24 ||
                39 < a0y)
                break;
            if (sis_cd00(mem, slot, rec, 6, &d->t) != 0)
                return;
            break;
        case 0x2D:
            if (d1 < 0 || 19 < d1 || d2 < 0 || 13 < d2)
                break;
            if (t6g_u32(mem, rec + 0x14u) !=
                t6g_u32(mem, slot + 0x14u))
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x2E:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 2 < d2)
                break;
            if (t6g_u32(mem, rec + 0x14u) !=
                t6g_u32(mem, slot + 0x14u))
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x2F:
            if (d1 < 0 || 9 < d1 || d2 < 0 || 19 < d2)
                break;
            if (t6g_u32(mem, rec + 0x14u) !=
                t6g_u32(mem, slot + 0x14u))
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x30:
            if (d1 < 0 || 18 < d1 || d2 < 0 || 8 < d2)
                break;
            if (t6g_u32(mem, rec + 0x14u) !=
                t6g_u32(mem, slot + 0x14u))
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x31:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 5 < d2)
                break;
            if (t6g_u32(mem, rec + 0x14u) !=
                t6g_u32(mem, slot + 0x14u))
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x32:
            if (d1 < 0 || 3 < d1 || d2 < 0 || 1 < d2)
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x33:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 3 < d2)
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x34:
            if (d1 < 0 || 7 < d1 || d2 < 0 || 10 < d2)
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x35:
            if (d1 < 0 || 2 < d1 || d2 < 0 || 7 < d2)
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x36:
            if (d1 < 0 || 5 < d1 || d2 < 0 || 2 < d2)
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x37:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 2 < d2)
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x38:
            if (d1 < 0 || 19 < d1 || d2 < 0 || 13 < d2)
                break;
            if (t6g_u32(mem, rec + 0x14u) !=
                t6g_u32(mem, slot + 0x14u))
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x39:
            if (d1 < 0 || 11 < d1 || d2 < 0 || 13 < d2)
                break;
            if (t6g_u32(mem, rec + 0x14u) !=
                t6g_u32(mem, slot + 0x14u))
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x3A:
            if (d1 < 0 || 3 < d1 || d2 < 0 || 1 < d2)
                break;
            if (t6g_u32(mem, rec + 0x14u) !=
                t6g_u32(mem, slot + 0x14u))
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        case 0x3B:
            if (d1 < 0 || 1 < d1 || d2 < 0 || 2 < d2)
                break;
            if (t6g_u32(mem, rec + 0x14u) !=
                t6g_u32(mem, slot + 0x14u))
                break;
            mem[slot + 0x58u] = mem[rec + 0x1Fu];
            mem[slot + 0x59u] = 0xFFu;
            break;
        default:
            break;
        }
        if (!s29_cont(mem[slot + 0x58u]))
            break;
    }
    {
        uint8_t cur = mem[slot + 0x58u];

        if (s29_sndset(cur)) {
            if (!s29_sndset(saved))
                sis_sound(mem, r->dis, r->latch, 0x43u);
        } else if (s29_sndset(saved)) {
            sis_sound(mem, r->dis, r->latch, 0x44u);
        }
        if (mem[d->f666] != 0) {
            t6g_put32(mem, slot + 0x0Cu,
                      t6g_u32(mem, d->t.g684));
            t6g_put32(mem, slot,
                      (uint32_t)(0u - t6g_u32(mem, slot)));
        }
        if (mem[d->f668] != 0) {
            t6g_put32(mem, slot + 0x10u,
                      t6g_u32(mem, d->t.g688));
            t6g_put32(mem, slot + 4u,
                      (uint32_t)(0u -
                                 t6g_u32(mem, slot + 4u)));
        }
    }
}

int sis_1881c(uint8_t *mem, uint32_t slot,
              const struct sis_121b8 *d)
{
    const struct sis_respawn *r = &d->t.rsp;
    uint8_t i1 = (uint8_t)(t6g_u32(mem, d->t.g684) >> 19u);
    uint8_t i2 = (uint8_t)(t6g_u32(mem, d->t.g688) >> 19u);
    uint32_t i;
    int found = 0;

    if (t6g_u16(mem, d->t.cnt394) != 3 || mem[d->en760] == 0)
        return 0;
    for (i = 0; i < d->n1881; i++) {
        uint32_t rec = d->tab1881 + i * 0x10u;

        if (t6g_s16(mem, rec + 2u) != -1)
            continue;
        if (mem[d->g697] != mem[rec + 4u] ||
            mem[d->g699] != mem[rec + 5u])
            continue;
        t6g_put32(mem, slot + 0x0Cu,
                  t6g_u32(mem, d->t.g684));
        t6g_put32(mem, slot + 0x10u,
                  t6g_u32(mem, d->t.g688));
        if (i1 == mem[rec + 4u] && i2 == mem[rec + 5u] &&
            t6g_s16(mem, rec + 6u) ==
                t6g_s16(mem, slot + 0x14u)) {
            uint16_t st = t6g_u16(mem, d->randst);
            uint16_t r0 = sis_randb(&st, 2);
            uint16_t r1 = sis_randb(&st, 2);
            int32_t h0 = t6g_s32(mem, slot) >> 1;
            int32_t h1 = t6g_s32(mem, slot + 4u) >> 1;

            t6g_put16(mem, d->randst, st);
            t6g_put32(mem, slot + 8u, 0x70000u);
            t6g_put32(mem, slot + 0x14u,
                      (uint32_t)t6g_wrap32((int64_t)t6g_s32(mem, slot + 0x14u) +
                                           0xC0000));
            t6g_put32(mem, slot,
                      (uint32_t)t6g_wrap32((int64_t)(r0 == 0 ? -0x6000 : 0x6000) +
                                           h0));
            t6g_put32(mem, slot + 4u,
                      (uint32_t)t6g_wrap32((int64_t)(r1 == 0 ? -0x6000 : 0x6000) +
                                           h1));
            mem[slot + 0x36u] = 2;
            sis_sound(mem, r->dis, r->latch, 0x45u);
        } else {
            int32_t dd = (int32_t)t6g_s16(mem, slot + 0x14u) -
                         (int32_t)t6g_s16(mem, rec + 6u);

            if (dd < 12) {
                t6g_put32(mem, slot,
                          (uint32_t)(0u - t6g_u32(mem, slot)));
                t6g_put32(mem, slot + 4u,
                          (uint32_t)(0u - t6g_u32(mem, slot + 4u)));
            }
        }
        found = 1;
    }
    return found;
}

void sis_25e7c(uint8_t *mem, uint32_t slot, int mode,
               const struct sis_121b8 *d)
{
    uint32_t u6 = t6g_u32(mem, slot);
    uint32_t u3 = t6g_u32(mem, slot + 4u);
    uint32_t m;
    uint32_t u1;
    int16_t e0;
    int16_t e1;
    int32_t df;
    int32_t k;
    int32_t u3s;
    uint32_t dvs;
    uint32_t i4u;
    uint32_t i7u;
    uint32_t dvd;
    uint32_t q;
    int16_t s2;
    int16_t s5;
    int32_t v0;
    int32_t v1;

    if ((int32_t)u6 < 0)
        u6 = 0u - u6;
    if ((int32_t)u3 < 0)
        u3 = 0u - u3;
    if (u3 < u6) {
        uint32_t t = (uint32_t)(uint16_t)(u3 >> 3u);

        m = u6 + t * 3u;
    } else {
        uint32_t t = (uint32_t)(uint16_t)(u6 >> 3u);

        m = u3 + t * 3u;
    }
    u1 = (m >> 15u) & 0xFu;
    e0 = t6g_s16(mem, d->eef8 + u1 * 2u);
    e1 = t6g_s16(mem, d->eef8 + (u1 + 1u) * 2u);
    df = (int32_t)(int16_t)(e1 - e0);
    k = (int32_t)((m >> 12u) & 0x7u);
    u3s = (int32_t)e0 + (df * k >> 3);
    u3 = (uint32_t)u3s;
    if (m < 0x100u)
        m = 0x100u;
    dvs = (m >> 8u) & 0xFFFFu;
    if (dvs == 0u)
        return;
    if (mode == 2) {
        uint32_t t4 = u3 * 4u;

        if (t4 >= m)
            i4u = 0;
        else
            i4u = m - t4;
        i7u = i4u;
    } else if (mode == 3) {
        if (u3 >= m)
            i7u = 0;
        else
            i7u = m - u3;
        {
            uint32_t t5 = u3 + u3 * 4u;

            if (t5 >= m)
                i4u = 0;
            else
                i4u = m - t5;
        }
    } else if (mode == 4) {
        i4u = m + (uint32_t)((int32_t)u3 >> 2);
        i7u = i4u;
    } else {
        if (u3 >= m)
            i4u = 0;
        else
            i4u = m - u3;
        i7u = i4u;
    }
    dvd = i4u << 6u;
    q = dvd / dvs;
    if (q > 0xFFFFu)
        s2 = (int16_t)(uint16_t)dvd;
    else
        s2 = (int16_t)(uint16_t)q;
    if (mode == 3) {
        uint32_t dvd7 = i7u << 6u;
        uint32_t q7 = dvd7 / dvs;

        if (q7 > 0xFFFFu)
            s5 = (int16_t)(uint16_t)dvd7;
        else
            s5 = (int16_t)(uint16_t)q7;
    } else {
        s5 = s2;
    }
    v0 = (int32_t)(int16_t)(uint16_t)(t6g_u32(mem, slot) >> 8u);
    v1 = (int32_t)(int16_t)(uint16_t)(t6g_u32(mem, slot + 4u) >> 8u);
    t6g_put32(mem, slot, (uint32_t)(v0 * (int32_t)s2 >> 6));
    t6g_put32(mem, slot + 4u, (uint32_t)(v1 * (int32_t)s5 >> 6));
}

void sis_25df6(uint8_t *mem, uint32_t slot,
               const struct sis_121b8 *d)
{
    int16_t a = t6g_s16(mem, d->g6a4);
    int16_t b = t6g_s16(mem, d->g6a6);
    int32_t da;
    int32_t db;

    if ((uint16_t)(a < 0 ? -(int32_t)a : (int32_t)a) > 11u)
        a = (int16_t)(uint16_t)((uint16_t)a << 2);
    if ((uint16_t)(b < 0 ? -(int32_t)b : (int32_t)b) > 11u)
        b = (int16_t)(uint16_t)((uint16_t)b << 2);
    t6g_put16(mem, d->g6a4, (uint16_t)a);
    t6g_put16(mem, d->g6a6, (uint16_t)b);
    da = (int32_t)a << 11;
    db = (int32_t)b << 11;
    if (t6g_u16(mem, d->t.cnt394) == 4) {
        t6g_put32(mem, slot,
                  t6g_u32(mem, slot) + (uint32_t)da);
        t6g_put32(mem, slot + 4u,
                  t6g_u32(mem, slot + 4u) + (uint32_t)db);
    } else {
        t6g_put32(mem, slot,
                  t6g_u32(mem, slot) - (uint32_t)da);
        t6g_put32(mem, slot + 4u,
                  t6g_u32(mem, slot + 4u) - (uint32_t)db);
    }
}

int sis_175c8(uint8_t *mem, uint32_t slot,
              const struct sis_121b8 *d)
{
    const struct sis_respawn *r = &d->t.rsp;
    uint32_t i;
    int16_t gx;
    int16_t gy;
    uint8_t stb = 0;

    if (t6g_u16(mem, d->t.cnt394) != 2 && t6g_u16(mem, d->t.cnt394) != 5)
        return 0;
    gx = (int16_t)(t6g_s16(mem, d->t.rsp.g690) - 3);
    gy = (int16_t)(t6g_s16(mem, d->t.rsp.g692) - 3);
    for (i = 0; i < d->n175c; i++) {
        uint32_t rec = d->tab175c + i * 0x42u;

        if (mem[rec + 0x18u] == 0)
            continue;
        {
            uint32_t pb = t6g_u32(mem, rec + 0x3Au);
            uint32_t q = t6g_u32(mem, pb);
            int16_t b4;
            int16_t b5;
            int16_t s6;
            int16_t s18;
            int s7;
            int s9;
            int d2;
            int d3;

            if (q == 0xFFFFFFFFu) {
                b4 = -2;
                b5 = -2;
                s6 = 12;
                s18 = 12;
            } else {
                b4 = (int16_t)(int8_t)mem[q + 4u];
                b5 = (int16_t)(int8_t)mem[q + 5u];
                s6 = (int16_t)(int8_t)mem[q + 6u];
                s18 = (int16_t)(int8_t)mem[q + 7u];
            }
            s7 = (int)b4 + (int)t6g_s16(mem, rec + 0x0Cu);
            d2 = s7 + (int)s6;
            s9 = (int)b5 + (int)t6g_s16(mem, rec + 0x10u);
            d3 = s9 + (int)s18;
            stb = (uint8_t)(((uint32_t)d2 & 0xFFFFu) & 0xFFu);
            if (((int16_t)s7 <= gx && gx <= (int16_t)d2) ||
                ((int16_t)s7 <= (int16_t)(gx + 6) &&
                 (int16_t)(gx + 6) <= (int16_t)d2)) {
                if ((((int16_t)s9 <= gy && gy <= (int16_t)d3) ||
                     ((int16_t)s9 <= (int16_t)(gy + 6) &&
                      (int16_t)(gy + 6) <= (int16_t)d3))) {
                    sis_rspawn(mem, slot, 9, r);
                    sis_sound(mem, r->dis, r->latch, 0x5Eu);
                    mem[slot + 0x58u] = mem[rec + 0x19u];
                    mem[rec + 0x25u] = 0x1Cu;
                    return 1;
                }
            }
        }
    }
    return (int)(int8_t)stb;
}
