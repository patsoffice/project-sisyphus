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

    if (failures == 0)
        printf("dchain A/B ok\n");
    return failures != 0;
}
