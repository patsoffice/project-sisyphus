/* Host tests for src/slots.c. Scratch buffers stand in for the
 * work-RAM tables; the test checks counts, strides, indices, and
 * the marble extras. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "slots.h"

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

static void check_bank(const char *label, const uint8_t *base,
                       unsigned int count, unsigned int stride, int marble)
{
    unsigned int i;

    for (i = 0; i < count; ++i) {
        const uint8_t *p = base + i * stride;
        unsigned int k;

        if (p[0x19] != (uint8_t)i) {
            printf("FAIL %s slot %u: index %u\n", label, i, p[0x19]);
            failures++;
        }
        if (p[0x18] != 0) {
            printf("FAIL %s slot %u: status %u\n", label, i, p[0x18]);
            failures++;
        }
        if (marble) {
            for (k = 0; k < 4; ++k) {
                if (p[0x0C + k] != 0 || p[0x10 + k] != 0) {
                    printf("FAIL %s slot %u: long not zero\n",
                           label, i);
                    failures++;
                }
            }
            if (p[0x1F] != 0) {
                printf("FAIL %s slot %u: flag %u\n", label, i, p[0x1F]);
                failures++;
            }
        }
    }
    printf("ok %s\n", label);
}

int main(void)
{
    static uint8_t plain[4 * 0x38];
    static uint8_t marble[3 * 0x56];
    static const struct sis_slot_bank banks[] = {
        {plain, 4, 0x38, 0},
        {marble, 3, 0x56, 1},
    };

    memset(plain, 0xAA, sizeof plain);
    memset(marble, 0xAA, sizeof marble);
    sis_stamp_slots(banks, 2);
    check_bank("plain", plain, 4, 0x38, 0);
    check_bank("marble", marble, 3, 0x56, 1);

    {
        /* +0x36 clear: tile coords from the position longs,
         * ground from +0x14, mode from +0x1B. A set +0x36
         * leaves the work fields alone. */
        static uint8_t slot[0x100];
        static uint8_t held[0x100];

        memset(slot, 0, sizeof slot);
        put32(slot, 0x0C, 0x00140000u);
        put32(slot, 0x10, 0x00240000u);
        put32(slot, 0x14, 0xDEADBEEFu);
        slot[0x1B] = 7;
        sis_syncpos(slot);
        check(slot[0x32] == 0x00 && slot[0x33] == 0x02,
              "syncpos tile x");
        check(slot[0x34] == 0x00 && slot[0x35] == 0x04,
              "syncpos tile y");
        check(get32(slot, 0x2A) == 0xDEADBEEFu,
              "syncpos ground");
        check(slot[0x1D] == 7, "syncpos mode");
        memcpy(held, slot, sizeof held);
        slot[0x36] = 1;
        slot[0x1B] = 9;
        put32(slot, 0x0C, 0x00900000u);
        sis_syncpos(slot);
        check(memcmp(held + 0x1D, slot + 0x1D, 1) == 0 &&
              memcmp(held + 0x2A, slot + 0x2A, 4) == 0 &&
              memcmp(held + 0x32, slot + 0x32, 4) == 0,
              "syncpos guarded");
    }
    {
        /* Nearest record wins; ties keep the earliest; a -1
         * in either leading byte ends the scan. Distances:
         * A 220, B 338, C 22, E 22 (tie), D 338. */
        static uint8_t mem[0x100];
        static uint8_t slot[0x100];
        static const uint8_t rec[6][6] = {
            { 10, 10, 0, 0, 0, 0 },
            { 3, 20, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 20, 3, 0, 0, 0, 0 },
            { 0xFF, 5, 0, 0, 0, 0 },
        };
        unsigned int i;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        for (i = 0; i < 6; i++)
            memcpy(mem + 0x40 + i * 6, rec[i], 6);
        put32(slot, 0x72, 0x40);
        sis_nearest(slot, mem);
        check(get32(slot, 0x6E) == 0x4C, "nearest picks third");
    }
    {
        /* Signed record bytes: (-5,-5) at the origin scores
         * 110 and wins a one-record table. */
        static uint8_t mem[0x100];
        static uint8_t slot[0x100];

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        mem[0x40] = 0xFB;
        mem[0x41] = 0xFB;
        mem[0x46] = 0xFF;
        put32(slot, 0x72, 0x40);
        sis_nearest(slot, mem);
        check(get32(slot, 0x6E) == 0x40, "nearest signed bytes");
    }
    {
        /* Mode 0x23, refreshed record, +0x68 set. */
        static uint8_t mem[0x100];
        static uint8_t slot[0x100];

        memset(mem, 0, sizeof mem);
        memset(slot, 0xAA, sizeof slot);
        mem[0x40] = 4;
        mem[0x41] = 4;
        mem[0x46] = 0xFF;
        put32(slot, 0x72, 0x40);
        put32(slot, 0x0C, 0);
        put32(slot, 0x10, 0);
        slot[0x1A] = 0;
        sis_retarget(slot, mem);
        check(slot[0x1A] == 0x23, "retarget mode");
        check(get32(slot, 0x68) == 0x70000u, "retarget long");
        check(get32(slot, 0x6E) == 0x40, "retarget record");
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all slots tests pass\n");
    return 0;
}
