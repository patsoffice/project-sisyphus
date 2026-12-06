/* Host parity tests for src/extents.c. Fixture bytes and expected
 * extents come from the independent Python model; only the
 * non-pointer-chasing paths are covered here (types 0, 1, 2, ',',
 * '*', 0xF), since chasing paths need live ROM addresses. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "extents.h"

static int failures = 0;

/* One-entry pointer table plus records. */
static uint8_t R1[48];
static uint8_t R2[48];
static uint8_t R3[48];
static uint8_t R4[48];
static uint8_t W1[16];
static const uint8_t *T1[1];
static const uint8_t *T2[1];
static const uint8_t *TF[2];

static void put16(uint8_t *b, unsigned int off, uint16_t v)
{
    b[off] = (uint8_t)(v >> 8);
    b[off + 1] = (uint8_t)(v & 0xFFu);
}

static void check(const char *label, uint8_t type, uint8_t index,
                  const int16_t want[6])
{
    struct sis_extent_head rec;
    struct sis_ext_tables t;
    int i;

    memset(&rec, 0xAA, sizeof rec);
    memset(&t, 0, sizeof t);
    t.eff6 = T1;
    t.effe = T2;
    t.f0ba = TF;
    t.w098c = W1;
    rec.type = type;
    rec.index = index;
    sis_extents(&rec, &t);
    for (i = 0; i < 6; i++) {
        if (rec.v[i] != want[i]) {
            printf("FAIL %s: v[%d]=%d want %d\n", label, i,
                   rec.v[i], want[i]);
            failures++;
            return;
        }
    }
    printf("ok %s\n", label);
}

int main(void)
{
    static const int16_t exp1[6] = {13, 29, 5, 19, 35, 11};
    static const int16_t exp2[6] = {5, 13, 3, 11, 19, 9};
    static const int16_t expF[6] = {0, 4, 6, 8, 12, 10};
    static const int16_t expF2[6] = {4, 8, 6, 4, 8, 6};
    static const int16_t expS[6] = {3, 5, 4, 3, 5, 4};
    static const int16_t exp0[6] = {0x7FFF, 0x7FFF, 0x7FFF,
                                    0x7FFF, 0x7FFF, 0x7FFF};
    static const int16_t expC[6] = {0, 0, 0, 0, 0, 0};

    memset(R1, 0, sizeof R1);
    memset(R2, 0, sizeof R2);
    memset(R3, 0, sizeof R3);
    memset(R4, 0, sizeof R4);
    R4[0x1A] = 2;
    put16(R4, 0x0C, 0x0004);
    put16(R4, 0x10, 0x0008);
    put16(R4, 0x14, 0x0006);
    TF[1] = R4;
    memset(W1, 0, sizeof W1);
    put16(R1, 0x0C, 0x0010);
    put16(R1, 0x10, 0x0020);
    put16(R1, 0x14, 0x0004);
    put16(R2, 0x0C, 0x0008);
    put16(R2, 0x10, 0x0010);
    put16(R2, 0x14, 0x0002);
    put16(R3, 0x0C, 0x0004);
    put16(R3, 0x10, 0x0008);
    put16(R3, 0x14, 0x0006);
    W1[0] = 0x00;
    W1[1] = 0x03;
    W1[2] = 0x00;
    W1[3] = 0x05;
    W1[4] = 0x00;
    W1[5] = 0x0C;
    T1[0] = R1;
    T2[0] = R2;
    TF[0] = R3;

    check("type-0", 0, 0, exp0);
    check("type-1", 1, 0, exp1);
    check("type-2", 2, 0, exp2);
    check("type-comma", ',', 0, expC);
    check("type-star", '*', 0, expS);
    check("type-F", 0x0F, 0, expF);
    check("type-F-eq2", 0x0F, 1, expF2);

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all extents tests pass\n");
    return 0;
}
