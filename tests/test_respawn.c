/* Host tests for src/respawn.c: the $25FC2 respawn chain.
 * Fixture layout matches tests/models/respawn_model.py, and every
 * expected value below is a model vector from that file.
 * Sound ids are observed through the latch byte, reset to
 * $FF before each run. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "respawn.h"

#define SLOT 0x100u
#define ANIM0 0x1100u
#define BASE0 0x0800u
#define Q3BC 0x1300u
#define T1E2 0x1320u
#define G462 0x1340u
#define G466 0x1344u
#define G472 0x1348u
#define G690 0x1350u
#define G692 0x1352u
#define G694 0x1354u
#define G696 0x1356u
#define G698 0x1358u
#define H97E 0x135Au
#define S394 0x0A00u
#define IDX 0x135Eu
#define TABE 0x1360u
#define C38 (E1C28 + 0x10u)
#define C42 (E1C28 + 0x1Au)
#define C36 (E1C28 + 0x0Eu)
#define C2C (E1C28 + 0x04u)
#define WIN 0x1700u
#define DISPZ 0x1C20u
#define NSL 0x1AA2u
#define D3F4 0x1380u
#define D3FC 0x1390u
#define DISP 0x13A0u
#define EXTB 0x1400u
#define E1C28 0x1500u
#define T65A 0x1560u
#define ED0A 0x1600u
#define EB3A 0x1620u
#define ED36 0x1640u
#define ED62 0x1660u
#define T76E 0x1680u
#define STP0 0x16A0u
#define STP1 0x16ACu
#define PIB 0x16C0u
#define WIN 0x1700u
#define R2B 0x1800u
#define R3B 0x1900u
#define KQ 0x1A00u
#define KT1 0x1A20u
#define KCNT 0x1A40u
#define KACC 0x1A42u
#define KT2 0x1A44u
#define KT3 0x1A60u
#define KBASE 0x1A80u
#define LVL 0x1AA0u
#define NSL 0x1AA2u
#define G6A2 0x1AB0u
#define G6A4 0x1AC2u
#define G6A6 0x1AC4u
#define M69E 0x1AC6u
#define DIS 0x70u
#define LATCH 0x71u
#define ROM0 0x600u
#define TREQ 0x900u
#define TRECC 0x980u
#define TRECT 0x940u
#define RSTATE 0x0A00u
#define RFLAGS 0x0A02u
#define RTIMER 0x0A04u
#define RREC 0x0B00u
#define RSTAB 0x0E00u

#define MEMSZ 0x4000u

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

static void base_scr(struct sis_script *l)
{
    memset(l, 0, sizeof *l);
    l->dis = DIS;
    l->latch = LATCH;
    l->rom0 = ROM0;
    l->base = BASE0;
    l->nslots = NSL;
    l->stab = 0x1500u;
    l->rec.req = TREQ;
    l->rec.cnt = TRECC;
    l->rec.q = TREQ;
    l->rec.t1 = TRECT;
}

static void base_respawn(struct sis_respawn *t)
{
    memset(t, 0, sizeof *t);
    t->anim0 = ANIM0;
    t->scr062 = 0x1B00u;
    t->scr_fd2 = 0x1B10u;
    t->scr_faa = 0x1B20u;
    t->scr_fb6 = 0x1B30u;
    t->scr_15f = 0x1B40u;
    t->base0 = BASE0;
    t->q3bc = Q3BC;
    t->t1e2 = T1E2;
    t->dis = DIS;
    t->latch = LATCH;
    t->g462 = G462;
    t->g466 = G466;
    t->g472 = G472;
    t->tab1e = TABE;
    t->d3f4 = D3F4;
    t->d3fc = D3FC;
    t->disp = DISP;
    t->g690 = G690;
    t->g692 = G692;
    t->g694 = G694;
    t->g696 = G696;
    t->g698 = G698;
    t->h97e = H97E;
    t->state = RSTATE;
    t->win = WIN;
    t->extb = EXTB;
    t->t65a = T65A;
    t->ed0a = ED0A;
    t->eb3a = EB3A;
    t->ed36 = ED36;
    t->ed62 = ED62;
    t->t76e = T76E;
    t->stp0 = STP0;
    t->stp1 = STP1;
    t->outb = E1C28;
    t->pib = PIB;
    t->g6a2 = G6A2;
    t->g6a4 = G6A4;
    t->g6a6 = G6A6;
    t->c38 = C38;
    t->c42 = C42;
    t->c36 = C36;
    t->c2c = C2C;
    t->m69e = M69E;
    t->idx = IDX;
    t->r2b = R2B;
    t->r3b = R3B;
    t->nslots = NSL;
    t->kill.q = KQ;
    t->kill.t1 = KT1;
    t->kill.cnt = KCNT;
    t->kill.accflag = KACC;
    t->kill.t2 = KT2;
    t->kill.t3 = KT3;
    t->kill.base = KBASE;
    t->req.state = RSTATE;
    t->req.flags = RFLAGS;
    t->req.timer = RTIMER;
    t->req.rec = RREC;
    t->req.rstab = RSTAB;
    t->req.scr0b = 0x1D766u;
    t->req.scr0d = 0x1D7ACu;
    base_scr(&t->req.script);
    t->req.sp3.lvl = LVL;
}

static void fresh(void)
{
    memset(mem, 0, sizeof mem);
    mem[LATCH] = 0xFF;
}

/* Proximity returns across the three tables, then a miss. */
static void v_prox(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    put16(mem, NSL, 1);
    mem[BASE0 + 0x18] = 1;
    put16(mem, BASE0 + 0x0C, 0x0010);
    put16(mem, BASE0 + 0x10, 0x0020);
    check(sis_rprox(mem, SLOT + 0xE2, 0x10, 0x20, 0x180, &t) == 1,
          "p0 one");
    check(get32(mem, IDX) == 0, "p0 idx");

    fresh();
    base_respawn(&t);
    mem[R2B + 0x18] = 1;
    put16(mem, R2B + 0x0C, 0x0030);
    put16(mem, R2B + 0x10, 0x0040);
    check(sis_rprox(mem, SLOT, 0x30, 0x40, 0x180, &t) == 2,
          "p0b two");

    fresh();
    base_respawn(&t);
    mem[R3B + 2 * 0x60 + 0x18] = 1;
    put16(mem, R3B + 2 * 0x60 + 0x0C, 0x0050);
    put16(mem, R3B + 2 * 0x60 + 0x10, 0x0060);
    check(sis_rprox(mem, SLOT, 0x50, 0x60, 0x180, &t) == 4,
          "p0c four");

    fresh();
    base_respawn(&t);
    check(sis_rprox(mem, SLOT, 0x10, 0x20, 0x180, &t) == 0,
          "p0d none");
}

/* Spawn sub-op plants. */
static void v_spawn(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 6;
    sis_rspawn(mem, SLOT, 2, &t);
    check(mem[SLOT + 0x18] == 3, "s0 live");
    check(mem[LATCH] == 0x38, "s0 sfx");
    check(get32(mem, SLOT + 0x5A) == ANIM0, "s0 ptr");
    check(mem[SLOT + 0x1A] == 2, "s0 mode");

    fresh();
    base_respawn(&t);
    sis_rspawn(mem, SLOT, 9, &t);
    check(get32(mem, SLOT + 0x5A) == 0x1B00u, "s1 ptr");
    check(mem[SLOT + 0x1A] == 9, "s1 mode");
}

/* Full level-entry setup through the table search. */
static void setup_base(struct sis_respawn *t)
{
    put16(mem, RSTATE, 0);
    put32(mem, TABE, 0x1600);
    mem[0x1600] = 2;
    mem[0x1601] = 3;
    mem[0x1602] = 7;
    mem[0x1603] = 0;
    mem[0x1604] = 0xFF;
    mem[SLOT + 0x1D] = 7;
    put16(mem, SLOT + 0x32, 2);
    put16(mem, SLOT + 0x34, 3);
    put16(mem, C38, 0x0010);
    put16(mem, C42, 0x0004);
    put16(mem, C36, 0x0020);
    put16(mem, M69E, 0x0002);
    put16(mem, M69E + 2, 0x0003);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    put32(mem, 0x1C00 + 0x0C, 0);
    mem[D3F4] = 0x02;
    base_respawn(t);
}

static void v_setup(void)
{
    struct sis_respawn t;

    fresh();
    setup_base(&t);
    sis_rsetup(mem, SLOT, &t);
    check(get32(mem, SLOT + 0x0C) == 0x00140000u, "t0 x");
    check(get32(mem, SLOT + 0x10) == 0x001C0000u, "t0 y");
    check(mem[SLOT + 0x1B] == 7, "t0 cls");
    check(get32(mem, SLOT + 0x14) == 0x000D0000u, "t0 gnd");
    check(get16(mem, SLOT + 0x74) == 0x1000u, "t0 w74");
    check(mem[LATCH] == 0xFF, "t0 quiet");
}

/* Player anim: mid under the line plants FAA, over the
 * line with a safe velocity runs spawn 2. */
static void v_anim(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[BASE0 + 0x1A] = 3;
    put16(mem, RSTATE, 0);
    sis_ranim(mem, BASE0, 5, &t);
    check(mem[BASE0 + 0x1A] == 1, "a0 mode");
    check(get32(mem, BASE0 + 0x5A) == 0x1B20u, "a0 ptr");
    check(mem[LATCH] == 0x39, "a0 sfx");

    fresh();
    base_respawn(&t);
    mem[BASE0 + 0x1A] = 1;
    mem[BASE0 + 0x56] = 0x10;
    mem[BASE0 + 0x57] = 0x30;
    put16(mem, BASE0 + 0x20, 0);
    put16(mem, RSTATE, 0);
    sis_ranim(mem, BASE0, 0, &t);
    check(mem[BASE0 + 0x1A] == 2, "a0b mode");
    check(mem[LATCH] == 0x38, "a0b sfx");
}

/* Player anim with wild velocity runs the full setup. */
static void v_anim_wild(void)
{
    struct sis_respawn t;

    fresh();
    setup_base(&t);
    mem[BASE0 + 0x1A] = 1;
    mem[BASE0 + 0x19] = 7;
    mem[BASE0 + 0x56] = 0x10;
    mem[BASE0 + 0x57] = 0x30;
    put16(mem, BASE0 + 0x20, 0x0100);
    sis_ranim(mem, BASE0, 0, &t);
    check(mem[BASE0 + 0x57] == 100, "a0c v57");
    check(mem[BASE0 + 0x1A] == 4, "a0c mode");
    check(get16(mem, BASE0 + 0xD2) == 1, "a0c d2");
    check(mem[LATCH] == 0x3D, "a0c last");
}

/* Foreign slot with a big step kills and respawns. */
static void v_anim_kill(void)
{
    struct sis_respawn t;
    uint32_t q = BASE0 + 0x100;

    fresh();
    base_respawn(&t);
    mem[q + 0x1A] = 3;
    mem[q + 0x19] = 9;
    mem[KQ] = 0xFF;
    sis_ranim(mem, q, 0x20, &t);
    check(mem[q + 0x1A] == 2, "a1 mode");
    check(mem[q + 0x18] == 2, "a1 dead");
    check(mem[LATCH] == 0x38, "a1 last");
}

/* Step counter inside the window advances the pointer. */
static void v_step_counter(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 2;
    put32(mem, SLOT + 0x5A, ANIM0 + 0x28);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    put32(mem, SLOT + 0x62, 0x100);
    mem[SLOT + 0x66] = 0;
    sis_rstep(mem, SLOT, &t);
    check(mem[SLOT + 0x66] == 0, "r0 cnt");
    check(get32(mem, SLOT + 0x62) == 0x104u, "r0 ptr");
    check(get32(mem, SLOT + 0x5A) == ANIM0 + 0x2Cu, "r0 adv");
}

/* Frame 9 plants the 0x15F script with sound. */
static void v_step_frame9(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 2;
    put32(mem, SLOT + 0x5A, ANIM0 + 0x20);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x20] = 0;
    sis_rstep(mem, SLOT, &t);
    check(get32(mem, SLOT + 0x62) == 0x1B40u, "r1 tab");
    check(mem[SLOT + 0x66] == 0 && mem[SLOT + 0x67] == 1,
          "r1 f67");
    check(mem[LATCH] == 0x5F, "r1 sfx");
}

/* End of script replants by mode and counter byte. */
static void v_step_replant(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 1;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x56] = 5;
    sis_rstep(mem, SLOT, &t);
    check(get32(mem, SLOT + 0x5A) == 0x1B30u, "r2 ptr");
    check(mem[SLOT + 0x5F] == 0 && mem[SLOT + 0x60] == 2,
          "r2 mode");

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 2;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x56] = 0;
    sis_rstep(mem, SLOT, &t);
    check(get32(mem, SLOT + 0x5A) == 0x1B10u, "r3 ptr");
    check(mem[SLOT + 0x56] == 1, "r3 flv");
}

/* Counter-1 death and the bank-2 unqueue. */
static void v_step_death(void)
{
    struct sis_respawn t;
    uint32_t q = BASE0 + 0x100;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 2;
    mem[SLOT + 0x19] = 7;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x56] = 1;
    put16(mem, RSTATE, 3);
    sis_rstep(mem, SLOT, &t);
    check(mem[SLOT + 0x1A] == 2, "r4 mode");
    check(mem[LATCH] == 0x38, "r4 last");

    fresh();
    base_respawn(&t);
    mem[q + 0x1A] = 2;
    mem[q + 0x19] = 5;
    mem[q + 0x18] = 2;
    put32(mem, q + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[q + 0x5F] = 0;
    mem[q + 0x60] = 1;
    mem[q + 0x56] = 2;
    put16(mem, RSTATE, 0);
    mem[Q3BC] = 0;
    mem[Q3BC + 1] = 0xFF;
    put32(mem, T1E2, 0x1400);
    mem[0x1400] = 2;
    mem[0x1401] = 5;
    sis_rstep(mem, q, &t);
    check(mem[Q3BC] == 0xFF && mem[0x1400] == 0, "r5 q");
    check(mem[q + 0x18] == 0, "r5 live");
}

/* Other modes ride the 0x65 respawn into setup. */
static void v_step_other(void)
{
    struct sis_respawn t;

    fresh();
    setup_base(&t);
    mem[SLOT + 0x1A] = 7;
    mem[SLOT + 0x19] = 7;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    sis_rstep(mem, SLOT, &t);
    check(mem[SLOT + 0x57] == 0x65, "r6 flv");
    check(mem[SLOT + 0x1A] == 4, "r6 mode");
}

/* Backward scan plants from the tail. */
static void v_find_back(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    put32(mem, TABE, 0x1600);
    mem[0x1600] = 4;
    mem[0x1601] = 5;
    mem[0x1602] = 9;
    mem[0x1603] = 0;
    mem[0x1604] = 0x10;
    mem[0x1605] = 0x10;
    mem[0x1606] = 7;
    mem[0x1607] = 0;
    mem[0x1608] = 0xFF;
    mem[SLOT + 0x1D] = 8;
    put16(mem, SLOT + 0x32, 2);
    put16(mem, SLOT + 0x34, 3);
    mem[BASE0 + 0x18] = 1;
    put16(mem, BASE0 + 0x0C, 0x0024);
    put16(mem, BASE0 + 0x10, 0x002C);
    put16(mem, NSL, 1);
    sis_rfind(mem, SLOT, &t);
    check(get32(mem, G462) == 0x84u, "f0 x");
    check(get32(mem, G466) == 0x84u, "f0 y");
    check(mem[G472] == 7, "f0 cls");
}

/* Extent rebuild: zero fill and const fill. */
static void v_caba(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    put16(mem, G696, 0);
    put16(mem, G698, 0x14);
    put16(mem, EB3A, 0x0020);
    mem[ED0A + 0x15] = 2;
    mem[ED0A + 0x41] = 0;
    put32(mem, WIN, 0);
    put16(mem, T65A, 0);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    sis_rcaba(mem, &t);
    check(get16(mem, E1C28) == 0 && get16(mem, E1C28 + 30) == 0,
          "g0 w0");

    fresh();
    base_respawn(&t);
    put16(mem, G696, 0);
    put16(mem, G698, 0x14);
    put16(mem, EB3A, 0x0020);
    mem[ED0A + 0x15] = 2;
    mem[ED0A + 0x41] = 0;
    put32(mem, WIN + 0x20, 0x12345678);
    put16(mem, T65A + 0x678, 0xF123);
    put16(mem, EXTB, 0x0100);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    sis_rcaba(mem, &t);
    check(get16(mem, E1C28) == 0xE3u, "g0b w0");
    check(get16(mem, E1C28 + 30) == 0xE3u, "g0b w30");
}

/* Publish with and without the scroll move. */
static void v_publish(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    t.disp = DISPZ;
    put16(mem, SLOT + 0x0C, 0x0018);
    put16(mem, SLOT + 0x10, 0x0028);
    put16(mem, SLOT + 0x14, 0x0038);
    put16(mem, G696, 5);
    put16(mem, G698, 7);
    sis_rbab2(mem, SLOT, &t);
    check(get16(mem, G690) == 0x18u && get16(mem, G692) == 0x28u,
          "b0a pub");
    check(get16(mem, DISPZ + 0x16) == 3, "b0a idx");
    check(get16(mem, G696) == 5, "b0a calm");

    fresh();
    base_respawn(&t);
    t.disp = G696 - 0x16u;
    put16(mem, SLOT + 0x0C, 0x0018);
    put16(mem, SLOT + 0x10, 0x0028);
    put16(mem, SLOT + 0x14, 0x0038);
    put16(mem, G696, 0x14);
    put16(mem, G698, 0x14);
    put16(mem, EB3A, 0x0020);
    mem[ED0A + 0x15] = 2;
    mem[ED0A + 0x41] = 0;
    put32(mem, WIN, 0);
    put16(mem, T65A, 0);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    sis_rbab2(mem, SLOT, &t);
    check(get16(mem, G696) == 3, "b0b scroll");
    check(get16(mem, E1C28) == 0 && get16(mem, E1C28 + 6) == 0,
          "b0b out");
}

/* Scroll pack, history shift, and the slice bump. */
static void v_scroll(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    t.disp = DISPZ;
    put16(mem, SLOT + 0x14, 0x0010);
    mem[SLOT + 0x58] = 0;
    put32(mem, SLOT, 0);
    put16(mem, G690, 0x0100);
    put16(mem, G692, 0x0200);
    put16(mem, H97E, 0x0040);
    put32(mem, SLOT + 0x1E, 0x11111111u);
    put32(mem, SLOT + 0x22, 0x22222222u);
    put32(mem, SLOT + 0x26, 0x33333333u);
    sis_rscroll(mem, SLOT, 0, &t);
    check(get16(mem, G696) == 0 && get16(mem, G698) == 0,
          "sc0 same");
    check(get32(mem, SLOT + 0x1E) == 0x008800A4u, "sc0 new");
    check(get32(mem, SLOT + 0x22) == 0x11111111u &&
          get32(mem, SLOT + 0x26) == 0x22222222u, "sc0 shift");

    fresh();
    base_respawn(&t);
    t.disp = DISPZ;
    put16(mem, SLOT + 0x0C, 0x0001);
    put16(mem, SLOT + 0x14, 0x0010);
    mem[SLOT + 0x58] = 0x30;
    put32(mem, SLOT, 0x00005000u);
    put16(mem, H97E, 0x0040);
    put32(mem, SLOT + 0x1E, 0x11111111u);
    put32(mem, SLOT + 0x22, 0x22222222u);
    put32(mem, SLOT + 0x26, 0x33333333u);
    sis_rscroll(mem, SLOT, 0, &t);
    check(get32(mem, SLOT + 0x1E) == 0x008700A6u, "sc0b new");
}

/* Windrose tables and the ground query both ways. */
static void v_wind_ground(void)
{
    struct sis_respawn t;
    unsigned int i;
    static const uint8_t d4[8] = { 2, 2, 0, 0xFE, 0xFC, 0xFE, 0, 4 };
    static const uint8_t d5[8] = { 2, 0xFE, 0xFC, 0xFE, 0, 2, 4, 0 };

    fresh();
    base_respawn(&t);
    for (i = 0; i < 8; i++) {
        mem[D3F4 + i] = d4[i];
        mem[D3FC + i] = d5[i];
    }
    sis_windrose(mem + SLOT, (const int8_t *)(mem + D3F4),
                 (const int8_t *)(mem + D3FC));
    check(get16(mem, SLOT + 0x74) == 0x1000u, "w0 a");
    check(get16(mem, SLOT + 0x84) == 0x1000u, "w0 b");
    check(get16(mem, SLOT + 0x74 + 14) == 0x2000u &&
          get16(mem, SLOT + 0x94) == 0 && mem[SLOT + 0xCA] == 0,
          "w0 z");

    fresh();
    base_respawn(&t);
    put16(mem, G6A2, 0);
    put16(mem, C38, 0x0010);
    put16(mem, C42, 0x0004);
    put16(mem, C36, 0x0020);
    put16(mem, M69E, 0x0002);
    put16(mem, M69E + 2, 0x0003);
    check(sis_rground(mem, 0, &t) == 0x000D0000, "h0 ret");
    check(get16(mem, G6A4) == 12, "h0 g4");
    check(get16(mem, G6A6) == 16, "h0 g6");

    fresh();
    base_respawn(&t);
    put16(mem, G6A2, 1);
    put16(mem, C36, 0x0020);
    put16(mem, C2C, 0x0008);
    put16(mem, C42, 0x0004);
    put16(mem, M69E, 0x0002);
    put16(mem, M69E + 2, 0x0003);
    check(sis_rground(mem, 0, &t) == 0x000B8000, "h0b ret");

    fresh();
    base_respawn(&t);
    put16(mem, G696, 0);
    put16(mem, G698, 0x14);
    put16(mem, EB3A, 0x0020);
    mem[ED0A + 0x15] = 2;
    mem[ED0A + 0x41] = 0;
    put32(mem, WIN, 0);
    put16(mem, T65A, 0);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    put16(mem, M69E, 0x0002);
    put16(mem, M69E + 2, 0x0003);
    check(sis_rground(mem, 1, &t) == 0, "h0c ret");
    check(get16(mem, E1C28) == 0, "h0c out");
}

/* Scatter fixtures: the atl scratch cells from
 * tests/models/atl_model.py. The palette and queue live
 * in RAM, so the tests stage them in the work image like
 * any table. Every expected value below is a model vector
 * from that file. */
#define A_AREC 0x2100u
#define A_PAL 0x2200u
#define A_PTAB0 0x2300u
#define A_PTAB1 0x2360u
#define A_RANDST 0x2400u
#define A_QTAB 0x2420u
#define A_QEND 0x243Cu
#define A_BTAB 0x2440u
#define A_SPAWN 0x2480u
#define A_SEND 0x2580u
#define A_SCR 0x2600u
#define A_COUNT 0x2B43u

static void atl_scat_init(struct sis_18cd2 *t)
{
    memset(t, 0, sizeof *t);
    t->randst = A_RANDST;
    t->arec = A_AREC;
    t->pal = A_PAL;
    t->ptab0 = A_PTAB0;
    t->ptab1 = A_PTAB1;
    t->count = A_COUNT;
    t->spawn.scratch = A_SCR;
    t->spawn.q = A_QTAB;
    t->spawn.qend = A_QEND;
    t->spawn.spawn = A_SPAWN;
    t->spawn.send = A_SEND;
    t->spawn.btab = A_BTAB;
}

/* PRNG scatter plus the queue/table drop arms. */
static void v_scatter(void)
{
    struct sis_18cd2 t;
    unsigned int i;

    /* S0: count-2 explicit-flavor scatter. */
    fresh();
    atl_scat_init(&t);
    put16(mem, A_RANDST, 0x1234);
    sis_18cd2(mem, 2, 5, &t);
    check(mem[A_COUNT] == 2, "s0 count");
    check(get16(mem, 0x2100) == 0x0BD0u, "s0 rec0 x");
    check(get16(mem, 0x2102) == 0x0920u, "s0 rec0 y");
    check(get16(mem, 0x2108) == 0x2800u, "s0 rec0 dir");
    check(get16(mem, 0x210A) == 0x1030u, "s0 rec1 x");
    check(get16(mem, 0x210C) == 0x0460u, "s0 rec1 y");
    check(get16(mem, 0x2112) == 0x2800u, "s0 rec1 dir");

    /* S1: flavor -1 rebuilds the palette and rolls
     * rand(8) directions. */
    fresh();
    atl_scat_init(&t);
    put16(mem, A_RANDST, 0x1234);
    put16(mem, A_PTAB0, 0x1111);
    put16(mem, A_PTAB0 + 2, 0x2222);
    put16(mem, A_PTAB0 + 4, 0x3333);
    put16(mem, A_PTAB1, 0x4444);
    put16(mem, A_PTAB1 + 2, 0x5555);
    put16(mem, A_PTAB1 + 4, 0x6666);
    sis_18cd2(mem, 1, -1, &t);
    check(mem[A_COUNT] == 1, "s1 count");
    check(get16(mem, 0x2200) == 0xAFFFu &&
          get16(mem, 0x2202) == 0xCFC0u, "s1 pal0");

    /* S2: negative flavor other than -1 rolls rand(2)
     * directions and leaves the palette alone. */
    fresh();
    atl_scat_init(&t);
    put16(mem, A_RANDST, 0x1234);
    sis_18cd2(mem, 1, -2, &t);
    check(get16(mem, A_PAL) == 0, "s2 pal");
    check(mem[A_COUNT] == 1, "s2 count");

    /* S3: zero count plants nothing. */
    fresh();
    atl_scat_init(&t);
    put16(mem, A_RANDST, 0x1234);
    sis_18cd2(mem, 0, 5, &t);
    check(mem[A_COUNT] == 0, "s3 count");
    check(get32(mem, 0x2100) == 0, "s3 untouched");

    /* E1: full queue drops the spawn. */
    fresh();
    atl_scat_init(&t);
    for (i = 0; i < 0x1C; i++)
        mem[A_QTAB + i] = 1;
    sis_spawnrec(mem, 0x2C, 7, &t.spawn);
    check(mem[A_SPAWN] == 0, "e1 kept");

    /* E2: full table drops the spawn; the stride leaves
     * a tail past the last record. */
    fresh();
    atl_scat_init(&t);
    mem[A_QTAB] = 0xFF;
    for (i = 0; i < 0x100; i++)
        mem[A_SPAWN + i] = 1;
    sis_spawnrec(mem, 0x2C, 7, &t.spawn);
    check(mem[A_QTAB] == 0xFF, "e2 kept");
}

int main(void)
{
    v_prox();
    v_spawn();
    v_setup();
    v_anim();
    v_anim_wild();
    v_anim_kill();
    v_step_counter();
    v_step_frame9();
    v_step_replant();
    v_step_death();
    v_step_other();
    v_find_back();
    v_caba();
    v_publish();
    v_scroll();
    v_wind_ground();
    v_scatter();
    if (failures == 0)
        printf("all respawn checks passed\n");
    return failures != 0;
}
