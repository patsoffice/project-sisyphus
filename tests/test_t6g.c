/* Host tests for src/t6g.c: the $29CCE worker leaves,
 * the $1BC88 slot swap, and the $1CD00 plane projection.
 * Fixture layout matches tests/models/t6g_model.py; every
 * expected value below is a model vector from that file,
 * except the spawn-4 arm, which the dispatcher slice
 * covers.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "t6g.h"

#define SLOT 0x0100u
#define BASE0 0x0800u
#define R2B 0x1800u
#define AC6T 0x1300u
#define AD6T 0x1340u
#define C5ET 0x1400u
#define G684 0x1500u
#define G688 0x1504u
#define G68C 0x1508u
#define G690 0x150Cu
#define G692 0x150Eu
#define G694 0x1510u
#define G698 0x1512u
#define CNT394 0x1514u
#define LATCH 0x151Au
#define DISQ 0x151Cu
#define CNT396 0x151Eu
#define QTAB 0x1520u
#define T1TAB 0x1540u
#define T2TAB 0x1560u
#define T3TAB 0x1580u
#define CNT39C 0x15A0u
#define FDE 0x15C0u
#define TAB 0x0600u
#define ENT 0x0700u

#define MEMSZ 0x2000u

static uint8_t mem[MEMSZ];
static int failures = 0;

static void check(int cond, const char *label)
{
    if (cond) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
}

static void put16(uint8_t *p, uint32_t off, uint16_t v)
{
    p[off] = (uint8_t)(v >> 8);
    p[off + 1] = (uint8_t)v;
}

static uint16_t get16(const uint8_t *p, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)p[off] << 8) | p[off + 1]);
}

static void put32(uint8_t *p, uint32_t off, uint32_t v)
{
    p[off] = (uint8_t)(v >> 24);
    p[off + 1] = (uint8_t)(v >> 16);
    p[off + 2] = (uint8_t)(v >> 8);
    p[off + 3] = (uint8_t)v;
}

static uint32_t get32(const uint8_t *p, uint32_t off)
{
    return ((uint32_t)p[off] << 24) | ((uint32_t)p[off + 1] << 16) |
           ((uint32_t)p[off + 2] << 8) | p[off + 3];
}

static void fresh(void)
{
    memset(mem, 0, sizeof mem);
    mem[LATCH] = 0xFF;
}

static void base_t6g(struct sis_t6g *t)
{
    memset(t, 0, sizeof *t);
    t->rsp.base0 = BASE0;
    t->rsp.g690 = G690;
    t->rsp.g692 = G692;
    t->rsp.g694 = G694;
    t->rsp.g696 = G698;
    t->rsp.g698 = G698;
    t->rsp.dis = DISQ;
    t->rsp.latch = LATCH;
    t->rsp.kill.q = QTAB;
    t->rsp.kill.t1 = T1TAB;
    t->rsp.kill.base = BASE0;
    t->rsp.kill.cnt = CNT396;
    t->rsp.kill.accflag = CNT39C;
    t->rsp.kill.t2 = T2TAB;
    t->rsp.kill.t3 = T3TAB;
    t->rsp.anim0 = FDE;
    t->g684 = G684;
    t->g688 = G688;
    t->g68C = G68C;
    t->ac6t = AC6T;
    t->ad6t = AD6T;
    t->cnt394 = CNT394;
    t->c5et = C5ET;
}

/* C0: $2648C publish. */
static void v_c0(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    put32(mem, G684, 0x11111111u);
    put32(mem, G688, 0x22222222u);
    put32(mem, G68C, 0x33333333u);
    sis_2648c(mem, SLOT, get32(mem, G684), get32(mem, G688),
              get32(mem, G68C));
    check(get32(mem, SLOT + 0x0C) == 0x11111111u, "c0 x");
    check(get32(mem, SLOT + 0x10) == 0x22222222u, "c0 y");
    check(get32(mem, SLOT + 0x14) == 0x33333333u, "c0 z");
}

/* A0: INT32_MIN wraps; the rest is covered in test_slots. */
static void v_a0(void)
{
    check(sis_abs32((int32_t)0x80000000) == (int32_t)0x80000000,
          "a0 min");
}

/* R0: $13A98 bounded RNG. */
static void rcheck(uint16_t n, uint16_t seed, uint16_t want_r,
                   uint16_t want_s, const char *label)
{
    uint16_t state = seed;
    uint16_t got = sis_randb(&state, n);

    if (got != want_r || state != want_s) {
        printf("FAIL %s: n=%u seed=%u: got r=%u s=%u, want r=%u s=%u\n",
               label, n, seed, got, state, want_r, want_s);
        failures++;
    } else {
        printf("ok %s: n=%u seed=%u -> r=%u s=%u\n", label, n, seed,
               got, state);
    }
}

static void v_r0(void)
{
    rcheck(8192, 0x1234, 0x133C, 0x133C, "r0 a");
    rcheck(2, 0x0000, 0x0000, 0x0002, "r0 b");
    rcheck(0, 0xFFFF, 0xFFFF, 0xFFFF, "r0 c");
    rcheck(40960, 0x8000, 0x8081, 0x4081, "r0 d");
    rcheck(1, 0x4000, 0x0000, 0x8001, "r0 e");
    rcheck(40960, 0x1234, 0x8CF1, 0x4CF1, "r0 f");
}

/* $24AD6 velocity bytes 0..49 (live ROM read). */
static const uint8_t ad6tab[50] = {
    8, 8, 9, 9, 10, 11, 12, 13,
    0, 13, 0, 14, 0, 15, 0, 16,
    0, 17, 0, 18, 0, 19, 0, 20,
    0, 21, 0, 22, 0, 23, 0, 24,
    0, 25, 0, 26, 0, 27, 0, 28,
    0, 29, 0, 30, 0, 31, 0, 32,
    0, 33
};

static void poke_ad6(void)
{
    unsigned int i;

    for (i = 0; i < sizeof ad6tab; i++)
        mem[AD6T + i] = ad6tab[i];
}

/* B0: miss, nothing written, returns 0. */
static void v_b0(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_ad6();
    put32(mem, AC6T, R2B);
    put32(mem, AC6T + 4, R2B + 0x7Cu);
    mem[R2B + 0x18] = 1;
    put32(mem, R2B + 0x0C, 0x01000000u);
    put32(mem, R2B + 0x10, 0x01000000u);
    put32(mem, R2B + 0x14, 0x01000000u);
    put16(mem, G690, 0);
    put16(mem, G692, 0);
    put16(mem, G694, 0);
    check(sis_bc88(mem, SLOT, &t) == 0, "b0 ret");
    check(mem[LATCH] == 0xFF, "b0 latch");
    check(get32(mem, SLOT) == 0, "b0 slot");
}

/* B1: player hit. Publish, swap, velocity, sfx 0x37. */
static void v_b1(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_ad6();
    put32(mem, AC6T, BASE0);
    put32(mem, AC6T + 4, BASE0 + 0xE2u);
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, BASE0, 5);
    put32(mem, BASE0 + 4, 6);
    mem[BASE0 + 0x58] = 0;
    mem[BASE0 + 0x36] = 0;
    mem[BASE0 + 0xE2u + 0x18] = 1;
    put32(mem, BASE0 + 0xE2u + 0x0C, 0x00100000u);
    put32(mem, BASE0 + 0xE2u + 0x10, 0x00200000u);
    put32(mem, BASE0 + 0xE2u + 0x14, 0x00300000u);
    mem[BASE0 + 0xE2u + 0x1A] = 0;
    put32(mem, BASE0 + 0xE2u, 7);
    put32(mem, BASE0 + 0xE2u + 4, 8);
    check(sis_bc88(mem, BASE0, &t) == 1, "b1 ret");
    check(mem[LATCH] == 0x37, "b1 latch");
    check(get32(mem, BASE0 + 0x68) == 0 &&
          mem[BASE0 + 0x1A] == 0, "b1 calm");
    check(get32(mem, BASE0 + 0x0C) == 0x00300000u &&
          get32(mem, BASE0 + 0x10) == 0x00400000u &&
          get32(mem, BASE0 + 0x14) == 0x00500000u, "b1 pub");
    check(get32(mem, BASE0) == 0x00008007u &&
          get32(mem, BASE0 + 4) == 0x00008008u, "b1 swap");
    check(get32(mem, BASE0 + 0xE2u) == 0xFFFF8005u &&
          get32(mem, BASE0 + 0xE2u + 4) == 0xFFFF8006u,
          "b1 vel");
}

/* B2: retarget hit. Publish, swap, velocity, nearest
 * plant, sfx 0x32. */
static void v_b2(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_ad6();
    put32(mem, AC6T, BASE0);
    put32(mem, AC6T + 4, R2B + 0x7Cu);
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    mem[SLOT + 0x58] = 0;
    mem[SLOT + 0x36] = 0;
    mem[SLOT + 0x6C] = 0xFF;
    mem[SLOT + 0x6C + 1] = 0xFF;
    put32(mem, SLOT + 0x72, TAB);
    mem[TAB] = 0;
    mem[TAB + 1] = 0;
    mem[TAB + 6] = 20;
    mem[TAB + 7] = 20;
    mem[TAB + 12] = 0xFF;
    mem[BASE0 + 0x18] = 1;
    put32(mem, BASE0 + 0x0C, 0x00100000u);
    put32(mem, BASE0 + 0x10, 0x00200000u);
    put32(mem, BASE0 + 0x14, 0x00300000u);
    mem[BASE0 + 0x1A] = 0;
    put32(mem, BASE0, 7);
    put32(mem, BASE0 + 4, 8);
    check(sis_bc88(mem, SLOT, &t) == 1, "b2 ret");
    check(mem[LATCH] == 0x32, "b2 latch");
    check(get32(mem, SLOT + 0x68) == 0x70000u &&
          get32(mem, SLOT + 0x6E) == 0x0600u &&
          mem[SLOT + 0x1A] == 0x23 &&
          get16(mem, SLOT + 0x6C) == 0x96 &&
          mem[SLOT + 0x56] == 0x14, "b2 retarget");
    check(get32(mem, SLOT + 0x0C) == 0x00300000u &&
          get32(mem, SLOT + 0x10) == 0x00400000u &&
          get32(mem, SLOT + 0x14) == 0x00500000u, "b2 pub");
    check(get32(mem, SLOT) == 0x00020007u &&
          get32(mem, SLOT + 4) == 0x00020008u, "b2 swap");
    check(get32(mem, BASE0) == 0xFFFE0005u &&
          get32(mem, BASE0 + 4) == 0xFFFE0006u, "b2 vel");
}

/* B3: hit, candidate player, tail runs the death
 * jingle and the sub-2 plant. Latch ends at 0x38. */
static void v_b3(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_ad6();
    put16(mem, CNT394, 1);
    put32(mem, AC6T, BASE0);
    put32(mem, AC6T + 4, R2B + 0x7Cu);
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    mem[SLOT + 0x58] = 0;
    mem[SLOT + 0x36] = 1;
    mem[SLOT + 0x6C] = 0xFF;
    mem[SLOT + 0x6C + 1] = 0xFF;
    put32(mem, SLOT + 0x72, TAB);
    mem[TAB] = 0;
    mem[TAB + 1] = 0;
    mem[TAB + 6] = 20;
    mem[TAB + 7] = 20;
    mem[TAB + 12] = 0xFF;
    mem[BASE0 + 0x18] = 1;
    put32(mem, BASE0 + 0x0C, 0x00100000u);
    put32(mem, BASE0 + 0x10, 0x00200000u);
    put32(mem, BASE0 + 0x14, 0x00300000u);
    mem[BASE0 + 0x1A] = 0;
    put32(mem, BASE0, 7);
    put32(mem, BASE0 + 4, 8);
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    check(sis_bc88(mem, SLOT, &t) == 1, "b3 ret");
    check(mem[LATCH] == 0x38, "b3 latch");
    check(get32(mem, SLOT) == 0x00020007u &&
          get32(mem, SLOT + 4) == 0x00020008u, "b3 vel");
    check(get32(mem, BASE0) == 0 &&
          get32(mem, BASE0 + 4) == 0 &&
          mem[BASE0 + 0x18] == 1 &&
          mem[BASE0 + 0x1A] == 2 &&
          mem[BASE0 + 0x56] == 2 &&
          get32(mem, BASE0 + 0x5A) == 0x15C0u &&
          mem[BASE0 + 0x5F] == 0 && mem[BASE0 + 0x60] == 2,
          "b3 cand");
}

/* B4: hit, candidate stranger, tail grants, latches
 * mode 2, and plants sub-2. Latch ends at 0x38. */
static void v_b4(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_ad6();
    put16(mem, CNT394, 1);
    put32(mem, AC6T, R2B);
    put32(mem, AC6T + 4, R2B + 0x7Cu);
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, BASE0, 5);
    put32(mem, BASE0 + 4, 6);
    mem[BASE0 + 0x58] = 0;
    mem[BASE0 + 0x36] = 1;
    mem[BASE0 + 0x18] = 1;
    mem[BASE0 + 0x19] = 5;
    put32(mem, BASE0 + 0xBC, 0);
    mem[R2B + 0x18] = 1;
    put32(mem, R2B + 0x0C, 0x00100000u);
    put32(mem, R2B + 0x10, 0x00200000u);
    put32(mem, R2B + 0x14, 0x00300000u);
    mem[R2B + 0x1A] = 0;
    mem[R2B + 0x6C] = 0xFF;
    mem[R2B + 0x6C + 1] = 0xFF;
    put32(mem, R2B + 0x72, TAB);
    mem[TAB] = 0;
    mem[TAB + 1] = 0;
    mem[TAB + 6] = 20;
    mem[TAB + 7] = 20;
    mem[TAB + 12] = 0xFF;
    put32(mem, R2B, 7);
    put32(mem, R2B + 4, 8);
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    put16(mem, CNT396, 1);
    mem[CNT39C] = 0;
    put16(mem, T2TAB + 6, 1000);
    put32(mem, T3TAB + 12, 0x0002233Au);
    check(sis_bc88(mem, BASE0, &t) == 1, "b4 ret");
    check(mem[LATCH] == 0x38, "b4 latch");
    check(get32(mem, BASE0) == 0x00020007u &&
          get32(mem, BASE0 + 4) == 0x00020008u, "b4 vel");
    check(get32(mem, BASE0 + 0xBC) == 1000u &&
          mem[CNT39C] == 0x20 &&
          get32(mem, BASE0 + 0xD4) == 0x0002233Au &&
          mem[BASE0 + 0xD8] == 1, "b4 grant");
    check(get32(mem, R2B) == 0 &&
          get32(mem, R2B + 4) == 0 &&
          mem[R2B + 0x18] == 2 &&
          mem[R2B + 0x1A] == 2 &&
          mem[R2B + 0x56] == 2 &&
          get32(mem, R2B + 0x5A) == 0x15C0u &&
          get32(mem, R2B + 0x68) == 0x70000u &&
          get32(mem, R2B + 0x6E) == 0x0600u &&
          get16(mem, R2B + 0x6C) == 0x96, "b4 cand");
}

/* B5: hit where the slot velocity sits below the
 * candidate, so both halves take the plain impulse. */
static void v_b5(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_ad6();
    put16(mem, CNT394, 0);
    put32(mem, AC6T, BASE0);
    put32(mem, AC6T + 4, BASE0 + 0xE2u);
    put32(mem, G684, 0x00000005u);
    put32(mem, G688, 0x00000006u);
    put32(mem, G68C, 0x00000007u);
    put16(mem, G690, 0x10);
    put16(mem, G692, 0x20);
    put16(mem, G694, 0x30);
    put32(mem, BASE0, 5);
    put32(mem, BASE0 + 4, 6);
    mem[BASE0 + 0x58] = 0;
    mem[BASE0 + 0x36] = 0;
    mem[BASE0 + 0xE2u + 0x18] = 1;
    put32(mem, BASE0 + 0xE2u + 0x0C, 0x00100000u);
    put32(mem, BASE0 + 0xE2u + 0x10, 0x00200000u);
    put32(mem, BASE0 + 0xE2u + 0x14, 0x00300000u);
    mem[BASE0 + 0xE2u + 0x1A] = 0;
    put32(mem, BASE0 + 0xE2u, 7);
    put32(mem, BASE0 + 0xE2u + 4, 8);
    mem[LATCH] = 0xFF;
    check(sis_bc88(mem, BASE0, &t) == 1, "b5 ret");
    check(mem[LATCH] == 0x37, "b5 latch");
    check(get32(mem, BASE0) == 0xFFFF8007u &&
          get32(mem, BASE0 + 4) == 0xFFFF8008u &&
          get32(mem, BASE0 + 0xE2u) == 0x8005u &&
          get32(mem, BASE0 + 0xE2u + 4) == 0x8006u, "b5 keep");
}

/* N0: nearest pick. */
static void v_n0(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    put32(mem, SLOT + 0x0C, 0x00100000u);
    put32(mem, SLOT + 0x10, 0x00200000u);
    put32(mem, SLOT + 0x72, TAB);
    mem[TAB] = 0;
    mem[TAB + 1] = 0;
    mem[TAB + 6] = 20;
    mem[TAB + 7] = 20;
    mem[TAB + 12] = 0xFF;
    sis_nearest(mem + SLOT, mem);
    check(get32(mem, SLOT + 0x6E) == 0x0600u, "n0 at");
}

/* Shared $1CD00 flag-0 table. */
static void poke_c5et0(void)
{
    put32(mem, C5ET, TAB);
    put16(mem, TAB, 0x100);
    put16(mem, TAB + 2, 0x100);
    put16(mem, TAB + 4, 0x100);
    mem[TAB + 6] = 0xF8;
    mem[TAB + 7] = 8;
    mem[TAB + 8] = 0xF8;
    mem[TAB + 9] = 8;
    mem[TAB + 0xA] = 0xF8;
    mem[TAB + 0xB] = 8;
    mem[TAB + 0xC] = 0;
    mem[TAB + 0xD] = 0;
    mem[TAB + 0xE] = 0;
    put16(mem, G690, 8);
    put16(mem, G692, 8);
    put16(mem, G694, 0);
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
}

/* F0: flag -1 exits at once. */
static void v_f0(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    check(sis_cd00(mem, SLOT, R2B, 0xFF, &t) == 0, "f0 ret");
    check(get32(mem, SLOT) == 0, "f0 slot");
}

/* F1: bounds miss on both entries, returns 0. */
static void v_f1(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    put32(mem, C5ET, TAB);
    put16(mem, TAB, 0x100);
    put16(mem, TAB + 2, 0x100);
    put16(mem, TAB + 4, 0x100);
    mem[TAB + 6] = 16;
    mem[TAB + 7] = 24;
    mem[TAB + 8] = 16;
    mem[TAB + 9] = 24;
    mem[TAB + 0xA] = 16;
    mem[TAB + 0xB] = 24;
    put16(mem, TAB + 0x10, 0x900);
    put16(mem, TAB + 0x12, 0x100);
    put16(mem, TAB + 0x14, 0x100);
    mem[TAB + 0x16] = 16;
    mem[TAB + 0x17] = 24;
    mem[TAB + 0x18] = 16;
    mem[TAB + 0x19] = 24;
    mem[TAB + 0x1A] = 16;
    mem[TAB + 0x1B] = 24;
    put16(mem, G690, 8);
    put16(mem, G692, 8);
    put16(mem, G694, 0);
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
    check(sis_cd00(mem, SLOT, R2B, 0, &t) == 0, "f1 ret");
    check(get32(mem, SLOT) == 0, "f1 slot");
}

/* F2: match, negate and publish, returns 0. */
static void v_f2(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    mem[SLOT + 0x36] = 0;
    check(sis_cd00(mem, SLOT, R2B, 0, &t) == 0, "f2 ret");
    check(get32(mem, SLOT) == 0xFFFFFFFBu &&
          get32(mem, SLOT + 4) == 0xFFFFFFFAu &&
          get32(mem, SLOT + 8) == 0xFFFFFFF9u, "f2 neg");
    check(get32(mem, SLOT + 0x0C) == 0x00300000u &&
          get32(mem, SLOT + 0x10) == 0x00400000u &&
          get32(mem, SLOT + 0x14) == 0x00500000u, "f2 pub");
}

/* F3: match, project, loop ends on the next entry. */
static void v_f3(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_c5et0();
    put16(mem, TAB + 0x10, 0x900);
    mem[TAB + 0x16] = 16;
    mem[TAB + 0x17] = 24;
    put32(mem, G684, 0x01000000u);
    put32(mem, SLOT, 0x00100000u);
    put32(mem, SLOT + 4, 0x00200000u);
    put32(mem, SLOT + 8, 0x00300000u);
    mem[SLOT + 0x36] = 0;
    check(sis_cd00(mem, SLOT, R2B, 0, &t) == 0, "f3 ret");
    check(get32(mem, SLOT + 0x0C) == 0x01000000u &&
          get32(mem, SLOT + 0x10) == 0 &&
          get32(mem, SLOT + 0x14) == 0, "f3 pub");
    check(get32(mem, SLOT) == 0x00500000u &&
          get32(mem, SLOT + 4) == 0x00600000u &&
          get32(mem, SLOT + 8) == 0x00700000u, "f3 proj");
}

/* F4: match, small delta folds to negate. */
static void v_f4(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_c5et0();
    put32(mem, G684, 0x00080000u);
    put32(mem, G688, 0x00080000u);
    put32(mem, G68C, 0x00000000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x100);
    put32(mem, SLOT + 0x2A, 0x100);
    mem[SLOT + 0x36] = 2;
    check(sis_cd00(mem, SLOT, R2B, 0, &t) == 0, "f4 ret");
    check(get32(mem, SLOT) == 0xFFFFFFFBu, "f4 neg");
    check(get32(mem, SLOT + 0x0C) == 0x00080000u, "f4 pub");
}

/* F4b: project then killspawn on the next entry. */
static void v_f4b(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x00300000u);
    put32(mem, SLOT + 0x2A, 0);
    mem[SLOT + 0x36] = 2;
    mem[DISQ] = 0;
    mem[QTAB] = 0xFF;
    put16(mem, CNT396, 0);
    put16(mem, CNT394, 5);
    mem[SLOT + 0x19] = 0;
    check(sis_cd00(mem, SLOT, R2B, 0, &t) == 1, "f4b ret");
    check(mem[LATCH] == 0x46, "f4b latch");
    check(mem[SLOT + 0x18] == 0, "f4b clear");
}

/* F5: killspawn with an empty queue and no grant. */
static void v_f5(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x00300000u);
    put32(mem, SLOT + 0x2A, 0);
    mem[SLOT + 0x36] = 2;
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
    mem[QTAB] = 0xFF;
    put16(mem, CNT396, 0);
    put16(mem, CNT394, 5);
    mem[SLOT + 0x19] = 0;
    check(sis_cd00(mem, SLOT, R2B, 0, &t) == 1, "f5 ret");
    check(mem[LATCH] == 0x46, "f5 latch");
    check(mem[SLOT + 0x18] == 0, "f5 clear");
    check(mem[QTAB] == 0xFF, "f5 queue");
}

/* F5b: killspawn with a queue splice. */
static void v_f5b(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x00300000u);
    put32(mem, SLOT + 0x2A, 0);
    mem[SLOT + 0x36] = 2;
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
    mem[QTAB] = 5;
    mem[QTAB + 1] = 0xFF;
    put32(mem, T1TAB + 20, ENT);
    mem[ENT] = 2;
    mem[ENT + 1] = 20;
    put16(mem, CNT396, 0);
    put16(mem, CNT394, 5);
    mem[SLOT + 0x19] = 20;
    check(sis_cd00(mem, SLOT, R2B, 0, &t) == 1, "f5b ret");
    check(mem[QTAB] == 0xFF && mem[ENT] == 0, "f5b splice");
    check(mem[LATCH] == 0x46, "f5b latch");
}

/* F5c: killspawn with one grant award. */
static void v_f5c(void)
{
    struct sis_t6g t;

    fresh();
    base_t6g(&t);
    poke_c5et0();
    put32(mem, G684, 0x00300000u);
    put32(mem, G688, 0x00400000u);
    put32(mem, G68C, 0x00500000u);
    put32(mem, SLOT, 5);
    put32(mem, SLOT + 4, 6);
    put32(mem, SLOT + 8, 7);
    put32(mem, SLOT + 0x14, 0x00300000u);
    put32(mem, SLOT + 0x2A, 0);
    mem[SLOT + 0x36] = 2;
    mem[DISQ] = 0;
    mem[LATCH] = 0xFF;
    put32(mem, R2B + 0x0C, 0);
    put32(mem, R2B + 0x10, 0);
    put32(mem, R2B + 0x14, 0);
    mem[QTAB] = 0xFF;
    put16(mem, CNT396, 1);
    mem[BASE0 + 0x18] = 1;
    mem[BASE0 + 0x19] = 5;
    put32(mem, BASE0 + 0xBC, 0);
    mem[CNT39C] = 0;
    put16(mem, T2TAB + 6, 1000);
    put32(mem, T3TAB + 12, 0x0002233Au);
    put16(mem, CNT394, 5);
    mem[SLOT + 0x19] = 0;
    check(sis_cd00(mem, SLOT, R2B, 0, &t) == 1, "f5c ret");
    check(get32(mem, BASE0 + 0xBC) == 1000u &&
          mem[CNT39C] == 0x20 &&
          get32(mem, BASE0 + 0xD4) == 0x0002233Au &&
          mem[BASE0 + 0x70] == 0 && mem[BASE0 + 0x68] == 0 &&
          mem[BASE0 + 0x69] == 0xFF && mem[BASE0 + 0xD8] == 1,
          "f5c award");
}

int main(void)
{
    v_c0();
    v_a0();
    v_r0();
    v_n0();
    v_b0();
    v_b1();
    v_b2();
    v_b3();
    v_b4();
    v_b5();
    v_f0();
    v_f1();
    v_f2();
    v_f3();
    v_f4();
    v_f4b();
    v_f5();
    v_f5b();
    v_f5c();
    if (failures != 0) {
        printf("%d t6g checks failed\n", failures);
        return 1;
    }
    printf("all t6g checks passed\n");
    return 0;
}
