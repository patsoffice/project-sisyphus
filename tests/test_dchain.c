/* Host tests for src/dchain.c: the $1BB08 X/Y publish leaf
 * and the $1BBAA slot-loop guard. Fixture layout matches
 * tests/models/dchain_model.py; every expected value below
 * is a model vector from that file.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dchain.h"

#define SLOT 0x0100u
#define G690 0x0200u
#define G692 0x0202u
#define G696 0x0206u
#define G698 0x0208u
#define G69E 0x020Eu
#define G6A0 0x0210u
#define G6A2 0x0212u
#define DISP 0x01F0u
#define THRESH 0x0300u
#define CLASSES 0x0310u
#define LIST 0x0320u
#define LIST2 0x0330u
#define SBASE 0x0400u
#define STATE 0x0500u
#define FLAG 0x0502u
#define COUNT 0x0504u
#define CMP 0x0506u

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

static void put16(uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
}

static uint16_t get16(uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
}

static void put32(uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1u] = (uint8_t)(v >> 16);
    mem[off + 2u] = (uint8_t)(v >> 8);
    mem[off + 3u] = (uint8_t)v;
}

static const struct sis_1bb08 PUB = {
    G690, G692, DISP,
};

static const struct sis_1bbaa GUARD = {
    STATE, FLAG, THRESH, CLASSES, COUNT, CMP, SBASE,
};

#define EFF6 0x0900u
#define REC 0x0920u
#define REC2 0x0940u
#define D62 0x0960u
#define D92 0x0970u
#define LST 0x0980u
#define LO 0x09A0u
#define HI 0x09A2u
#define E1A 0x09B0u
#define ENT 0x0A00u
#define CDISP 0x07F0u
#define G462 0x0820u
#define G466 0x0824u
#define G472 0x0828u
#define H97E 0x082Au
#define STW 0x082Cu
#define G6A4 0x082Eu
#define G6A6 0x0830u
#define PIB 0x0838u
#define PI 0x0840u
#define OUT 0x0860u
#define STP0 0x0888u
#define STP1 0x08A0u
#define NSLOTS 0x08B8u
#define CBASE0 0x0C00u
#define CR2B 0x0C40u
#define CR3B 0x0C80u
#define IDX 0x08C0u
#define C36 0x08C2u
#define C38 0x08C6u
#define C42 0x08CAu
#define C2C 0x08CEu

static uint32_t get32(uint32_t off)
{
    return ((uint32_t)mem[off] << 24) | ((uint32_t)mem[off + 1u] << 16) |
           ((uint32_t)mem[off + 2u] << 8) | mem[off + 3u];
}

static struct sis_17934 make_gprox(void)
{
    struct sis_17934 t;
    struct sis_respawn *r = &t.rsp;
    unsigned int i;

    for (i = 0; i < (unsigned int)sizeof(*r); i++)
        ((uint8_t *)r)[i] = 0;
    r->g462 = G462;
    r->g466 = G466;
    r->g472 = G472;
    r->g690 = CDISP + 0x10u;
    r->g692 = CDISP + 0x12u;
    r->g696 = CDISP + 0x16u;
    r->g698 = CDISP + 0x18u;
    r->h97e = H97E;
    r->state = STW;
    r->pib = PIB;
    r->outb = OUT;
    r->stp0 = STP0;
    r->stp1 = STP1;
    r->g6a2 = CDISP + 0x22u;
    r->g6a4 = G6A4;
    r->g6a6 = G6A6;
    r->c38 = C38;
    r->c42 = C42;
    r->c36 = C36;
    r->c2c = C2C;
    r->m69e = CDISP + 0x1Eu;
    r->idx = IDX;
    r->nslots = NSLOTS;
    r->base0 = CBASE0;
    r->r2b = CR2B;
    r->r3b = CR3B;
    t.disp = CDISP;
    t.eff6 = EFF6;
    t.d62 = D62;
    t.d92 = D92;
    t.lo = LO;
    t.hi = HI;
    t.e1a = E1A;
    return t;
}

static void gbase(void)
{
    put16(LO, 0x0048u);
    put16(HI, 0x00A8u);
    put16(H97E, 0x0080u);
    put16(STW, 4);
    put32(EFF6, REC2);
    put32(EFF6 + 4u, REC);
    put32(PIB, PI);
    put16(PI + 0x18u, 0);
    put32(NSLOTS, 0);
    put32(C36, OUT);
    put32(C38, OUT);
    put32(C42, OUT);
    put32(C2C, OUT);
}

static void glist(uint32_t base, uint32_t off, const uint8_t *bs,
                  unsigned int n)
{
    unsigned int i;

    put32(base + off, LST);
    for (i = 0; i < n; i++)
        mem[LST + i] = bs[i];
    mem[LST + n] = 0xFFu;
}

static void gent(uint32_t base, uint32_t off, const uint8_t *es,
                 unsigned int n)
{
    unsigned int i;

    put32(base + off, ENT);
    for (i = 0; i < n * 4u; i++)
        mem[ENT + i] = es[i];
    mem[ENT + n * 4u] = 0xFFu;
}

static void poke_slot(unsigned int i, uint8_t st, uint8_t mode,
                       uint8_t cls, uint16_t w)
{
    uint32_t s = SBASE + (uint32_t)i * 0xE2u;

    mem[s + 0x18u] = st;
    mem[s + 0x1Au] = mode;
    mem[s + 0x1Bu] = cls;
    put16(s + 0x6Au, w);
}

static void base_fixture(void)
{
    put16(STATE, 1);
    mem[FLAG] = 1;
    mem[THRESH + 1u] = 0xC8u;
    mem[CMP] = 0;
    put32(CLASSES + 4u, LIST);
    mem[LIST] = 0x09u;
    mem[LIST + 1u] = 0x0Au;
    mem[LIST + 2u] = 0xFFu;
    mem[LIST2] = 0xFFu;
    put16(COUNT, 2);
}

int main(void)
{
    memset(mem, 0, sizeof(mem));
    put16(SLOT + 0x0Cu, 0x1234u);
    put16(SLOT + 0x10u, 0xFFECu);
    sis_1bb08(mem, SLOT, &PUB);
    check(get16(G690) == 0x1234u, "B1 g690");
    check(get16(G692) == 0xFFECu, "B1 g692");
    check(get16(G69E) == 0x0004u, "B1 fx");
    check(get16(G6A0) == 0x0004u, "B1 fy");
    check(get16(G696) == 0x0246u, "B1 tx");
    check(get16(G698) == 0xFFFDu, "B1 ty");
    check(get16(G6A2) == 0x0001u, "B1 slope");

    memset(mem, 0, sizeof(mem));
    put16(SLOT + 0x0Cu, 0xFFF7u);
    put16(SLOT + 0x10u, 0x0008u);
    sis_1bb08(mem, SLOT, &PUB);
    check(get16(G69E) == 0x0007u, "B2 fx");
    check(get16(G6A0) == 0x0000u, "B2 fy");
    check(get16(G696) == 0xFFFEu, "B2 tx");
    check(get16(G698) == 0x0001u, "B2 ty");
    check(get16(G6A2) == 0x0000u, "B2 slope");

    memset(mem, 0, sizeof(mem));
    put16(SLOT + 0x0Cu, 0x0007u);
    put16(SLOT + 0x10u, 0x0007u);
    sis_1bb08(mem, SLOT, &PUB);
    check(get16(G6A2) == 0x0001u, "B3 slope tie");
    check(get16(G696) == 0x0000u, "B3 tx");
    check(get16(G698) == 0x0000u, "B3 ty");

    memset(mem, 0, sizeof(mem));
    base_fixture();
    poke_slot(0, 1, 0, 0x09u, 5);
    poke_slot(1, 1, 0, 0x0Bu, 3);
    sis_1bbaa(mem, &GUARD);
    check(mem[FLAG] == 0, "A1 disarm");
    check(mem[SBASE + 0xCBu] == 1, "A1 mark0");
    check(mem[SBASE + 0xE2u + 0xCBu] == 1, "A1 sweep1");

    memset(mem, 0, sizeof(mem));
    base_fixture();
    mem[FLAG] = 0;
    poke_slot(0, 1, 0, 0x09u, 5);
    poke_slot(1, 1, 0, 0x0Au, 3);
    sis_1bbaa(mem, &GUARD);
    check(mem[FLAG] == 0, "A2 flag stays");
    check(mem[SBASE + 0xCBu] == 0, "A2 no mark");

    memset(mem, 0, sizeof(mem));
    base_fixture();
    mem[THRESH + 1u] = 0x00u;
    poke_slot(0, 1, 0, 0x09u, 5);
    sis_1bbaa(mem, &GUARD);
    check(mem[FLAG] == 1, "A3 gated");
    check(mem[SBASE + 0xCBu] == 0, "A3 no mark");

    memset(mem, 0, sizeof(mem));
    base_fixture();
    put32(CLASSES + 4u, LIST2);
    poke_slot(0, 1, 0, 0x09u, 5);
    sis_1bbaa(mem, &GUARD);
    check(mem[FLAG] == 1, "A4 empty list");
    check(mem[SBASE + 0xCBu] == 0, "A4 no mark");

    memset(mem, 0, sizeof(mem));
    base_fixture();
    poke_slot(0, 1, 0, 0x09u, 7);
    poke_slot(1, 1, 0, 0x0Au, 2);
    sis_1bbaa(mem, &GUARD);
    check(mem[FLAG] == 1, "A5 bounds miss");
    check(mem[SBASE + 0xCBu] == 0, "A5 no mark0");
    check(mem[SBASE + 0xE2u + 0xCBu] == 0, "A5 no mark1");

    memset(mem, 0, sizeof(mem));
    base_fixture();
    poke_slot(0, 0, 0, 0x09u, 5);
    poke_slot(1, 1, 3, 0x0Au, 5);
    sis_1bbaa(mem, &GUARD);
    check(mem[FLAG] == 1, "A6 status mode miss");
    check(mem[SBASE + 0xCBu] == 0, "A6 no mark0");
    check(mem[SBASE + 0xE2u + 0xCBu] == 0, "A6 no mark1");

    memset(mem, 0, sizeof(mem));
    base_fixture();
    put16(COUNT, 1);
    poke_slot(0, 1, 0, 0x0Bu, 5);
    poke_slot(1, 1, 0, 0x09u, 5);
    sis_1bbaa(mem, &GUARD);
    check(mem[FLAG] == 1, "A7 count trip");
    check(mem[SBASE + 0xE2u + 0xCBu] == 0, "A7 unscanned");

    {
        static const uint8_t l1[] = {0x06u};
        static const uint8_t e1[] = {0x16u, 0x0Au, 0x06u, 0x00u,
                                     0x16u, 0x0Fu, 0x06u, 0x00u};
        struct sis_17934 t = make_gprox();

        memset(mem, 0, sizeof(mem));
        gbase();
        mem[SLOT + 0x19u] = 0;
        mem[REC + 0x1Bu] = 0x06u;
        put16(REC + 0x20u, 0x0060u);
        glist(D62, 16, l1, 1);
        gent(E1A, 16, e1, 2);
        sis_17934(mem, SLOT, &t);
        check(get32(G462) == 0x000000B4ul, "C1 g462");
        check(get32(G466) == 0x0000007Cul, "C1 g466");
        check(mem[G472] == 0x06u, "C1 g472");
        check(get16(CDISP + 0x10u) == 0x00B4u, "C1 g690");
        check(get16(CDISP + 0x12u) == 0x007Cu, "C1 g692");
    }

    {
        static const uint8_t l1[] = {0x06u};
        static const uint8_t e1[] = {0x10u, 0x10u, 0x09u, 0x00u};
        struct sis_17934 t = make_gprox();

        memset(mem, 0, sizeof(mem));
        gbase();
        mem[SLOT + 0x19u] = 0;
        mem[REC + 0x1Bu] = 0x00u;
        put16(REC + 0x20u, 0x0060u);
        glist(D62, 16, l1, 1);
        gent(E1A, 16, e1, 1);
        sis_17934(mem, SLOT, &t);
        check(get32(G462) == 0x00000084ul, "C2 g462");
        check(get32(G466) == 0x00000084ul, "C2 g466");
        check(mem[G472] == 0x09u, "C2 g472");
    }

    {
        static const uint8_t l1[] = {0x06u};
        static const uint8_t e1[] = {0x10u, 0x10u, 0x06u, 0x00u};
        struct sis_17934 t = make_gprox();

        memset(mem, 0, sizeof(mem));
        gbase();
        mem[SLOT + 0x19u] = 0;
        mem[REC + 0x1Bu] = 0x00u;
        put16(REC + 0x20u, 0x0060u);
        glist(D62, 16, l1, 1);
        gent(E1A, 16, e1, 1);
        sis_17934(mem, SLOT, &t);
        check(get32(G462) == 0x00000084ul, "C3 g462");
        check(get32(G466) == 0x00000084ul, "C3 g466");
        check(mem[G472] == 0x06u, "C3 g472");
    }

    {
        static const uint8_t l1[] = {0x0Cu};
        static const uint8_t e1[] = {0x16u, 0x0Au, 0x0Cu, 0x00u};
        struct sis_17934 t = make_gprox();

        memset(mem, 0, sizeof(mem));
        gbase();
        put16(STW, 1);
        mem[SLOT + 0x19u] = 1;
        mem[REC2 + 0x1Bu] = 0x0Cu;
        put16(REC2 + 0x20u, 0x0060u);
        glist(D92, 4, l1, 1);
        gent(E1A, 4, e1, 1);
        sis_17934(mem, SLOT, &t);
        check(get32(G462) == 0x000000B4ul, "C4 g462");
        check(get32(G466) == 0x00000054ul, "C4 g466");
        check(mem[G472] == 0x0Cu, "C4 g472");
    }

    {
        static const uint8_t l1[] = {0x05u};
        static const uint8_t e1[] = {0x16u, 0x0Au, 0x05u, 0x00u};
        struct sis_17934 t = make_gprox();

        memset(mem, 0, sizeof(mem));
        gbase();
        put16(STW, 0);
        mem[SLOT + 0x19u] = 0;
        mem[REC + 0x1Bu] = 0x05u;
        put16(REC + 0x20u, 0x0060u);
        glist(D62, 0, l1, 1);
        gent(E1A, 0, e1, 1);
        sis_17934(mem, SLOT, &t);
        check(get32(G462) == 0x000000B4ul, "C5 g462");
        check(get32(G466) == 0x00000054ul, "C5 g466");
        check(mem[G472] == 0x05u, "C5 g472");
    }

    {
        static const uint8_t l1[] = {0x09u};
        static const uint8_t e1[] = {0x16u, 0x0Au, 0x09u, 0x00u};
        struct sis_17934 t = make_gprox();

        memset(mem, 0, sizeof(mem));
        gbase();
        put16(STW, 2);
        mem[SLOT + 0x19u] = 0;
        mem[REC + 0x1Bu] = 0x09u;
        put16(REC + 0x20u, 0x0060u);
        glist(D62, 8, l1, 1);
        gent(E1A, 8, e1, 1);
        sis_17934(mem, SLOT, &t);
        check(get32(G462) == 0x000000B4ul, "C6 g462");
        check(get32(G466) == 0x00000054ul, "C6 g466");
        check(mem[G472] == 0x09u, "C6 g472");
    }

    if (failures == 0)
        printf("dchain A/B/C ok\n");
    return failures != 0;
}
