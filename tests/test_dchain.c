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

#define H97E 0x082Au

#define C456 0x0E00u
#define P44A 0x0E04u
#define C458 0x0E20u
#define P44E 0x0E24u
#define C45A 0x0E40u
#define P452 0x0E44u
#define F75E 0x0E60u
#define W45C 0x0E62u
#define REQ970 0x0E64u
#define REQ974 0x0E68u
#define PDISP 0x0D00u
#define SCRX 0x0F00u
#define DCUR 0x0F10u
#define C46X 0x0F20u
#define C4AX 0x0F30u
#define EROW 0x0F60u
#define EBUF 0x0FC0u
#define S43 0x20C14u
#define FL_REQ 3u
#define FL_EMIT 6u
#define FL_PACK 0x19u

static struct sis_13068 make_driver(void)
{
    struct sis_13068 t;
    unsigned int i;

    for (i = 0; i < (unsigned int)sizeof(t); i++)
        ((uint8_t *)&t)[i] = 0;
    t.c456 = C456;
    t.p44a = P44A;
    t.c458 = C458;
    t.p44e = P44E;
    t.c45a = C45A;
    t.p452 = P452;
    t.f75e = F75E;
    t.w45c = W45C;
    t.pub.disp = PDISP;
    t.pub.req970 = REQ970;
    t.pub.req974 = REQ974;
    t.pub.h97e = H97E;
    t.pub.emit.col = EROW - 0x10u;
    t.pub.emit.row = EROW;
    t.pub.emit.buf = EBUF;
    return t;
}

static void dbase(void)
{
    put32(REQ970, 0);
    put32(REQ974, 0);
    mem[F75E] = 0;
    put16(W45C, 0);
    put16(H97E, 0x0040u);
}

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

    memset(mem, 0, sizeof(mem));
    put32(DCUR, 5);
    put32(SLOT + 0x3Eu, DCUR);
    mem[SLOT + 0x1Eu] = 0;
    check(sis_132e0(mem, SLOT) == 0, "E1 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F14ul, "E1 cursor");

    memset(mem, 0, sizeof(mem));
    put32(DCUR, 0x11ul);
    put32(DCUR + 4u, 0xFFFFFFFFul);
    put32(SLOT + 0x3Eu, DCUR);
    put32(C4AX, 0x77ul);
    put32(SLOT + 0x4Au, C4AX);
    mem[SLOT + 0x1Au] = 1;
    put16(SLOT + 0x1Cu, 2);
    check(sis_132e0(mem, SLOT) == 0, "E2 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F30ul, "E2 reload");
    check(get16(SLOT + 0x1Cu) == 1, "E2 count");

    memset(mem, 0, sizeof(mem));
    put32(DCUR, 0x12ul);
    put32(DCUR + 4u, 0xFFFFFFFFul);
    put32(SLOT + 0x3Eu, DCUR);
    put32(C46X, 0x78ul);
    put32(SLOT + 0x46u, C46X);
    mem[SLOT + 0x1Au] = 2;
    put16(SLOT + 0x1Cu, 1);
    check(sis_132e0(mem, SLOT) == 1, "E3 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F20ul, "E3 reload");
    check(get16(SLOT + 0x1Cu) == 0, "E3 count");

    memset(mem, 0, sizeof(mem));
    put32(DCUR, 0x13ul);
    put32(DCUR + 4u, 0xFFFFFFFFul);
    put32(SLOT + 0x3Eu, DCUR);
    put32(C4AX, 0x79ul);
    put32(SLOT + 0x4Au, C4AX);
    mem[SLOT + 0x1Au] = 1;
    put16(SLOT + 0x1Cu, 1);
    check(sis_132e0(mem, SLOT) == 1, "E4 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F30ul, "E4 reload");
    check(get16(SLOT + 0x1Cu) == 0, "E4 count");

    memset(mem, 0, sizeof(mem));
    put32(DCUR, 7);
    put32(DCUR + 4u, 8);
    put32(SLOT + 0x3Eu, DCUR);
    mem[SLOT + 0x1Eu] = 1;
    check(sis_132e0(mem, SLOT) == 0, "E5 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F18ul, "E5 double");

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, sizeof(mem));
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 1;
        mem[SLOT + 0x1Eu] = 1;
        mem[SLOT + 0x1Fu] = 0;
        put32(SLOT, 1);
        put32(SLOT + 4u, 2);
        put32(SLOT + 0x0Cu, 10);
        put32(SLOT + 0x10u, 20);
        mem[SLOT + 0x21u] = 5;
        mem[SLOT + 0x20u] = 4;
        put32(DCUR, 0x77ul);
        put32(SLOT + 0x3Eu, DCUR);
        put32(SLOT + 0x4Eu, 0xA5A5A5A5ul);
        put32(SLOT + 0x42u, 0x5A5A5A5Aul);
        sis_13068(mem, SLOT, &t);
        check(get32(REQ970) == 0x00000F10ul, "R1 plant970");
        check(get32(REQ974) == 0x00000100ul, "R1 plant974");
        check(get32(SLOT + 0x0Cu) == 11, "R1 accum");
        check(get32(SLOT + 0x4Eu) == 0xA5A5A5A5ul, "R1 no pack");
        check(get32(SLOT + 0x42u) == 0x5A5A5A5Aul, "R1 no cur");
        check(get32(SLOT + 0x3Eu) == 0x00000F18ul, "R1 cursor");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, sizeof(mem));
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 2;
        mem[SLOT + 0x1Eu] = 2;
        mem[SLOT + 0x1Fu] = 0;
        mem[SLOT + 0x23u] = 1;
        mem[SLOT + 0x22u] = 0;
        put32(DCUR, 3);
        put32(SLOT + 0x3Eu, DCUR);
        sis_13068(mem, SLOT, &t);
        check(get32(REQ970) == 0x00000F10ul, "R2 plant970");
        check(get32(SLOT + 0x4Eu) == 0x00880094ul, "R2 pack");
        check(get32(SLOT + 0x42u) == 0x00000F10ul, "R2 cur");
        check(get32(SLOT + 0x3Eu) == 0x00000F18ul, "R2 cursor");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, sizeof(mem));
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 1;
        mem[SLOT + 0x1Eu] = 0;
        mem[SLOT + 0x1Fu] = FL_PACK;
        mem[SLOT + 0x21u] = 7;
        mem[SLOT + 0x20u] = 6;
        put32(DCUR, 0x11111111ul);
        put32(DCUR + 4u, 0xFFFFFFFFul);
        put32(SLOT + 0x3Eu, DCUR);
        put32(C4AX, 0x22222222ul);
        put32(SLOT + 0x4Au, C4AX);
        put16(SLOT + 0x1Cu, 1);
        put16(SCRX, 3);
        put16(SCRX + 2u, 7);
        put32(SLOT + 0x36u, SCRX);
        sis_13068(mem, SLOT, &t);
        check(get32(SLOT + 0x3Eu) == 0x00000F30ul, "R3 cursor");
        check(get16(SLOT + 0x1Cu) == 7, "R3 count");
        check(mem[SLOT + 0x1Au] == 0, "R3 mode");
        check(get32(SLOT + 0x36u) == 0x00000F04ul, "R3 script");
        check(get32(SLOT + 0x4Eu) == 0x00880094ul, "R3 pack");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, sizeof(mem));
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 3;
        mem[SLOT + 0x1Eu] = 0;
        mem[SLOT + 0x1Fu] = FL_REQ;
        mem[C456] = 1;
        put32(C4AX, 0x211F2ul);
        put32(C4AX + 4u, 0xFFFFFFFFul);
        put32(P44A, C4AX);
        mem[C458] = 1;
        put32(0x0E30u, 7);
        put32(0x0E34u, 0xFFFFFFFFul);
        put32(P44E, 0x0E30u);
        mem[C45A] = 1;
        put32(0x0E50u, 9);
        put32(0x0E54u, 0xFFFFFFFFul);
        put32(P452, 0x0E50u);
        put16(SCRX, 3);
        put16(SCRX + 2u, 9);
        put32(SLOT + 0x3Au, SCRX);
        sis_13068(mem, SLOT, &t);
        check(mem[C456] == 0x11u, "R4 c456");
        check(get32(P44A) == 0x0002121Eul, "R4 p44a");
        check(mem[C458] == 3, "R4 c458");
        check(get32(P44E) == 0x0002126Eul, "R4 p44e");
        check(mem[C45A] == 3, "R4 c45a");
        check(get32(P452) == 0x000212B2ul, "R4 p452");
        check(mem[SLOT + 0x1Au] == 0, "R4 mode");
        check(get16(SLOT + 0x1Cu) == 9, "R4 count");
        check(get32(SLOT + 0x36u) == 0x00000F04ul, "R4 script");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, sizeof(mem));
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 2;
        mem[SLOT + 0x1Eu] = 0;
        mem[SLOT + 0x1Fu] = FL_PACK;
        mem[SLOT + 0x23u] = 1;
        mem[SLOT + 0x22u] = 0;
        put32(0x0F10u, 0x100ul);
        put32(0x0F20u, 0xE8ul);
        put32(SLOT + 0x3Eu, 0x0F10u);
        put32(SLOT + 0x46u, 0x0F20u);
        sis_13068(mem, SLOT, &t);
        check(get16(W45C) == 0xFEE0u, "R5 fold");
        check(get32(SLOT + 0x42u) == 0x00000F10ul, "R5 cur");
        check(get32(SLOT + 0x3Eu) == 0x00000F14ul, "R5 cursor");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, sizeof(mem));
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 2;
        mem[SLOT + 0x1Eu] = 0;
        mem[SLOT + 0x1Fu] = FL_EMIT;
        mem[SLOT + 0x23u] = 1;
        mem[SLOT + 0x22u] = 0;
        mem[SLOT + 0x25u] = 0x1D;
        mem[EROW + 6u] = 0xFFu;
        put32(DCUR, 5);
        put32(SLOT + 0x3Eu, DCUR);
        sis_13068(mem, SLOT, &t);
        check(mem[SLOT + 0x25u] == 0x1E, "R6 count");
        check(mem[F75E] == 1, "R6 flag");
        check(get32(EBUF) == 0, "R6 buf0");
        check(get32(EBUF + 4u) == 0, "R6 buf1");
        check(get32(EBUF + 8u) == 0, "R6 buf2");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, sizeof(mem));
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 4;
        mem[SLOT + 0x1Eu] = 0;
        mem[SLOT + 0x1Fu] = FL_PACK;
        put16(SLOT + 0x0Cu, 0x30u);
        put16(SLOT + 0x10u, 0x40u);
        put16(SLOT + 0x14u, 0x50u);
        sis_13068(mem, SLOT, &t);
        check(get32(SLOT + 0x3Eu) == 0x00020C14ul, "R7 cursor");
        check(get32(SLOT + 0x42u) == 0x00020C14ul, "R7 cur");
        check(get32(SLOT + 0x4Eu) == 0x009800ACul, "R7 pack");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, sizeof(mem));
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 0;
        mem[SLOT + 0x1Eu] = 0;
        mem[SLOT + 0x1Fu] = FL_PACK;
        put16(SLOT + 0x1Cu, 1);
        put16(SCRX, 1);
        put16(SCRX + 2u, 0);
        put32(SLOT + 0x36u, SCRX);
        put32(C4AX, 5);
        put32(SLOT + 0x4Au, C4AX);
        sis_13068(mem, SLOT, &t);
        check(mem[SLOT + 0x1Au] == 1, "R8 mode");
        check(get32(SLOT + 0x3Eu) == 0x00000F34ul, "R8 cursor");
        check(get32(SLOT + 0x42u) == 0x00000F34ul, "R8 cur");
        check(get32(SLOT + 0x36u) == 0x00000F06ul, "R8 script");
        check(mem[SLOT + 0x20u] == 0, "R8 cnt20");
        check(get16(SLOT + 0x1Cu) == 0, "R8 cnt1c");
        check(mem[SLOT + 0x21u] == 0, "R8 cnt21");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, sizeof(mem));
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 1;
        mem[SLOT + 0x1Eu] = 0;
        mem[SLOT + 0x1Fu] = 0;
        mem[SLOT + 0x18u] = 0;
        put32(SLOT + 0x20u, 0x12345678ul);
        sis_13068(mem, SLOT, &t);
        check(get32(SLOT + 0x20u) == 0x12345678ul, "R10 calm");
        check(mem[SLOT + 0x1Au] == 1, "R10 mode");
    }

    if (failures == 0)
        printf("dchain A/B/C/D ok\n");
    return failures != 0;
}
