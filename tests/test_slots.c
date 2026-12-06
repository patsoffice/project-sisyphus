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

static void put16(uint8_t *p, uint32_t off, uint16_t v)
{
    p[off] = (uint8_t)(v >> 8);
    p[off + 1] = (uint8_t)v;
}

static uint16_t get16(const uint8_t *p, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)p[off] << 8) | p[off + 1]);
}

/* Support-scan fixture: zeroed display block with heights 3,
 * positions 100/200, sub-tiles 7, a zeroed marble-class slot
 * at height 0x100000, and the live order-table bytes. */
static void sup_base(uint8_t *mem, uint32_t disp, uint8_t *slot,
                     uint32_t t0)
{
    static const uint8_t order[8] = { 0, 0, 1, 2, 4, 0, 0x60, 0 };
    unsigned int i;

    memset(mem + disp, 0, 0x40);
    put16(mem, disp + 0x0A, 3);
    put16(mem, disp + 0x0C, 3);
    put16(mem, disp + 0x0E, 3);
    put16(mem, disp + 0x10, 3);
    put16(mem, disp + 0x12, 3);
    put16(mem, disp + 0x14, 3);
    put16(mem, disp + 0x16, 3);
    put16(mem, disp + 0x18, 3);
    put16(mem, disp + 0x2C, 100);
    put16(mem, disp + 0x2E, 200);
    put16(mem, disp + 0x30, 100);
    put16(mem, disp + 0x32, 200);
    put16(mem, disp + 0x34, 7);
    put16(mem, disp + 0x36, 7);
    memset(slot, 0, 0x100);
    slot[0x58] = 0x12;
    put32(slot, 0x14, 0x100000u);
    for (i = 0; i < 8; i++)
        mem[t0 + i] = order[i];
}

/* Bounce fixture: zeroed display block with heights 5,
 * positions 100/200, sub-tiles 7, snapshot sentinels, and
 * a slot carrying the given velocities. */
static void bnc_base(uint8_t *mem, uint32_t disp, uint8_t *slot,
                     int32_t vx, int32_t vy)
{
    unsigned int i;

    memset(mem + disp, 0, 0x40);
    for (i = 0; i < 8; i++)
        put16(mem, disp + 0x0A + i * 2, 5);
    put16(mem, disp + 0x2C, 100);
    put16(mem, disp + 0x2E, 200);
    put16(mem, disp + 0x30, 100);
    put16(mem, disp + 0x32, 200);
    put16(mem, disp + 0x34, 7);
    put16(mem, disp + 0x36, 7);
    put32(mem, disp + 0x1A, 0xAAAAAAAAu);
    put32(mem, disp + 0x1E, 0xBBBBBBBBu);
    memset(slot, 0, 0x20);
    put32(slot, 0, (uint32_t)vx);
    put32(slot, 4, (uint32_t)vy);
}

/* Foe-engine fixture: live display bitmap, step, and
 * award tables at fixed offsets. Layout: disp 0x100,
 * bitmap 0x200, step X 0x220, step Y 0x240, award shorts
 * 0x260, award longs 0x280. */
static void foe_tables(uint8_t *mem)
{
    static const uint8_t t0[32] = {
        0xFF, 0xFF, 0xC7, 0x39, 0xC3, 0x99, 0xC3, 0x89,
        0xC0, 0x8F, 0xC0, 0x0F, 0xC7, 0x0F, 0xC3, 0x01,
        0xC1, 0x71, 0xC0, 0x31, 0xC7, 0xF1, 0xC3, 0xF1,
        0xC0, 0x11, 0xC0, 0x01, 0xFF, 0xFF, 0xFF, 0xFF,
    };
    static const uint8_t t1[32] = {
        0x04, 0x00, 0x03, 0xB3, 0x02, 0xCD, 0x01, 0x88,
        0x00, 0x00, 0xFE, 0x78, 0xFD, 0x33, 0xFC, 0x4D,
        0xFC, 0x00, 0xFC, 0x4D, 0xFD, 0x33, 0xFE, 0x78,
        0x00, 0x00, 0x01, 0x88, 0x02, 0xCD, 0x03, 0xB3,
    };
    static const uint8_t t2[32] = {
        0x00, 0x00, 0x01, 0x88, 0x02, 0xCD, 0x03, 0xB3,
        0x04, 0x00, 0x03, 0xB3, 0x02, 0xCD, 0x01, 0x88,
        0x00, 0x00, 0xFE, 0x78, 0xFD, 0x33, 0xFC, 0x4D,
        0xFC, 0x00, 0xFC, 0x4D, 0xFD, 0x33, 0xFE, 0x78,
    };
    static const uint8_t aw2[32] = {
        0x00, 0xFA, 0x01, 0xF4, 0x02, 0xEE, 0x03, 0xE8,
        0x05, 0xDC, 0x07, 0xD0, 0x09, 0xC4, 0x0B, 0xB8,
        0x0D, 0xAC, 0x0F, 0xA0, 0x11, 0x94, 0x13, 0x88,
        0x15, 0x7C, 0x17, 0x70, 0x00, 0x00, 0x00, 0x00,
    };
    static const uint32_t aw3[16] = {
        0x00022386u, 0x00022392u, 0x0002239Eu, 0x000223AAu,
        0x000223B6u, 0x000223C2u, 0x000223CEu, 0x000223DAu,
        0x000223E6u, 0x000223F2u, 0x000223FEu, 0x0002240Au,
        0x00022416u, 0x00022422u, 0x0002242Eu, 0x0002243Au,
    };
    unsigned int i;

    for (i = 0; i < 32; i++)
        mem[0x200 + i] = t0[i];
    for (i = 0; i < 32; i++) {
        mem[0x220 + i] = t1[i];
        mem[0x240 + i] = t2[i];
        mem[0x260 + i] = aw2[i];
    }
    for (i = 0; i < 16; i++)
        put32(mem, 0x280 + i * 4, aw3[i]);
}

/* Catch-scan fixture: display longs, published marble point,
 * level byte, and one live record with a box table. */
static void snr_base(uint8_t *mem, uint8_t lvl)
{
    memset(mem, 0, 0x1000);
    put32(mem, 0x100, 0x11111111u);
    put32(mem, 0x104, 0x22222222u);
    put16(mem, 0x10C, 403);
    put16(mem, 0x10E, 403);
    put16(mem, 0x110, 505);
    mem[0x10] = lvl;
}

static void snr_marble(uint8_t *mem, uint8_t mode, uint8_t idx)
{
    uint8_t *slot = mem + 0x800;

    slot[0x1A] = mode;
    slot[0x19] = idx;
    put32(slot, 0, 0x10000u);
    put32(slot, 4, 0x20000u);
    put32(slot, 0x0C, 0xAAAu);
    put32(slot, 0x10, 0xBBBu);
}

static void snr_rec(uint8_t *mem, unsigned int i, uint8_t live,
                    uint8_t mode, uint16_t px, uint16_t py,
                    uint16_t pz, uint32_t box, uint16_t l56)
{
    uint32_t r = 0x500u + (uint32_t)i * 0x60u;

    mem[r + 0x18u] = live;
    mem[r + 0x1Au] = mode;
    put16(mem, r + 0x0Cu, px);
    put16(mem, r + 0x10u, py);
    put16(mem, r + 0x14u, pz);
    put32(mem, r + 0x58u, box);
    put16(mem, r + 0x56u, l56);
}

/* Tilt fixture: zeroed display block with heights 5,
 * sub-tiles 0, and a slot carrying the given velocities. */
static void tlt_base(uint8_t *mem, uint32_t disp, uint8_t *slot,
                     int32_t vx, int32_t vy)
{
    static const uint8_t t0bytes[16] = {
        0x30, 0x00, 0x2C, 0x00, 0x28, 0x00, 0x24, 0x00,
        0x20, 0x00, 0x00, 0x02, 0x3D, 0x9A, 0x00, 0x02,
    };
    unsigned int i;

    memset(mem + disp, 0, 0x40);
    for (i = 0; i < 8; i++)
        put16(mem, disp + 0x0A + i * 2, 5);
    for (i = 0; i < 16; i++)
        mem[0x300 + i] = t0bytes[i];
    memset(slot, 0, 0x20);
    put32(slot, 0, (uint32_t)vx);
    put32(slot, 4, (uint32_t)vy);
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
    {
        /* Pair comparison: equal tile sums tie at 0, a smaller
         * sum or a smaller class on the second wins, and an
         * idle slot never wins. */
        static uint8_t a[0x100];
        static uint8_t b[0x100];

        memset(a, 0, sizeof a);
        memset(b, 0, sizeof b);
        a[0x18] = 1;
        b[0x18] = 1;
        a[0x1B] = 2;
        b[0x1B] = 2;
        put32(a, 0x0C, 0x00100000u);
        put32(b, 0x10, 0x00100000u);
        check(sis_paircmp(a, b) == 0, "paircmp tie");
        put32(b, 0x0C, 0x00080000u);
        put32(b, 0x10, 0);
        check(sis_paircmp(a, b) == 1, "paircmp smaller sum");
        b[0x1B] = 1;
        check(sis_paircmp(a, b) == 1, "paircmp smaller class");
        a[0x18] = 0;
        check(sis_paircmp(a, b) == 0, "paircmp idle");
    }
    {
        /* Flag accumulator: +0xBC sums the delta, the flag
         * byte gains bit (slot+0x19 & 63). */
        static uint8_t mem[0x100];
        static uint8_t slot[0x100];

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        put32(slot, 0xBC, 100);
        slot[0x19] = 3;
        mem[0x20] = 0xF0;
        sis_accum(slot, mem, 0x20, 10);
        check(get32(slot, 0xBC) == 110, "accum sum");
        check(mem[0x20] == 0xF8, "accum flag bit");
    }
    {
        /* Table adjust without the clamp: k=2, frac=0 reads
         * 0x1200, blends to 9, stays under 0xA0 with no
         * rescale (threshold above the speed). */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        unsigned int i;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        for (i = 0; i < 17; i++)
            put16(mem, 0x300 + i * 2u, (uint16_t)(0x1000u + i * 0x100u));
        put32(slot, 0x00, 0x00010000u);
        put16(slot, 0xC4, 0x0090u);
        slot[0x19] = 3;
        sis_rescale(slot, mem, 0x300, 1, 0x100000u, 0x20);
        check(get16(slot, 0xC4) == 0x99, "rescale table");
        check(get32(slot, 0x00) == 0x00010000u, "rescale untouched");
    }
    {
        /* Full path: k=8, frac=1 blends 0x1820>>9 to 12,
         * 0xAC exceeds 0xA0 into 0x0C plus accum(10), then
         * the 0x40000 threshold clamps to 0x0003FFF0. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        unsigned int i;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        for (i = 0; i < 17; i++)
            put16(mem, 0x300 + i * 2u, (uint16_t)(0x1000u + i * 0x100u));
        put32(slot, 0x00, 0x00041000u);
        put16(slot, 0xC4, 0x00A0u);
        slot[0x19] = 5;
        sis_rescale(slot, mem, 0x300, 1, 0x40000u, 0x20);
        check(get16(slot, 0xC4) == 0x0C, "rescale over");
        check(get32(slot, 0xBC) == 10, "rescale accum");
        check(mem[0x20] == 0x20, "rescale flag");
        check(get32(slot, 0x00) == 0x0003FFF0u, "rescale clamp");
        check(get32(slot, 0x04) == 0, "rescale zero lane");
    }
    {
        /* A non-primary slot skips the table but still
         * clamps toward the threshold. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        unsigned int i;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        for (i = 0; i < 17; i++)
            put16(mem, 0x300 + i * 2u, (uint16_t)(0x1000u + i * 0x100u));
        put32(slot, 0x00, 0x00041000u);
        put16(slot, 0xC4, 0x0055u);
        put32(slot, 0xBC, 7);
        sis_rescale(slot, mem, 0x300, 0, 0x40000u, 0x20);
        check(get16(slot, 0xC4) == 0x55, "rescale noprimary");
        check(get32(slot, 0xBC) == 7, "rescale noaccum");
        check(get32(slot, 0x00) == 0x0003FFF0u, "rescale clamp2");
    }
    {
        /* Mode picks the threshold: 0x40000 in mode 0 (here
         * to 0x0003FFF0), 0x50000 elsewhere (to 0x0004FFF8). */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        unsigned int i;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        for (i = 0; i < 17; i++)
            put16(mem, 0x300 + i * 2u, (uint16_t)(0x1000u + i * 0x100u));
        put32(slot, 0x00, 0x00041000u);
        slot[0x1A] = 0;
        sis_dampen(slot, mem, 0x300, 0, 0x20);
        check(get32(slot, 0x00) == 0x0003FFF0u, "dampen mode0");
        memset(slot, 0, sizeof slot);
        put32(slot, 0x00, 0x00060000u);
        slot[0x1A] = 5;
        sis_dampen(slot, mem, 0x300, 0, 0x20);
        check(get32(slot, 0x00) == 0x0004FFF8u, "dampen mode5");
    }
    {
        /* Waypoint pick over indexed records: distances 66,
         * 22, 44, 80 pick index 1. The pointer table holds
         * the struct address; +0xC/+0x10 hold its longs. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        static const uint8_t recs[4][6] = {
            { 3, 3, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 2, 2, 0, 0, 0, 0 },
            { 0, 5, 0, 0, 0, 0 },
        };
        unsigned int i;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        put32(mem, 0x100, 0x300);
        put32(slot, 0x7A, 0);
        put32(slot, 0x72, 0x200);
        put32(slot, 0x6E, 0x400);
        mem[0x402] = 0;
        mem[0x403] = 6;
        mem[0x404] = 12;
        mem[0x405] = 18;
        for (i = 0; i < 4; i++)
            memcpy(mem + 0x200 + (0 + i * 6) * 1u, recs[i], 6);
        check(sis_waypick(slot, mem, 0x100) == 1, "waypick best");
    }
    {
        /* Record advance by the indexed byte times six. */
        static uint8_t mem[0x100];
        static uint8_t slot[0x100];

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        put32(slot, 0x72, 0x200);
        put32(slot, 0x6E, 0x400);
        mem[0x404] = 12;
        sis_recadv(slot, mem, 2);
        check(get32(slot, 0x6E) == 0x248, "recadv step");
    }
    {
        /* Mode dispatcher: 0x20 steps, 0x22 picks best
         * first, anything else holds still. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        static const uint8_t recs[4][6] = {
            { 3, 3, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 2, 2, 0, 0, 0, 0 },
            { 0, 5, 0, 0, 0, 0 },
        };
        unsigned int i;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        put32(mem, 0x100, 0x300);
        put32(slot, 0x7A, 0);
        put32(slot, 0x72, 0x200);
        put32(slot, 0x6E, 0x400);
        mem[0x402] = 0;
        mem[0x403] = 6;
        mem[0x404] = 12;
        mem[0x405] = 18;
        for (i = 0; i < 4; i++)
            memcpy(mem + 0x200 + (0 + i * 6) * 1u, recs[i], 6);
        slot[0x1A] = 0x20;
        sis_modeset(slot, mem, 0x100);
        check(get32(slot, 0x6E) == 0x200, "modeset space");
        put32(slot, 0x6E, 0x400);
        slot[0x1A] = 0x22;
        sis_modeset(slot, mem, 0x100);
        check(get32(slot, 0x6E) == 0x224, "modeset quote");
        put32(slot, 0x6E, 0x400);
        slot[0x1A] = 0x23;
        sis_modeset(slot, mem, 0x100);
        check(get32(slot, 0x6E) == 0x400, "modeset other");
    }
    {
        /* Chase: single live slot sets 0x21, the s5 slot,
         * and +0x7A from the match. Vectors from the
         * independent model in /tmp/mover_model.py. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        put32(mem, 0x100 + 0x0C, 0x00180000u);
        mem[0x100 + 0x18] = 1;
        mem[0x100 + 0x19] = 7;
        mem[0x100 + 0x1A] = 0;
        mem[0x100 + 0x1B] = 5;
        put32(slot, 0x0C, 0x00100000u);
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        put16(slot, 0x6C, 1);
        mv.mem = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        mv.eff6 = 0x600;
        sis_chase(slot, 0, &mv);
        check(slot[0x1A] == 0x21, "chase mode");
        check(get16(slot, 0x7A) == 7, "chase index");
        check(get32(slot, 0x68) == 0x000C0000u, "chase scale");
    }
    {
        /* No match falls through to 0x20 with the flag
         * path (+0x68) and the record advance. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        put32(slot, 0x0C, 0x00100000u);
        slot[0x1B] = 6;
        slot[0x1A] = 0x04;
        put32(slot, 0x72, 0x500);
        put32(slot, 0x6E, 0x400);
        mem[0x402] = 3;
        mv.mem = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        mv.eff6 = 0x600;
        sis_chase(slot, 0, &mv);
        check(slot[0x1A] == 0x20, "chase nomatch mode");
        check(get32(slot, 0x68) == 0x00070000u, "chase nomatch s5");
        check(get32(slot, 0x6E) == 0x512u, "chase nomatch rec");
    }
    {
        /* Entry 0x23 with no match keeps the mode; with the
         * flag set it still writes +0x68. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        static uint8_t slot2[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        memset(slot2, 0, sizeof slot2);
        memset(&mv, 0, sizeof mv);
        slot[0x1A] = 0x23;
        put32(slot, 0x68, 0x00AA5500u);
        slot2[0x1A] = 0x23;
        mv.mem = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        mv.eff6 = 0x600;
        sis_chase(slot, 0, &mv);
        check(slot[0x1A] == 0x23, "chase keep mode");
        check(get32(slot, 0x68) == 0x00AA5500u, "chase keep word");
        sis_chase(slot2, 1, &mv);
        check(slot2[0x1A] == 0x23, "chase keep mode2");
        check(get32(slot2, 0x68) == 0x00070000u, "chase flag word");
    }
    {
        /* Two-player pick: the 2x2 slot wins over the
         * origin slot; reversed positions pick slot 0. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        mem[0x100 + 0x18] = 1;
        mem[0x100 + 0x19] = 4;
        mem[0x100 + 0x1A] = 0;
        mem[0x100 + 0x1B] = 5;
        mem[0x100 + 0x36] = 0;
        put32(mem, 0x1E2 + 0x0C, 0x00100000u);
        mem[0x1E2 + 0x18] = 1;
        mem[0x1E2 + 0x19] = 9;
        mem[0x1E2 + 0x1A] = 0;
        mem[0x1E2 + 0x1B] = 5;
        mem[0x1E2 + 0x36] = 0;
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        mv.mem = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        mv.eff6 = 0x600;
        sis_chase(slot, 0, &mv);
        check(get16(slot, 0x7A) == 9, "chase pair pick1");
        check(slot[0x1A] == 0x20, "chase pair mode1");
        put32(mem, 0x100 + 0x0C, 0x00280000u);
        sis_chase(slot, 0, &mv);
        check(get16(slot, 0x7A) == 4, "chase pair pick0");
    }
    {
        /* Match on a position record drops a 0x23 mode to
         * 0x20 and advances through the flag path. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        mem[0x400] = 3;
        mem[0x401] = 3;
        mem[0x402] = 5;
        put32(slot, 0x0C, 0x00180000u);
        put32(slot, 0x10, 0x00180000u);
        slot[0x1B] = 5;
        slot[0x1A] = 0x23;
        put32(slot, 0x6E, 0x400);
        put32(slot, 0x72, 0x200);
        mv.mem = mem;
        mv.wbase = 0x100;
        mv.nslots = 1;
        mv.cslots = 1;
        mv.eff6 = 0x600;
        sis_match(slot, &mv);
        check(slot[0x1A] == 0x20, "match mode");
        check(get32(slot, 0x68) == 0x00070000u, "match scale");
        check(get32(slot, 0x6E) == 0x21Eu, "match record");
    }
    {
        /* No match with mode 0x23 takes the nearest path
         * and leaves the mode alone. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        static const uint8_t recs[4][6] = {
            { 3, 3, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 2, 2, 0, 0, 0, 0 },
            { 0, 5, 0, 0, 0, 0 },
        };
        struct sis_mover mv;
        unsigned int i;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        for (i = 0; i < 4; i++)
            memcpy(mem + 0x200 + i * 6, recs[i], 6);
        mem[0x200 + 24] = 0xFF;
        mem[0x400] = 9;
        mem[0x401] = 9;
        put32(slot, 0x6E, 0x400);
        put32(slot, 0x72, 0x200);
        slot[0x1A] = 0x23;
        mv.mem = mem;
        mv.wbase = 0x100;
        mv.nslots = 0;
        mv.cslots = 0;
        mv.eff6 = 0x600;
        sis_match(slot, &mv);
        check(slot[0x1A] == 0x23, "match keep mode");
        check(get32(slot, 0x6E) == 0x206, "match nearest");
    }
    {
        /* Fall clamp: the 0x08 long steps down and pins at
         * -0x50000 while the quiet tail changes nothing else. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        mem[0x400] = 0xFF;
        put32(slot, 0x00, 0x00010000u);
        put32(slot, 0x08, 0xFFA40000u);
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        slot[0x36] = 2;
        put32(slot, 0x6E, 0x400);
        put32(slot, 0x68, 0x12345678u);
        mv.mem = mem;
        mv.wbase = 0x100;
        mv.nslots = 2;
        mv.cslots = 2;
        mv.eff6 = 0x600;
        mv.eef8 = 0x500;
        mv.flag = 0x700;
        mv.primary = 0;
        sis_mover(slot, &mv);
        check(get32(slot, 0x08) == 0xFFFB0000u, "mover clamp");
        check(slot[0x1A] == 0x20, "mover quiet mode");
        check(get32(slot, 0x68) == 0x12345678u, "mover keeps word");
        check(get32(slot, 0x00) == 0x00010000u, "mover keeps vel");
    }
    {
        /* Record-path adjust: entry 0x20 becomes 0x21 on a
         * close match, then the anchor steers the velocity. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        struct sis_mover mv;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        put32(mem, 0x600 + 8, 0x410);
        put32(mem, 0x410 + 0x0C, 0x00030000u);
        put32(mem, 0x410 + 0x10, 0x00010000u);
        mem[0x410 + 0x18] = 1;
        mem[0x410 + 0x19] = 7;
        mem[0x410 + 0x1A] = 1;
        mem[0x410 + 0x1B] = 5;
        put32(mem, 0x100 + 0x0C, 0x00030000u);
        put32(mem, 0x100 + 0x10, 0x00010000u);
        mem[0x100 + 0x18] = 1;
        mem[0x100 + 0x19] = 2;
        mem[0x100 + 0x1A] = 0;
        mem[0x100 + 0x1B] = 5;
        put32(slot, 0x0C, 0x00010000u);
        put32(slot, 0x10, 0);
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        put16(slot, 0x6C, 1);
        put32(slot, 0x68, 0);
        put32(slot, 0x7A, 0);
        mv.mem = mem;
        mv.wbase = 0x100;
        mv.nslots = 1;
        mv.cslots = 1;
        mv.eff6 = 0x600;
        mv.eef8 = 0x500;
        mv.flag = 0x700;
        mv.primary = 0;
        sis_mover(slot, &mv);
        check(slot[0x1A] == 0x21, "mover rec mode");
        check(get32(slot, 0x68) == 0x00010000u, "mover rec scale");
        check(get16(slot, 0x7A) == 2, "mover rec index");
        check(get32(slot, 0x00) == 0x6BCu, "mover rec vx");
        check(get32(slot, 0x04) == 0x35Eu, "mover rec vy");
    }
    {
        /* Far record: 0x22 chase, waypoint-driven record
         * advance, u3 below 0x40. */
        static uint8_t mem[0x2000];
        static uint8_t slot[0x100];
        static const uint8_t recs[4][6] = {
            { 3, 3, 0, 0, 0, 0 },
            { 1, 1, 0, 0, 0, 0 },
            { 2, 2, 0, 0, 0, 0 },
            { 0, 5, 0, 0, 0, 0 },
        };
        struct sis_mover mv;
        unsigned int i;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        memset(&mv, 0, sizeof mv);
        put32(mem, 0x100 + 0x10, 0x00280000u);
        mem[0x100 + 0x18] = 1;
        mem[0x100 + 0x19] = 4;
        mem[0x100 + 0x1A] = 0;
        mem[0x100 + 0x1B] = 5;
        for (i = 0; i < 4; i++)
            memcpy(mem + 0x200 + i * 6, recs[i], 6);
        put32(slot, 0x7A, 0);
        put32(slot, 0x72, 0x200);
        put32(slot, 0x6E, 0x400);
        mem[0x402] = 0;
        mem[0x403] = 6;
        mem[0x404] = 12;
        mem[0x405] = 18;
        slot[0x1B] = 5;
        slot[0x1A] = 0x20;
        put16(slot, 0x6C, 1);
        mv.mem = mem;
        mv.wbase = 0x100;
        mv.nslots = 1;
        mv.cslots = 1;
        mv.eff6 = 0x600;
        mv.eef8 = 0x500;
        mv.flag = 0x700;
        mv.primary = 0;
        sis_chase(slot, 0, &mv);
        check(slot[0x1A] == 0x22, "chase far mode");
        check(get32(slot, 0x68) == 0x00080000u, "chase far scale");
        check(get32(slot, 0x6E) == 0x224, "chase far record");
        check(get16(slot, 0x7A) == 4, "chase far index");
    }
    {
        /* Sound trigger: enabled stages the id and reports
         * 1; disabled leaves the latch and reports 0. */
        static uint8_t mem[0x20];

        memset(mem, 0, sizeof mem);
        check(sis_sound(mem, 0x10, 0x11, 0x45) == 1, "sound on ret");
        check(mem[0x11] == 0x45, "sound on latch");
        mem[0x11] = 0;
        mem[0x10] = 1;
        check(sis_sound(mem, 0x10, 0x11, 0x45) == 0,
              "sound off ret");
        check(mem[0x11] == 0, "sound off latch");
    }
    {
        /* Death jingle: 0x3A then 0x3B, or 0x3A alone on
         * level 2; nothing when disabled. */
        static uint8_t mem[0x20];

        memset(mem, 0, sizeof mem);
        sis_diesound(mem, 0x10, 0x11, 0x12);
        check(mem[0x11] == 0x3B, "diesound lvl0");
        mem[0x12] = 2;
        sis_diesound(mem, 0x10, 0x11, 0x12);
        check(mem[0x11] == 0x3A, "diesound lvl2");
        mem[0x11] = 0;
        mem[0x10] = 1;
        mem[0x12] = 0;
        sis_diesound(mem, 0x10, 0x11, 0x12);
        check(mem[0x11] == 0, "diesound disabled");
    }
    {
        /* Queue delete: hit zeroes the entry and shifts
         * the tail; miss and full-queue edges included. */
        static uint8_t mem[0x800];
        unsigned int i;

        memset(mem, 0, sizeof mem);
        put32(mem, 0x40, 0x100);
        put32(mem, 0x44, 0x110);
        put32(mem, 0x40 + 5 * 4, 0x120);
        mem[0x100] = 2;
        mem[0x101] = 7;
        mem[0x110] = 1;
        mem[0x111] = 3;
        mem[0x120] = 2;
        mem[0x121] = 5;
        mem[0x20] = 0;
        mem[0x21] = 1;
        mem[0x22] = 0xFF;
        check(sis_unqueue(mem, 0x20, 0x40, 2, 7) == 1,
              "unqueue hit");
        check(mem[0x100] == 0, "unqueue entry zero");
        check(mem[0x20] == 1 && mem[0x21] == 0xFF,
              "unqueue shift");
        check(sis_unqueue(mem, 0x20, 0x40, 9, 9) == 0,
              "unqueue miss");
        check(mem[0x20] == 1 && mem[0x21] == 0xFF,
              "unqueue miss kept");
        for (i = 0; i < 31; i++)
            mem[0x20 + i] = (uint8_t)(i % 16);
        check(sis_unqueue(mem, 0x20, 0x40, 2, 5) == 1,
              "unqueue full");
        check(mem[0x25] == 6 && mem[0x3D] == 0x0E &&
              mem[0x3E] == 0xFF, "unqueue full shift");
    }
    {
        /* Award: table delta into +0xBC with the flag bit,
         * table long into +0xD4, status bytes set. */
        static uint8_t mem[0x800];
        static uint8_t slot[0x100];

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        put16(mem, 0x310 + 3 * 2, 0x03E8);
        put16(mem, 0x310 + 10 * 2, 0x0DAC);
        put32(mem, 0x340 + 3 * 4, 0x223AAu);
        put32(mem, 0x340 + 10 * 4, 0x223FEu);
        slot[0x19] = 5;
        sis_award(slot, mem, 0x300, 0x310, 0x340, 3);
        check(get32(slot, 0xBC) == 0x3E8u, "award accum");
        check(mem[0x300] == 0x20, "award flag");
        check(get32(slot, 0xD4) == 0x223AAu, "award addr");
        check(slot[0x68] == 0 && slot[0x69] == 0xFF &&
              slot[0x70] == 0 && slot[0xD8] == 1,
              "award status");
        memset(slot, 0, sizeof slot);
        slot[0x19] = 2;
        sis_award(slot, mem, 0x300, 0x310, 0x340, 10);
        check(get32(slot, 0xBC) == 0xDACu, "award accum10");
        check(get32(slot, 0xD4) == 0x223FEu, "award addr10");
    }
    {
        /* Slot kill: clear zeroes the mode and unqueues
         * (2, id); grant awards index 3 to live non-mode-2
         * slots only; an empty count is a no-op. */
        static uint8_t mem[0x800];
        struct sis_kill k;

        memset(mem, 0, sizeof mem);
        memset(&k, 0, sizeof k);
        put32(mem, 0x40, 0x100);
        mem[0x100] = 2;
        mem[0x101] = 7;
        mem[0x20] = 0;
        mem[0x21] = 0xFF;
        mem[0x700] = 3;
        mem[0x400 + 0x18] = 1;
        mem[0x400 + 0x19] = 7;
        mem[0x400 + 0xE2 + 0x18] = 2;
        mem[0x400 + 0xE2 + 0x19] = 2;
        mem[0x400 + 2 * 0xE2 + 0x18] = 1;
        mem[0x400 + 2 * 0xE2 + 0x19] = 3;
        put16(mem, 0x310 + 3 * 2, 0x03E8);
        put32(mem, 0x340 + 3 * 4, 0x223AAu);
        k.q = 0x20;
        k.t1 = 0x40;
        k.cnt = 0x700;
        k.accflag = 0x300;
        k.t2 = 0x310;
        k.t3 = 0x340;
        k.base = 0x400;
        k.clear = 1;
        k.grant = 1;
        sis_killslot(mem + 0x400, mem, &k);
        check(mem[0x400 + 0x18] == 0, "killslot clear");
        check(mem[0x100] == 0, "killslot unqueue");
        check(mem[0x20] == 0xFF, "killslot queue");
        check(mem[0x300] == 0x08, "killslot flag");
        check(get32(mem, 0x400 + 0xE2 + 0xBC) == 0,
              "killslot skip");
        check(get32(mem, 0x400 + 2 * 0xE2 + 0xBC) == 0x3E8u,
              "killslot grant");
        mem[0x700] = 0;
        mem[0x400 + 2 * 0xE2 + 0x18] = 1;
        put32(mem, 0x400 + 2 * 0xE2 + 0xBC, 0);
        k.clear = 0;
        sis_killslot(mem + 0x400, mem, &k);
        check(get32(mem, 0x400 + 2 * 0xE2 + 0xBC) == 0,
              "killslot empty");
    }
    {
        /* Each support bit through anchor and ride. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        static const struct {
            const char *tag;
            uint8_t foff;
            uint8_t fval;
            uint16_t g9e;
            uint16_t ga0;
            int16_t d69a;
            int16_t d69c;
            uint8_t mask;
            uint32_t h14;
        } bits[8] = {
            { "sup b0", 0x02, 1, 2, 0, 0, 0, 0x01, 0x120000u },
            { "sup b1", 0x04, 1, 0, 5, 0, 0, 0x02, 0x120000u },
            { "sup b2", 0x06, 1, 5, 0, 0, 0, 0x04, 0x120000u },
            { "sup b3", 0x08, 1, 0, 2, 0, 0, 0x08, 0x120000u },
            { "sup b4", 0x00, 1, 2, 5, -1, 1, 0x10, 0x120000u },
            { "sup b5", 0x00, 2, 5, 6, 1, 1, 0x20, 0x120000u },
            { "sup b6", 0x00, 4, 5, 2, 1, -1, 0x40, 0x120000u },
            { "sup b7", 0x00, 8, 2, 3, -1, -1, 0x80, 0x110000u },
        };
        struct sis_support sp;
        unsigned int i;

        for (i = 0; i < 8; i++) {
            sup_base(mem, 0x100, slot, 0x300);
            mem[0x100 + bits[i].foff] = bits[i].fval;
            put16(mem, 0x100 + 0x34, bits[i].g9e);
            put16(mem, 0x100 + 0x36, bits[i].ga0);
            put16(mem, 0x100 + 0x30,
                  (uint16_t)(100 + bits[i].d69a));
            put16(mem, 0x100 + 0x32,
                  (uint16_t)(200 + bits[i].d69c));
            sp.mem = mem;
            sp.disp = 0x100;
            sp.dis = 0x10;
            sp.latch = 0x11;
            sp.t0 = 0x300;
            sp.ground = 0x100000;
            sis_support(slot, &sp);
            check(slot[0x37] == bits[i].mask, bits[i].tag);
            check(slot[0x36] == 1, bits[i].tag);
            check(get32(slot, 0x08) == 0xFFFFA000u, bits[i].tag);
            check(get32(slot, 0x14) == bits[i].h14, bits[i].tag);
        }
    }
    {
        /* Bits 0 and 1 together pick the lower ride cost. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        struct sis_support sp;

        sup_base(mem, 0x100, slot, 0x300);
        mem[0x102] = 1;
        mem[0x104] = 1;
        put16(mem, 0x134, 2);
        put16(mem, 0x136, 5);
        put16(mem, 0x10A, 3);
        put16(mem, 0x10C, 2);
        sp.mem = mem;
        sp.disp = 0x100;
        sp.dis = 0x10;
        sp.latch = 0x11;
        sp.t0 = 0x300;
        sp.ground = 0x100000;
        sis_support(slot, &sp);
        check(slot[0x37] == 3, "sup b01 mask");
        check(slot[0x36] == 1, "sup b01 state");
        check(get32(slot, 0x14) == 0x120000u, "sup b01 ride");
    }
    {
        /* Class 0x00 takes the marble branch. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        struct sis_support sp;

        sup_base(mem, 0x100, slot, 0x300);
        mem[0x102] = 1;
        put16(mem, 0x134, 2);
        put16(mem, 0x136, 0);
        slot[0x58] = 0;
        sp.mem = mem;
        sp.disp = 0x100;
        sp.dis = 0x10;
        sp.latch = 0x11;
        sp.t0 = 0x300;
        sp.ground = 0x100000;
        sis_support(slot, &sp);
        check(slot[0x37] == 1, "sup cls0 mask");
        check(slot[0x36] == 1, "sup cls0 state");
    }
    {
        /* A non-marble class with support is a no-op. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        struct sis_support sp;

        sup_base(mem, 0x100, slot, 0x300);
        mem[0x102] = 1;
        put16(mem, 0x134, 2);
        put16(mem, 0x136, 0);
        slot[0x58] = 0x41;
        slot[0x37] = 0xFF;
        sp.mem = mem;
        sp.disp = 0x100;
        sp.dis = 0x10;
        sp.latch = 0x11;
        sp.t0 = 0x300;
        sp.ground = 0x100000;
        sis_support(slot, &sp);
        check(slot[0x37] == 0xFF, "sup nmar mask");
        check(slot[0x36] == 0, "sup nmar state");
    }
    {
        /* Empty sky with a tall fall lifts to 2 with sound. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        struct sis_support sp;

        sup_base(mem, 0x100, slot, 0x300);
        slot[0x58] = 0x41;
        put32(slot, 0x14, 0x170000u);
        put32(slot, 0x08, 0xDEAD0000u);
        sp.mem = mem;
        sp.disp = 0x100;
        sp.dis = 0x10;
        sp.latch = 0x11;
        sp.t0 = 0x300;
        sp.ground = 0x100000;
        sis_support(slot, &sp);
        check(slot[0x36] == 2, "sup fall state");
        check(get32(slot, 0x08) == 0xFFFFA000u, "sup fall addr");
        check(get16(slot, 0x2E) == 100, "sup fall anchor x");
        check(get16(slot, 0x30) == 200, "sup fall anchor y");
        check(mem[0x11] == 0x45, "sup fall sound");
    }
    {
        /* A short fall stays grounded with no sound. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        struct sis_support sp;

        sup_base(mem, 0x100, slot, 0x300);
        slot[0x58] = 0x41;
        put32(slot, 0x14, 0x110000u);
        put32(slot, 0x08, 0xDEAD0000u);
        sp.mem = mem;
        sp.disp = 0x100;
        sp.dis = 0x10;
        sp.latch = 0x11;
        sp.t0 = 0x300;
        sp.ground = 0x100000;
        sis_support(slot, &sp);
        check(slot[0x36] == 0, "sup short state");
        check(get32(slot, 0x08) == 0, "sup short addr");
        check(mem[0x11] == 0, "sup short quiet");
    }
    {
        /* State 2 under empty sky is untouched. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        struct sis_support sp;

        sup_base(mem, 0x100, slot, 0x300);
        slot[0x58] = 0x41;
        slot[0x36] = 2;
        put32(slot, 0x08, 0x12340000u);
        put32(slot, 0x14, 0x170000u);
        sp.mem = mem;
        sp.disp = 0x100;
        sp.dis = 0x10;
        sp.latch = 0x11;
        sp.t0 = 0x300;
        sp.ground = 0x100000;
        sis_support(slot, &sp);
        check(slot[0x36] == 2, "sup st2 state");
        check(get32(slot, 0x08) == 0x12340000u, "sup st2 addr");
        check(mem[0x11] == 0, "sup st2 quiet");
    }
    {
        /* Anchored near support rides without re-anchoring. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        struct sis_support sp;

        sup_base(mem, 0x100, slot, 0x300);
        mem[0x102] = 1;
        put16(mem, 0x134, 2);
        put16(mem, 0x136, 0);
        slot[0x36] = 1;
        slot[0x37] = 1;
        put16(slot, 0x2E, 100);
        put16(slot, 0x30, 200);
        put32(slot, 0x08, 0x12345678u);
        sp.mem = mem;
        sp.disp = 0x100;
        sp.dis = 0x10;
        sp.latch = 0x11;
        sp.t0 = 0x300;
        sp.ground = 0x100000;
        sis_support(slot, &sp);
        check(get32(slot, 0x14) == 0x120000u, "sup near ride");
        check(get32(slot, 0x08) == 0x12345678u, "sup near kept");
    }
    {
        /* An anchor two or more off skips the ride. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        struct sis_support sp;

        sup_base(mem, 0x100, slot, 0x300);
        mem[0x102] = 1;
        put16(mem, 0x134, 2);
        put16(mem, 0x136, 0);
        slot[0x36] = 1;
        slot[0x37] = 1;
        put16(slot, 0x2E, 100);
        put16(slot, 0x30, 195);
        put32(slot, 0x14, 0x100000u);
        sp.mem = mem;
        sp.disp = 0x100;
        sp.dis = 0x10;
        sp.latch = 0x11;
        sp.t0 = 0x300;
        sp.ground = 0x100000;
        sis_support(slot, &sp);
        check(get32(slot, 0x14) == 0x100000u, "sup far kept");
    }
    {
        /* Presupport flags and heights from the extents. */
        static uint8_t mem[0x500];
        static const struct {
            const char *tag;
            uint16_t ext[16];
            uint8_t flags[5];
            uint16_t hs[8];
        } rows[7] = {
            { "pre n1",
              { 5, 10, 10, 20, 50, 50, 50, 50,
                50, 50, 50, 50, 30, 40, 40, 5 },
              { 0, 1, 0, 0, 0 },
              { 18, 93, 93, 93, 93, 93, 93, 93 } },
            { "pre n2",
              { 5, 10, 10, 20, 50, 50, 50, 50,
                50, 50, 50, 50, 20, 40, 40, 5 },
              { 0, 2, 0, 0, 0 },
              { 13, 93, 93, 93, 93, 93, 93, 93 } },
            { "pre n3",
              { 5, 30, 30, 20, 50, 50, 50, 50,
                50, 50, 50, 50, 40, 50, 50, 50 },
              { 0, 3, 0, 0, 0 },
              { 33, 93, 93, 93, 93, 93, 93, 93 } },
            { "pre eq",
              { 50, 50, 50, 50, 50, 50, 50, 50,
                50, 50, 50, 50, 50, 50, 50, 50 },
              { 0, 0, 0, 0, 0 },
              { 93, 93, 93, 93, 93, 93, 93, 93 } },
            { "pre d0",
              { 20, 10, 10, 10, 50, 50, 50, 50,
                50, 50, 50, 50, 50, 50, 50, 50 },
              { 1, 0, 0, 0, 0 },
              { 93, 93, 93, 93, 13, 93, 93, 93 } },
            { "pre d4",
              { 10, 20, 30, 20, 50, 50, 50, 50,
                50, 50, 50, 50, 50, 50, 50, 50 },
              { 0x10, 3, 3, 0, 0 },
              { 33, 23, 93, 93, 23, 93, 93, 93 } },
            { "pre d01",
              { 20, 10, 10, 10, 10, 20, 10, 10,
                50, 50, 50, 50, 50, 50, 50, 50 },
              { 3, 0, 0, 0, 0 },
              { 93, 93, 93, 93, 13, 13, 93, 93 } },
        };
        unsigned int i;
        unsigned int k;

        for (i = 0; i < 7; i++) {
            memset(mem, 0, sizeof mem);
            for (k = 0; k < 8; k++)
                put16(mem, 0x100 + 0x0A + k * 2, 100);
            put16(mem, 0x100 + 0x2A, 7);
            put16(mem, 0x100 + 0x34, 0);
            put16(mem, 0x100 + 0x36, 4);
            for (k = 0; k < 16; k++)
                put16(mem, 0x200 + k * 2, rows[i].ext[k]);
            sis_supflags(mem, 0x100, 0x200);
            check(mem[0x100] == rows[i].flags[0], rows[i].tag);
            check(mem[0x102] == rows[i].flags[1], rows[i].tag);
            check(mem[0x104] == rows[i].flags[2], rows[i].tag);
            check(mem[0x106] == rows[i].flags[3], rows[i].tag);
            check(mem[0x108] == rows[i].flags[4], rows[i].tag);
            for (k = 0; k < 8; k++)
                check(get16(mem, 0x100 + 0x0A + k * 2) ==
                      rows[i].hs[k], rows[i].tag);
        }
    }
    {
        /* Velocity swap exchanges the first two longs. */
        static uint8_t slot[0x10];

        memset(slot, 0, sizeof slot);
        put32(slot, 0, 0x11111111u);
        put32(slot, 4, 0x22222222u);
        sis_swapvel(slot);
        check(get32(slot, 0) == 0x22222222u, "swapvel first");
        check(get32(slot, 4) == 0x11111111u, "swapvel second");
    }
    {
        /* Presupport output feeds the support anchor. */
        static uint8_t mem[0x600];
        static uint8_t slot[0x100];
        static const uint8_t order[8] = { 0, 0, 1, 2, 4, 0, 0x60, 0 };
        struct sis_support sp;
        unsigned int k;

        memset(mem, 0, sizeof mem);
        memset(slot, 0, sizeof slot);
        for (k = 0; k < 8; k++)
            put16(mem, 0x100 + 0x0A + k * 2, 100);
        put16(mem, 0x100 + 0x2C, 100);
        put16(mem, 0x100 + 0x2E, 200);
        put16(mem, 0x100 + 0x30, 100);
        put16(mem, 0x100 + 0x32, 200);
        put16(mem, 0x100 + 0x34, 2);
        put16(mem, 0x100 + 0x36, 4);
        put16(mem, 0x100 + 0x2A, 24);
        put16(mem, 0x200, 5);
        put16(mem, 0x202, 10);
        put16(mem, 0x204, 10);
        put16(mem, 0x206, 20);
        put16(mem, 0x208, 50);
        put16(mem, 0x20A, 50);
        put16(mem, 0x20C, 50);
        put16(mem, 0x20E, 50);
        put16(mem, 0x210, 50);
        put16(mem, 0x212, 50);
        put16(mem, 0x214, 50);
        put16(mem, 0x216, 50);
        put16(mem, 0x218, 30);
        put16(mem, 0x21A, 40);
        put16(mem, 0x21C, 40);
        put16(mem, 0x21E, 5);
        sis_supflags(mem, 0x100, 0x200);
        check(mem[0x102] == 1, "integ flag");
        check(get16(mem, 0x10A) == 1, "integ height");
        for (k = 0; k < 8; k++)
            mem[0x400 + k] = order[k];
        slot[0x58] = 0x12;
        put32(slot, 0x14, 0x100000u);
        sp.mem = mem;
        sp.disp = 0x100;
        sp.dis = 0x10;
        sp.latch = 0x11;
        sp.t0 = 0x400;
        sp.ground = 0x100000;
        sis_support(slot, &sp);
        check(slot[0x37] == 1, "integ mask");
        check(slot[0x36] == 1, "integ state");
        check(get16(slot, 0x2E) == 100, "integ anchor x");
        check(get16(slot, 0x30) == 200, "integ anchor y");
        check(get32(slot, 0x14) == 0x100000u, "integ height kept");
        check(get32(slot, 0x08) == 0xFFFFA000u, "integ addr");
        check(mem[0x11] == 0, "integ quiet");
    }
    {
        /* Sequence stepper across all modes. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x100];
        static const struct {
            const char *tag;
            int mode;
            int32_t vx;
            uint32_t px;
            uint32_t py;
            uint32_t tgt;
            uint8_t t0;
            uint8_t t1;
            uint32_t s58;
            uint32_t s5c;
            int32_t i1;
            int32_t i2;
            uint8_t pre26;
            uint32_t ex;
            uint32_t evx;
            uint32_t evy;
            uint8_t e26;
            uint8_t e25;
            uint8_t e27;
            uint32_t e58;
        } rows[19] = {
            { "seq m0-left", 0, 0, 0x480000u, 0x480000u, 0x100,
              5, 9, 0u, 0u, 0, 0, 0,
              0x20CB4u, 0xFFF80000u, 0u, 1, 2, 0xAA, 0x20CB4u },
            { "seq m0-right", 0, 0, 0x480000u, 0x480000u, 0x100,
              15, 9, 0u, 0u, 0, 0, 0,
              0x20C48u, 0x80000u, 0u, 1, 2, 0xAA, 0x20C48u },
            { "seq m0-up", 0, 0, 0x480000u, 0x480000u, 0x100,
              9, 5, 0u, 0u, 0, 0, 0,
              0x20C90u, 0u, 0xFFF80000u, 1, 2, 0xAA, 0x20C90u },
            { "seq m0-down", 0, 0, 0x480000u, 0x480000u, 0x100,
              9, 15, 0u, 0u, 0, 0, 0,
              0x20C6Cu, 0u, 0x80000u, 1, 2, 0xAA, 0x20C6Cu },
            { "seq m0-still", 0, 0, 0x480000u, 0x480000u, 0x100,
              9, 9, 0u, 0u, 0, 0, 0,
              0x20C18u, 0u, 0u, 1, 2, 0xAA, 0x20C18u },
            { "seq m0-moving", 0, 0x10000, 0x480000u, 0x480000u,
              0x100, 9, 5, 0u, 0u, 0, 0, 0,
              0x20C90u, 0u, 0xFFF80000u, 1, 2, 0xAA, 0x20C90u },
            { "seq m3-left", 3, 0, 0x480000u, 0x480000u, 0x100,
              5, 9, 0u, 0u, 0, 0, 0,
              0x20CB4u, 0xFFF80000u, 0u, 1, 1, 0xAA, 0x20CB4u },
            { "seq m1", 1, 0x11111111, 0u, 0u, 0x100,
              0, 0, 0u, 0u, 0, 0, 0,
              0x20CD8u, 0x11111111u, 0x22222222u, 1, 1, 0,
              0x20CD8u },
            { "seq m2-catch", 2, 0, 0u, 0u, 0x100,
              0, 0, 0x1234u, 0x1234u, 0, 0, 0,
              0x20D64u, 0u, 0u, 1, 1, 0xAA, 0x20D64u },
            { "seq m2-near", 2, 0, 0u, 0u, 0x100,
              0, 0, 0x1000u, 0x1008u, 0, 0, 0,
              0x1008u, 0u, 0u, 0xFF, 1, 0xAA, 0x1008u },
            { "seq m2-far", 2, 0, 0u, 0u, 0x100,
              0, 0, 0x1020u, 0x1000u, 0, 0, 0,
              0x1000u, 0u, 0u, 1, 1, 0xAA, 0x1000u },
            { "seq m2-done", 2, 0, 0u, 0u, 0x100,
              0, 0, 0x20D64u, 0x20D64u, 0, 0, 0,
              0x20D64u, 0u, 0u, 0, 1, 0xAA, 0x20D64u },
            { "seq m4-cw-neg", 4, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0u, -5, 3, 0,
              0x20E14u, 0u, 0u, 1, 2, 0xAA, 0x20E14u },
            { "seq m4-cw-pos", 4, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0u, 5, 3, 0,
              0x20DD8u, 0u, 0u, 1, 2, 0xAA, 0x20DD8u },
            { "seq m4-ccw-neg", 4, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0u, 3, -5, 0,
              0x20E00u, 0u, 0u, 1, 2, 0xAA, 0x20E00u },
            { "seq m4-ccw-pos", 4, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0u, 3, 5, 0,
              0x20DECu, 0u, 0u, 1, 2, 0xAA, 0x20DECu },
            { "seq m5", 5, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0x1234u, 0, 0, 0xAA,
              0x20E28u, 0u, 0u, 0xAA, 1, 0xAA, 0x20E28u },
            { "seq m6", 6, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0x1234u, 0, 0, 0xAA,
              0x20D6Cu, 0u, 0u, 0xAA, 1, 0xAA, 0x20D6Cu },
            { "seq m7", 7, 0, 0u, 0u, 0x100,
              0, 0, 0u, 0x1234u, 0, 0, 0xAA,
              0x1234u, 0u, 0u, 0xAA, 1, 0xAA, 0x1234u },
        };
        unsigned int i;

        for (i = 0; i < 19; i++) {
            memset(mem, 0, sizeof mem);
            memset(slot, 0, sizeof slot);
            slot[0x1A] = (uint8_t)rows[i].mode;
            put32(slot, 0, (uint32_t)rows[i].vx);
            /* vy starts at its expectation: every path but
             * mode 0/3, which set it, must keep it. */
            put32(slot, 4, rows[i].evy);
            put32(slot, 0x0C, rows[i].px);
            put32(slot, 0x10, rows[i].py);
            put32(slot, 0x4A, rows[i].tgt);
            mem[rows[i].tgt] = rows[i].t0;
            mem[rows[i].tgt + 1] = rows[i].t1;
            put32(slot, 0x58, rows[i].s58);
            put32(slot, 0x5C, rows[i].s5c);
            put32(slot, 0x1C, (uint32_t)rows[i].i1);
            put32(slot, 0x20, (uint32_t)rows[i].i2);
            slot[0x26] = rows[i].pre26;
            slot[0x27] = 0xAA;
            slot[0x24] = 0xBB;
            sis_seqstep(slot, mem);
            check(get32(slot, 0x5C) == rows[i].ex, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(slot[0x26] == rows[i].e26, rows[i].tag);
            check(slot[0x25] == rows[i].e25, rows[i].tag);
            check(slot[0x27] == rows[i].e27, rows[i].tag);
            check(slot[0x24] == 0, rows[i].tag);
            check(get32(slot, 0x58) == rows[i].e58, rows[i].tag);
        }
    }
    {
        /* Tilt adds slope velocity per support flag. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x20];
        static const struct {
            const char *tag;
            uint8_t foff;
            uint8_t fval;
            uint8_t f9f;
            uint8_t fa1;
            uint16_t h0a;
            uint32_t ex;
            uint32_t ey;
        } rows[10] = {
            { "tlt t1", 0x02, 1, 2, 0, 5, 0x2BE8u, 0x7D0u },
            { "tlt t2", 0x04, 1, 0, 5, 5, 0x3E8u, 0xFFFFDFD0u },
            { "tlt t3", 0x06, 1, 5, 0, 5, 0xFFFFDBE8u, 0x7D0u },
            { "tlt t4", 0x08, 1, 0, 2, 5, 0x3E8u, 0x2FD0u },
            { "tlt t5", 0x00, 1, 2, 5, 5, 0x2BE8u, 0xFFFFDFD0u },
            { "tlt t6", 0x00, 2, 5, 6, 5, 0xFFFFDBE8u, 0xFFFFDBD0u },
            { "tlt t7", 0x00, 4, 6, 2, 5, 0xFFFFD7E8u, 0x2FD0u },
            { "tlt t8", 0x00, 8, 2, 3, 5, 0x2BE8u, 0x2BD0u },
            { "tlt t0", 0x00, 0, 0, 0, 5, 0x3E8u, 0x7D0u },
            { "tlt tflat", 0x02, 1, 2, 0, 0, 0x3E8u, 0x7D0u },
        };
        unsigned int i;

        for (i = 0; i < 10; i++) {
            memset(mem, 0, sizeof mem);
            tlt_base(mem, 0x100, slot, 1000, 2000);
            mem[0x100 + rows[i].foff] = rows[i].fval;
            mem[0x100 + 0x35] = rows[i].f9f;
            mem[0x100 + 0x37] = rows[i].fa1;
            put16(mem, 0x100 + 0x0A, rows[i].h0a);
            sis_tilt(slot, mem, 0x100, 0x300);
            check(get32(slot, 0) == rows[i].ex, rows[i].tag);
            check(get32(slot, 4) == rows[i].ey, rows[i].tag);
        }
    }
    {
        /* Hole trigger captures the marble in the box. */
        static uint8_t mem[0x700];
        static uint8_t slot[0x100];
        static const struct {
            const char *tag;
            uint8_t lvl;
            uint8_t r18;
            uint8_t r1a;
            uint16_t rx;
            uint16_t ry;
            int16_t p90;
            int16_t p92;
            uint8_t e1a;
            uint32_t e1c;
            uint8_t e25;
            uint8_t e24;
            uint8_t m1a;
            uint8_t m57;
            uint8_t latch;
        } rows[5] = {
            { "hol hit", 4, 1, 0, 100, 200, 102, 203,
              2, 0x22546u, 4, 0, 0x0B, 0x66, 0x3E },
            { "hol miss", 4, 1, 0, 100, 200, 200, 203,
              0, 0u, 0, 0, 0, 0, 0 },
            { "hol dead", 4, 0, 0, 100, 200, 102, 203,
              0, 0u, 0, 0, 0, 0, 0 },
            { "hol mode", 4, 1, 1, 100, 200, 102, 203,
              1, 0u, 0, 0, 0, 0, 0 },
            { "hol lvl", 3, 1, 0, 100, 200, 102, 203,
              0, 0u, 0, 0, 0, 0, 0 },
        };
        struct sis_holes hh;
        unsigned int i;
        unsigned int k;

        for (i = 0; i < 5; i++) {
            memset(mem, 0, sizeof mem);
            memset(slot, 0, sizeof slot);
            mem[0x500] = rows[i].lvl;
            put16(mem, 0x100 + 0x26, (uint16_t)rows[i].p90);
            put16(mem, 0x100 + 0x28, (uint16_t)rows[i].p92);
            for (k = 0; k < 10; k++)
                mem[0x400 + k * 0x38 + 0x18] = 0;
            mem[0x400 + 0x18] = rows[i].r18;
            mem[0x400 + 0x1A] = rows[i].r1a;
            put16(mem, 0x400 + 0x0C, rows[i].rx);
            put16(mem, 0x400 + 0x10, rows[i].ry);
            hh.mem = mem;
            hh.disp = 0x100;
            hh.lvl = 0x500;
            hh.rec = 0x400;
            hh.dis = 0x10;
            hh.latch = 0x11;
            sis_holes(slot, &hh);
            check(mem[0x400 + 0x1A] == rows[i].e1a, rows[i].tag);
            check(get32(mem, 0x400 + 0x1C) == rows[i].e1c,
                  rows[i].tag);
            check(mem[0x400 + 0x25] == rows[i].e25, rows[i].tag);
            check(mem[0x400 + 0x24] == rows[i].e24, rows[i].tag);
            check(slot[0x1A] == rows[i].m1a, rows[i].tag);
            check(slot[0x57] == rows[i].m57, rows[i].tag);
            check(mem[0x11] == rows[i].latch, rows[i].tag);
        }
    }
    {
        /* Absolute helpers on both signs and zero. */
        check(sis_abs32(-5) == 5, "abs32 neg");
        check(sis_abs32(5) == 5, "abs32 pos");
        check(sis_abs32(0) == 0, "abs32 zero");
        check(sis_negabs32(5) == -5, "nabs32 pos");
        check(sis_negabs32(-5) == -5, "nabs32 neg");
        check(sis_negabs32(0) == 0, "nabs32 zero");
    }
    {
        /* Each bounce direction, the quiet floor, and the
         * sign noop that sets no flags. */
        static uint8_t mem[0x500];
        static uint8_t slot[0x20];
        static const struct {
            const char *tag;
            uint8_t foff;
            uint8_t fval;
            uint16_t g9e;
            uint16_t ga0;
            int16_t d69a;
            int16_t d69c;
            int32_t vx;
            int32_t vy;
            uint32_t ex;
            uint32_t ey;
            uint32_t ec;
            uint32_t ed;
            uint8_t f66;
            uint8_t f68;
            uint8_t latch;
        } rows[18] = {
            { "bnc b1a", 0x02, 1, 2, 7, 0, 0, -100, 50,
              100u, 50u, 0xAAAAAAAAu, 0u, 1, 0, 0x34 },
            { "bnc b1b", 0x06, 3, 7, 7, 1, 0, -100, 50,
              100u, 50u, 0xAAAAAAAAu, 0u, 1, 0, 0x34 },
            { "bnc b2a", 0x04, 1, 7, 5, 0, 0, 50, 100,
              50u, 0xFFFFFF9Cu, 0u, 0xBBBBBBBBu, 0, 1, 0x34 },
            { "bnc b2b", 0x08, 3, 7, 7, 0, -1, 50, 100,
              50u, 0xFFFFFF9Cu, 0u, 0xBBBBBBBBu, 0, 1, 0x34 },
            { "bnc b3a", 0x06, 1, 5, 7, 0, 0, 100, 50,
              0xFFFFFF9Cu, 50u, 0xAAAAAAAAu, 0u, 1, 0, 0x34 },
            { "bnc b3b", 0x02, 3, 7, 7, -1, 0, 100, 50,
              0xFFFFFF9Cu, 50u, 0xAAAAAAAAu, 0u, 1, 0, 0x34 },
            { "bnc b4a", 0x08, 1, 7, 2, 0, 0, 50, -100,
              50u, 100u, 0u, 0xBBBBBBBBu, 0, 1, 0x34 },
            { "bnc b4b", 0x04, 3, 7, 7, 0, 1, 50, -100,
              50u, 100u, 0u, 0xBBBBBBBBu, 0, 1, 0x34 },
            { "bnc b5a", 0x00, 1, 2, 5, 0, 0, -100, 100,
              100u, 0xFFFFFF9Cu, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b5b", 0x00, 0x40, 7, 7, 5, 3, -100, 100,
              100u, 0xFFFFFF9Cu, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b6a", 0x00, 2, 5, 6, 0, 0, -100, 100,
              0xFFFFFF9Cu, 0xFFFFFF9Cu, 0u, 0xBBBBBBBBu,
              0, 1, 0x34 },
            { "bnc b6b", 0x00, 0x80, 7, 7, 2, 3, -100, 100,
              0xFFFFFF9Cu, 0xFFFFFF9Cu, 0u, 0xBBBBBBBBu,
              0, 1, 0x34 },
            { "bnc b7a", 0x00, 4, 5, 2, 0, 0, 100, -100,
              0xFFFFFF9Cu, 100u, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b7b", 0x00, 0x10, 7, 7, 2, 3, 100, -100,
              0xFFFFFF9Cu, 100u, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b8a", 0x00, 8, 2, 3, 0, 0, -100, -100,
              100u, 100u, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc b8b", 0x00, 0x20, 7, 7, 2, 3, -100, -100,
              100u, 100u, 0xAAAAAAAAu, 0xBBBBBBBBu,
              1, 1, 0x34 },
            { "bnc none", 0x00, 0, 7, 7, 0, 0, -100, 100,
              0xFFFFFF9Cu, 100u, 0u, 0u, 0, 0, 0 },
            { "bnc noop", 0x02, 1, 2, 7, 0, 0, 100, 50,
              100u, 50u, 0u, 0u, 0, 0, 0 },
        };
        struct sis_bounce sp;
        unsigned int i;

        for (i = 0; i < 18; i++) {
            memset(mem, 0, sizeof mem);
            bnc_base(mem, 0x100, slot, rows[i].vx, rows[i].vy);
            mem[0x100 + rows[i].foff] = rows[i].fval;
            put16(mem, 0x100 + 0x34, rows[i].g9e);
            put16(mem, 0x100 + 0x36, rows[i].ga0);
            put16(mem, 0x100 + 0x30,
                  (uint16_t)(100 + rows[i].d69a));
            put16(mem, 0x100 + 0x32,
                  (uint16_t)(200 + rows[i].d69c));
            sp.mem = mem;
            sp.disp = 0x100;
            sp.dis = 0x10;
            sp.latch = 0x11;
            sp.f66 = 0x20;
            sp.f68 = 0x21;
            sis_bounce(slot, &sp);
            check(get32(slot, 0) == rows[i].ex, rows[i].tag);
            check(get32(slot, 4) == rows[i].ey, rows[i].tag);
            check(get32(slot, 0x0C) == rows[i].ec, rows[i].tag);
            check(get32(slot, 0x10) == rows[i].ed, rows[i].tag);
            check(mem[0x20] == rows[i].f66, rows[i].tag);
            check(mem[0x21] == rows[i].f68, rows[i].tag);
            check(mem[0x11] == rows[i].latch, rows[i].tag);
        }
    }

    {
        /* Animation choice: subtype 7 is fixed, 8 and 9 read
         * the velocity signs, anything else keeps +0x1C. */
        static uint8_t slot[0x100];
        static const struct {
            const char *tag;
            int c;
            int vx;
            int vy;
            uint32_t exp;
        } rows[] = {
            { "pick s7", 7, 0, 0, 0x00021F72u },
            { "pick s8a", 8, 0, -5, 0x00021A32u },
            { "pick s8b", 8, -2, 0, 0x000219EAu },
            { "pick s8c", 8, 0, 0, 0x0002194Eu },
            { "pick s8d", 8, 5, 0, 0x0002197Au },
            { "pick s8e", 8, 0, 5, 0x000219B2u },
            { "pick s9a", 9, 0, -5, 0x00021EB6u },
            { "pick s9b", 9, -2, 0, 0x00021DC6u },
            { "pick s9c", 9, 0, 0, 0x00021F06u },
            { "pick s9d", 9, 5, 0, 0x00021D4Eu },
            { "pick s9e", 9, 0, 5, 0x00021E3Eu },
            { "pick s6", 6, 0, 0, 0x00001234u },
            { "pick s10", 10, 0, 0, 0x00001234u },
        };
        unsigned int i;

        for (i = 0; i < 13; i++) {
            memset(slot, 0, sizeof slot);
            slot[0x25] = (uint8_t)rows[i].c;
            put16(slot, 0, (uint16_t)(int16_t)rows[i].vx);
            put16(slot, 4, (uint16_t)(int16_t)rows[i].vy);
            put32(slot, 0x1C, 0x1234u);
            sis_seqpick(slot);
            check(get32(slot, 0x1C) == rows[i].exp, rows[i].tag);
        }
    }
    {
        /* Close-enemy test: live neighbors within 12 hit;
         * dead, caught, missing, and self records do not. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            uint8_t live;
            uint8_t mode;
            uint16_t x;
            uint16_t y;
            int self;
            int second;
            int exp;
        } rows[] = {
            { "over hit", 1, 0, 100, 200, 0, 0, 1 },
            { "over miss", 1, 0, 100, 200, 0, 0, 0 },
            { "over mode", 1, 2, 100, 200, 0, 0, 0 },
            { "over dead", 0, 0, 100, 200, 0, 0, 0 },
            { "over self", 1, 0, 100, 200, 1, 0, 0 },
            { "over second", 0, 0, 0, 0, 0, 1, 1 },
        };
        unsigned int i;

        for (i = 0; i < 6; i++) {
            uint8_t *slot = mem + 0x400;
            int16_t px = (i == 1) ? 200 : 105;
            int16_t py = (i == 1) ? 200 : 203;
            int got;

            memset(mem, 0, sizeof mem);
            mem[0x800 + 0x18] = rows[i].live;
            mem[0x800 + 0x1A] = rows[i].mode;
            put16(mem, 0x800 + 0x0C, rows[i].x);
            put16(mem, 0x800 + 0x10, rows[i].y);
            if (rows[i].second) {
                mem[0x828 + 0x18] = 1;
                put16(mem, 0x828 + 0x0C, 50);
                put16(mem, 0x828 + 0x10, 60);
                px = 55;
                py = 62;
            }
            if (rows[i].self)
                slot = mem + 0x800;
            got = sis_foe_overlap(slot, mem, 0x800, px, py);
            check(got == rows[i].exp, rows[i].tag);
        }
    }
    {
        /* Solid-map test: open cells pass, wall bits and
         * out-of-range points read solid. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            int16_t x;
            int16_t y;
            int exp;
        } rows[] = {
            { "map open", 0x2D0, 0x2D8, 0 },
            { "map solid", 0x300, 0x2D0, 1 },
            { "map oorx", 0, 0x300, 1 },
            { "map oory", 0x300, 0, 1 },
        };
        unsigned int i;

        memset(mem, 0, sizeof mem);
        foe_tables(mem);
        for (i = 0; i < 4; i++)
            check(sis_bitmap(mem, 0x200, rows[i].x, rows[i].y) ==
                  rows[i].exp, rows[i].tag);
    }
    {
        /* Blocked test: a record or a wall blocks, an open
         * cell with no neighbor is clear. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            uint8_t live;
            uint16_t rx;
            uint16_t ry;
            uint16_t px;
            uint16_t py;
            int exp;
        } rows[] = {
            { "hit rec", 1, 100, 200, 102, 203, 1 },
            { "hit wall", 0, 0, 0, 0x300, 0x2D0, 1 },
            { "hit clear", 0, 0, 0, 0x2D0, 0x2D8, 0 },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;

            memset(mem, 0, sizeof mem);
            foe_tables(mem);
            mem[0x800 + 0x18] = rows[i].live;
            put16(mem, 0x800 + 0x0C, rows[i].rx);
            put16(mem, 0x800 + 0x10, rows[i].ry);
            put16(slot, 0x0C, rows[i].px);
            put16(slot, 0x10, rows[i].py);
            check(sis_collide(slot, mem, 0x800, 0x200) ==
                  rows[i].exp, rows[i].tag);
        }
    }
    {
        /* One step: the table displacement moves the position
         * and becomes the velocity, quartered for subtype 7. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            uint8_t idx;
            uint8_t sub;
            uint32_t evx;
            uint32_t evy;
            uint32_t epx;
            uint32_t epy;
        } rows[] = {
            { "step idx0", 0, 0, 0x00040000u, 0x00000000u,
              0x00140000u, 0x00200000u },
            { "step idx5", 5, 0, 0xFFFE7800u, 0x0003B300u,
              0x000E7800u, 0x0023B300u },
            { "step idx3m7", 3, 7, 0x00006200u, 0x0000ECC0u,
              0x00118800u, 0x0023B300u },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;

            memset(mem, 0, sizeof mem);
            foe_tables(mem);
            slot[0x26] = rows[i].idx;
            slot[0x25] = rows[i].sub;
            put32(slot, 0x0C, 0x100000u);
            put32(slot, 0x10, 0x200000u);
            sis_stepvel(slot, mem, 0x220, 0x240);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(get32(slot, 0x0C) == rows[i].epx, rows[i].tag);
            check(get32(slot, 0x10) == rows[i].epy, rows[i].tag);
        }
    }

    {
        /* Placement search, twelve tries: a clear first step
         * keeps its facing, a boxed enemy stops at 0x10, and a
         * blocked start turns until a free cell is found. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            uint8_t idx;
            uint32_t px;
            uint32_t py;
            uint8_t eidx;
            uint32_t evx;
            uint32_t evy;
            uint32_t epx;
            uint32_t epy;
        } rows[] = {
            { "try12 third", 4, 0x02D40000u, 0x02D80000u,
              4, 0x00000000u, 0x00040000u,
              0x02D40000u, 0x02D80000u },
            { "try12 give", 5, 0u, 0u,
              0x10, 0u, 0u, 0u, 0u },
            { "try12 retry", 4, 0x02E00000u, 0x02D80000u,
              8, 0xFFFC0000u, 0u,
              0x02E00000u, 0x02D80000u },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;
            struct sis_foe f = { mem, 0x600, 0x700, 0x60F,
                                 0x800, 0x200, 0x220, 0x240 };

            memset(mem, 0, sizeof mem);
            foe_tables(mem);
            slot[0x26] = rows[i].idx;
            slot[0x25] = 0;
            put32(slot, 0x0C, rows[i].px);
            put32(slot, 0x10, rows[i].py);
            sis_retry12(slot, &f);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(get32(slot, 0x0C) == rows[i].epx, rows[i].tag);
            check(get32(slot, 0x10) == rows[i].epy, rows[i].tag);
        }
    }
    {
        /* Placement search, nine tries: same outcomes with a
         * smaller budget, plus the revisit skip when the
         * facing index cycles back to its start. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            uint8_t idx;
            uint32_t px;
            uint32_t py;
            uint8_t eidx;
            uint32_t evx;
            uint32_t evy;
            uint32_t epx;
            uint32_t epy;
        } rows[] = {
            { "try9 third", 4, 0x02D40000u, 0x02D80000u,
              4, 0x00000000u, 0x00040000u,
              0x02D40000u, 0x02D80000u },
            { "try9 skip", 12, 0x02D00000u, 0x02D80000u,
              0, 0x00040000u, 0u,
              0x02D00000u, 0x02D80000u },
            { "try9 give", 5, 0u, 0u,
              0x10, 0u, 0u, 0u, 0u },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;
            struct sis_foe f = { mem, 0x600, 0x700, 0x60F,
                                 0x800, 0x200, 0x220, 0x240 };

            memset(mem, 0, sizeof mem);
            foe_tables(mem);
            slot[0x26] = rows[i].idx;
            slot[0x25] = 0;
            put32(slot, 0x0C, rows[i].px);
            put32(slot, 0x10, rows[i].py);
            sis_retry9(slot, &f);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(get32(slot, 0x0C) == rows[i].epx, rows[i].tag);
            check(get32(slot, 0x10) == rows[i].epy, rows[i].tag);
        }
    }

    {
        /* Wander: subtype 7 turns narrowly, other subtypes pick
         * a facing pair by motion, and subtype 9 can roll a
         * full stop. The seed walks are pinned too. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            uint8_t sub;
            uint32_t vx;
            uint16_t seed;
            uint8_t eidx;
            uint32_t evx;
            uint32_t evy;
            uint16_t eseed;
        } rows[] = {
            { "jit sub7", 7, 0u, 0x1234u,
              0, 0x00010000u, 0u, 0x8D13u },
            { "jit else0", 0, 0u, 0x1234u,
              0, 0x00040000u, 0u, 0x4689u },
            { "jit elsepos", 0, 0x00010000u, 0x1234u,
              0, 0x00040000u, 0u, 0x4689u },
            { "jit zero", 9, 0u, 1u,
              0x10, 0u, 0u, 0x0020u },
        };
        unsigned int i;

        for (i = 0; i < 4; i++) {
            uint8_t *slot = mem + 0x400;
            struct sis_foe f = { mem, 0x600, 0x700, 0x60F,
                                 0x800, 0x200, 0x220, 0x240 };

            memset(mem, 0, sizeof mem);
            foe_tables(mem);
            put16(mem, 0x600, rows[i].seed);
            slot[0x1A] = 0;
            slot[0x25] = rows[i].sub;
            put32(slot, 0, rows[i].vx);
            put32(slot, 0x0C, 0x02D00000u);
            put32(slot, 0x10, 0x02D80000u);
            sis_jitter(slot, &f);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == rows[i].evy, rows[i].tag);
            check(get32(slot, 0x0C) == 0x02D00000u,
                  rows[i].tag);
            check(get32(slot, 0x10) == 0x02D80000u,
                  rows[i].tag);
            check(get16(mem, 0x600) == rows[i].eseed,
                  rows[i].tag);
        }
    }
    {
        /* Chase: the closest live slot sets the facing ladder,
         * then the nine-try search probes the move. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            uint8_t sub;
            uint32_t s0x;
            uint32_t s0y;
            uint8_t eidx;
            uint32_t evx;
        } rows[] = {
            { "seek pick", 0, 0x02D50000u, 0x02DA0000u,
              0, 0x00040000u },
            { "seek lad7", 7, 0x02D00000u, 0x02D80000u,
              0, 0x00010000u },
            { "seek lad7q", 7, 0x02D20000u, 0x02DC0000u,
              0x10, 0u },
        };
        unsigned int i;

        for (i = 0; i < 3; i++) {
            uint8_t *slot = mem + 0x400;
            struct sis_foe f = { mem, 0x600, 0x700, 0x60F,
                                 0x800, 0x200, 0x220, 0x240 };

            memset(mem, 0, sizeof mem);
            foe_tables(mem);
            mem[0x60F] = 3;
            mem[0x700 + 0x18] = 1;
            put32(mem, 0x700 + 0x0C, rows[i].s0x);
            put32(mem, 0x700 + 0x10, rows[i].s0y);
            mem[0x700 + 0xE2 + 0x18] = 1;
            put32(mem, 0x700 + 0xE2 + 0x0C, 0x02E00000u);
            put32(mem, 0x700 + 0xE2 + 0x10, 0x02E00000u);
            slot[0x25] = rows[i].sub;
            put32(slot, 0x0C, 0x02D00000u);
            put32(slot, 0x10, 0x02D80000u);
            sis_seek(slot, &f);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
            check(get32(slot, 4) == 0u, rows[i].tag);
            check(get32(slot, 0x0C) == 0x02D00000u,
                  rows[i].tag);
            check(get32(slot, 0x10) == 0x02D80000u,
                  rows[i].tag);
        }
    }

    {
        /* Behavior switch: negative modes rest, mode 0
         * wanders, mode 1 chases, and mode 2 writes the
         * subtype sequence directly. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            int mode;
            uint8_t sub;
            uint32_t vx;
            uint16_t seed;
            int chase;
            uint8_t eidx;
            uint32_t eseq;
            uint32_t evx;
        } rows[] = {
            { "face neg", -1, 0, 0u, 0x1234u, 0,
              0, 0x00001234u, 0u },
            { "face jit", 0, 0, 0u, 0x1234u, 0,
              0, 0x00001234u, 0x00040000u },
            { "face seek", 1, 8, 0x00020000u, 0x1234u, 1,
              0, 0x0002197Au, 0x00040000u },
            { "face sub7", 2, 7, 0u, 0u, 0,
              0, 0x00021F8Au, 0u },
            { "face sub8", 2, 8, 0u, 0u, 0,
              0, 0x00021A62u, 0u },
            { "face subx", 2, 4, 0u, 0u, 0,
              0, 0x00021EFEu, 0u },
            { "face idle", 7, 0, 0u, 0u, 0,
              0, 0x00001234u, 0u },
        };
        unsigned int i;

        for (i = 0; i < 7; i++) {
            uint8_t *slot = mem + 0x400;
            struct sis_foe f = { mem, 0x600, 0x700, 0x60F,
                                 0x800, 0x200, 0x220, 0x240 };

            memset(mem, 0, sizeof mem);
            foe_tables(mem);
            put16(mem, 0x600, rows[i].seed);
            slot[0x1A] = (uint8_t)rows[i].mode;
            slot[0x25] = rows[i].sub;
            put32(slot, 0, rows[i].vx);
            put32(slot, 0x0C, 0x02D00000u);
            put32(slot, 0x10, 0x02D80000u);
            put32(slot, 0x1C, 0x1234u);
            if (rows[i].chase) {
                mem[0x60F] = 1;
                mem[0x700 + 0x18] = 1;
                put32(mem, 0x700 + 0x0C, 0x02D50000u);
                put32(mem, 0x700 + 0x10, 0x02DA0000u);
            }
            sis_facing(slot, &f);
            check(slot[0x26] == rows[i].eidx, rows[i].tag);
            check(get32(slot, 0x1C) == rows[i].eseq,
                  rows[i].tag);
            check(get32(slot, 0) == rows[i].evx, rows[i].tag);
        }
    }
    {
        /* Marble capture: on level 4 a catcher takes the first
         * live record in reach, stamps it mode 2, sounds the
         * catch, and scores index 0xE plus 500. */
        static uint8_t mem[0x1000];
        static const struct {
            const char *tag;
            uint8_t lvl;
            uint8_t live;
            uint8_t mode;
            uint8_t sub;
            uint16_t p90;
            uint16_t p92;
            int second;
            uint8_t emode;
            uint32_t eseq;
            uint32_t ebc;
            uint32_t ed4;
            uint8_t eflag;
            uint8_t elatch;
        } rows[] = {
            { "take hit", 4, 1, 0, 9, 102, 203, 0,
              2, 0x00021EFEu, 0x1F4u, 0x0002242Eu,
              0x08, 0x5C },
            { "take sub7", 4, 1, 0, 7, 102, 201, 0,
              2, 0x00021F7Au, 0x1F4u, 0x0002242Eu,
              0x08, 0x5B },
            { "take sub4", 4, 1, 0, 4, 102, 203, 0,
              2, 0x00021EFEu, 0x1F4u, 0x0002242Eu,
              0x08, 0x5A },
            { "take miss", 4, 1, 0, 9, 200, 203, 0,
              0, 0u, 0u, 0u, 0, 0 },
            { "take lvl", 3, 1, 0, 9, 102, 203, 0,
              0, 0u, 0u, 0u, 0, 0 },
            { "take second", 4, 0, 0, 9, 102, 203, 1,
              0, 0u, 0x1F4u, 0x0002242Eu, 0x08, 0x5C },
        };
        unsigned int i;

        for (i = 0; i < 6; i++) {
            uint8_t *slot = mem + 0x400;
            struct sis_foe f = { mem, 0x600, 0x700, 0x60F,
                                 0x800, 0x200, 0x220, 0x240 };
            struct sis_snatch s = { mem, 0x100, 0x500, 0x800,
                                    0x10, 0x11, 0x300,
                                    0x260, 0x280 };

            memset(mem, 0, sizeof mem);
            foe_tables(mem);
            mem[0x500] = rows[i].lvl;
            slot[0x1B] = 1;
            slot[0x19] = 3;
            put16(slot, 0x6A, 0);
            put32(slot, 0xBC, 0);
            mem[0x300] = 0;
            put16(mem, 0x100 + 0x26, rows[i].p90);
            put16(mem, 0x100 + 0x28, rows[i].p92);
            mem[0x800 + 0x18] = rows[i].live;
            mem[0x800 + 0x1A] = rows[i].mode;
            mem[0x800 + 0x25] = rows[i].sub;
            put16(mem, 0x800 + 0x0C, 100);
            put16(mem, 0x800 + 0x10, 200);
            mem[0x800 + 0x19] = 0x20;
            if (rows[i].second) {
                mem[0x828 + 0x18] = 1;
                mem[0x828 + 0x1A] = 0;
                mem[0x828 + 0x25] = 9;
                put16(mem, 0x828 + 0x0C, 100);
                put16(mem, 0x828 + 0x10, 200);
                mem[0x828 + 0x19] = 0x20;
            }
            sis_snatch(slot, &s, &f);
            check(mem[0x800 + 0x1A] == rows[i].emode,
                  rows[i].tag);
            check(get32(mem, 0x800 + 0x1C) == rows[i].eseq,
                  rows[i].tag);
            check(get32(slot, 0xBC) == rows[i].ebc,
                  rows[i].tag);
            check(get32(slot, 0xD4) == rows[i].ed4,
                  rows[i].tag);
            check(mem[0x300] == rows[i].eflag, rows[i].tag);
            check(mem[0x11] == rows[i].elatch, rows[i].tag);
        }
    }

    {
        /* Caught-by-enemy scan: levels outside 1, 2, and 5
         * return 5; a dead table returns 0; a z miss returns
         * the low z byte. */
        static uint8_t mem[0x1000];
        struct sis_caught t = { mem, 0x20, 0x21, 0x500,
                                0x100, 0x10 };
        uint8_t *slot = mem + 0x800;

        snr_base(mem, 0);
        check(sis_caught(slot, &t) == 5, "catch level");
        snr_base(mem, 1);
        check(sis_caught(slot, &t) == 0, "catch dead");
        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        mem[0x304] = 0;
        mem[0x305] = 0;
        mem[0x306] = 8;
        mem[0x307] = 8;
        snr_rec(mem, 0, 1, 0, 400, 400, 0x1234, 0x300, 7);
        check(sis_caught(slot, &t) == 52, "catch miss");
    }
    {
        /* Catch on a mode-0 record: the record takes mode 2
         * and the marble velocity, and the marble parks with
         * the sequence pointer and mode 5. */
        static uint8_t mem[0x1000];
        struct sis_caught t = { mem, 0x20, 0x21, 0x500,
                                0x100, 0x10 };
        uint8_t *slot = mem + 0x800;

        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        mem[0x304] = 0;
        mem[0x305] = 0;
        mem[0x306] = 8;
        mem[0x307] = 8;
        snr_rec(mem, 0, 1, 0, 400, 400, 500, 0x300, 7);
        check(sis_caught(slot, &t) == 1, "catch hit");
        check(mem[0x500 + 0x1A] == 2, "catch mode");
        check(get32(mem, 0x500) == 0x10000u, "catch vx0");
        check(get32(mem, 0x51C) == 0x10000u, "catch vx1c");
        check(get32(mem, 0x504) == 0x20000u, "catch vy4");
        check(get32(mem, 0x520) == 0x20000u, "catch vy20");
        check(get16(mem, 0x556) == 3, "catch idx");
        check(get32(slot, 0) == 0u, "catch stopx");
        check(get32(slot, 4) == 0u, "catch stopy");
        check(get32(slot, 0x0C) == 0x11111111u, "catch posx");
        check(get32(slot, 0x10) == 0x22222222u, "catch posy");
        check(slot[0x1A] == 5, "catch smode");
        check(slot[0x5F] == 0, "catch s5f");
        check(slot[0x60] == 2, "catch s60");
        check(get32(slot, 0x5A) == 0x20FB6u, "catch seq");
        check(slot[0x56] == 0x32, "catch s56");
        check(mem[0x21] == 0, "catch quiet");
    }
    {
        /* A mode-1 record already carrying this marble only
         * copies the velocity and reports the catch. */
        static uint8_t mem[0x1000];
        struct sis_caught t = { mem, 0x20, 0x21, 0x500,
                                0x100, 0x10 };
        uint8_t *slot = mem + 0x800;

        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        mem[0x304] = 0;
        mem[0x305] = 0;
        mem[0x306] = 8;
        mem[0x307] = 8;
        snr_rec(mem, 0, 1, 1, 400, 400, 500, 0x300, 3);
        check(sis_caught(slot, &t) == 1, "catch riding");
        check(mem[0x500 + 0x1A] == 1, "catch kept");
        check(get32(slot, 0) == 0x10000u, "catch keptvx");
        check(slot[0x1A] == 1, "catch keptmode");
        check(get16(mem, 0x556) == 3, "catch keptidx");
        check(mem[0x21] == 0, "catch keptquiet");
    }
    {
        /* A mode-1 record carrying another marble captures
         * this one through the sequence-pointer branch. */
        static uint8_t mem[0x1000];
        struct sis_caught t = { mem, 0x20, 0x21, 0x500,
                                0x100, 0x10 };
        uint8_t *slot = mem + 0x800;

        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        mem[0x304] = 0;
        mem[0x305] = 0;
        mem[0x306] = 8;
        mem[0x307] = 8;
        snr_rec(mem, 0, 1, 1, 400, 400, 500, 0x300, 9);
        check(sis_caught(slot, &t) == 1, "catch steal");
        check(get32(slot, 0) == 0u, "catch stealvx");
        check(slot[0x1A] == 5, "catch stealmode");
        check(get32(slot, 0x5A) == 0x20FB6u, "catch stealseq");
        check(get16(mem, 0x556) == 3, "catch stealidx");
        check(mem[0x21] == 0, "catch stealquiet");
    }
    {
        /* A non-sequence marble mode takes the sound branch:
         * the catch stages 0x39 and plants the other pointer. */
        static uint8_t mem[0x1000];
        struct sis_caught t = { mem, 0x20, 0x21, 0x500,
                                0x100, 0x10 };
        uint8_t *slot = mem + 0x800;

        snr_base(mem, 1);
        snr_marble(mem, 4, 3);
        mem[0x304] = 0;
        mem[0x305] = 0;
        mem[0x306] = 8;
        mem[0x307] = 8;
        snr_rec(mem, 0, 1, 0, 400, 400, 500, 0x300, 7);
        check(sis_caught(slot, &t) == 1, "catch sound");
        check(mem[0x21] == 0x39, "catch staged");
        check(get32(slot, 0x5A) == 0x20FAAu, "catch altseq");
        check(slot[0x1A] == 5, "catch sndmode");
    }
    {
        /* A mode-5 marble keeps its state: the record still
         * takes the velocity, but no pointer or mode moves. */
        static uint8_t mem[0x1000];
        struct sis_caught t = { mem, 0x20, 0x21, 0x500,
                                0x100, 0x10 };
        uint8_t *slot = mem + 0x800;

        snr_base(mem, 1);
        snr_marble(mem, 5, 3);
        mem[0x304] = 0;
        mem[0x305] = 0;
        mem[0x306] = 8;
        mem[0x307] = 8;
        snr_rec(mem, 0, 1, 0, 400, 400, 500, 0x300, 9);
        check(sis_caught(slot, &t) == 1, "catch parked");
        check(slot[0x1A] == 5, "catch staymode");
        check(get16(mem, 0x556) == 9, "catch stayidx");
        check(mem[0x21] == 0, "catch stayquiet");
        check(slot[0x56] == 0, "catch stay56");
        check(get32(slot, 0) == 0u, "catch stayvx");
    }
    {
        /* A -1 box pointer means the default 8x8 box at -4. */
        static uint8_t mem[0x1000];
        struct sis_caught t = { mem, 0x20, 0x21, 0x500,
                                0x100, 0x10 };
        uint8_t *slot = mem + 0x800;

        snr_base(mem, 1);
        snr_marble(mem, 1, 3);
        snr_rec(mem, 0, 1, 1, 400, 400, 500, 0xFFFFFFFFu, 3);
        check(sis_caught(slot, &t) == 1, "catch defbox");
        check(mem[0x500 + 0x1A] == 1, "catch defkept");
        check(get32(slot, 0) == 0x10000u, "catch defvx");
        check(slot[0x1A] == 1, "catch defmode");
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all slots tests pass\n");
    return 0;
}
