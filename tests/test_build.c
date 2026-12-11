/* Host parity tests for the sis_build display compiler. The
 * fixture image mirrors /tmp/build_model.py: five list entries
 * covering types 2, 0xF, 0x29, a culled type 2, and 0x2C. The
 * seven expected triplets come from that model, which implements
 * the same switch from the decompile. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "display.h"

static int failures = 0;

static void put16(uint8_t *mem, uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1] = (uint8_t)v;
}

static void put32(uint8_t *mem, uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1] = (uint8_t)(v >> 16);
    mem[off + 2] = (uint8_t)(v >> 8);
    mem[off + 3] = (uint8_t)v;
}

int main(void)
{
    static uint8_t mem[2048];
    static uint16_t fa[256];
    static uint16_t fe[256];
    static uint16_t f6[256];
    static int16_t ix[64];
    static int16_t ib[64];
    static uint8_t list[8] = { 1, 2, 3, 0, 4, 0xFF, 0xFF, 0xFF };
    struct sis_bpage pg[2];
    struct sis_btables t;
    struct sis_ext_tables xt;
    static const uint8_t erec[24] = {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0x00, 0x10, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x10,
        0x00, 0x00
    };
    static const uint8_t frec[32] = {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x00, 0x00, 0x00, 0x10,
        0x00, 0x10, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00,
        0, 0, 0, 0, 0, 0, 0, 0
    };
    static const uint8_t wram[16] = {
        0x00, 0x10, 0x00, 0x20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
    };
    static const uint8_t *const effe[8] = {
        erec, erec, NULL, NULL, NULL, NULL, NULL, NULL
    };
    static const uint8_t *const f0ba[8] = {
        frec, NULL, NULL, NULL, NULL, NULL, NULL, NULL
    };
    static const uint16_t want[][3] = {
        { 0x2A01, 0x07A0, 0x0963 },
        { 0x0101, 0x8340, 0x0260 },
        { 0x3A03, 0x07C0, 0x0584 },
        { 0x0102, 0x8320, 0x0240 },
        { 0x2205, 0x07E0, 0x05A5 },
        { 0x0401, 0x0300, 0x0801 },
        { 0x0403, 0x0400, 0x0801 }
    };
    uint16_t count = 0;
    int status;
    int i;

    memset(mem, 0, sizeof mem);
    put32(mem, 0x00, 0x100);
    put32(mem, 0x04, 0x140);
    put32(mem, 0x08, 0x180);
    put32(mem, 0x0C, 0x1C0);
    put32(mem, 0x10, 0x1E0);
    mem[0x100] = 0x2C;
    mem[0x140] = 2;
    mem[0x180] = 0x0F;
    mem[0x1C0] = 0x29;
    mem[0x1E0] = 2;
    mem[0x1E1] = 1;
    put32(mem, 0x200, 0x240);
    put32(mem, 0x204, 0x250);
    mem[0x240 + 0x1C] = 1;
    mem[0x240 + 0x18] = 2;
    put16(mem, 0x240 + 0x1E, 0x20);
    put16(mem, 0x240 + 0x20, 0x30);
    put32(mem, 0x240 + 0x5A, 0x300);
    put16(mem, 0x240 + 0x38, 0x101);
    put16(mem, 0x240 + 0x3A, 0x02);
    put16(mem, 0x240 + 0x3C, 0x03);
    mem[0x250 + 0x1C] = 1;
    mem[0x250 + 0x18] = 2;
    put16(mem, 0x250 + 0x1E, 0x500);
    put16(mem, 0x250 + 0x20, 0x30);
    put32(mem, 0x250 + 0x5A, 0x300);
    put32(mem, 0x280, 0x2C0);
    put16(mem, 0x2C0 + 0x22, 0x10);
    put16(mem, 0x2C0 + 0x20, 0x20);
    put32(mem, 0x2C0 + 0x1C, 0x340);
    put16(mem, 0x2C0 + 0x26, 0x102);
    put16(mem, 0x2C0 + 0x28, 0x01);
    put16(mem, 0x2C0 + 0x2A, 0x02);
    put16(mem, 0x400, 0x200);
    put16(mem, 0x402, 0x300);
    put16(mem, 0x408, 0x400);
    put32(mem, 0x440, 0x380);
    put16(mem, 0x444, 0x20);
    put16(mem, 0x446, 0x10);
    mem[0x300] = 4;
    mem[0x301] = 6;
    put32(mem, 0x308, 0x3A0);
    mem[0x340] = 4;
    mem[0x341] = 6;
    put32(mem, 0x348, 0x3B0);
    mem[0x380] = 4;
    mem[0x381] = 6;
    put32(mem, 0x388, 0x3C0);
    mem[0x3A0] = 1;
    mem[0x3A1] = 1;
    mem[0x3A2] = 3;
    mem[0x3A3] = 5;
    mem[0x3A4] = 0x02;
    mem[0x3A5] = 0x01;
    mem[0x3B0] = 1;
    mem[0x3B1] = 2;
    mem[0x3B2] = 4;
    mem[0x3B3] = 6;
    mem[0x3B4] = 0x02;
    mem[0x3B5] = 0x03;
    mem[0x3C0] = 1;
    mem[0x3C1] = 3;
    mem[0x3C2] = 5;
    mem[0x3C3] = 7;
    mem[0x3C4] = 0x02;
    mem[0x3C5] = 0x05;

    memset(&t, 0, sizeof t);
    t.mem = mem;
    t.idmap = 0x0;
    t.effe = 0x200;
    t.f0ba = 0x280;
    t.t1658 = 0x440;
    t.ta09c = 0x400;
    memset(&xt, 0, sizeof xt);
    xt.effe = effe;
    xt.f0ba = f0ba;
    xt.w1658 = wram;
    pg[0].fa = fa;
    pg[0].fe = fe;
    pg[0].f6 = f6;
    pg[0].ix = ix;
    pg[0].ib = ib;

    status = sis_build(&t, list, 0x08, 1, &xt, pg, &count);
    if (count != 7) {
        printf("FAIL count: got %u want 7\n", count);
        failures++;
    } else {
        printf("ok count 7\n");
    }
    /* The trailing culled type-2 leaves its cull code; the 0x2C
     * path's own 0x40|count is visible mid-run in the triplets. */
    if (status != -64) {
        printf("FAIL status: got %x want ffffffc0\n", status);
        failures++;
    } else {
        printf("ok status ffffffc0\n");
    }
    for (i = 0; i < 7; ++i) {
        if (fa[i] != want[i][0] || fe[i] != want[i][1] ||
            f6[i] != want[i][2]) {
            printf("FAIL row %d: got %04x %04x %04x want %04x %04x %04x\n",
                   i, fa[i], fe[i], f6[i],
                   want[i][0], want[i][1], want[i][2]);
            failures++;
        } else {
            printf("ok row %d -> %04x %04x %04x\n", i, fa[i], fe[i],
                   f6[i]);
        }
        if (ib[i] != i) {
            printf("FAIL index %d: got %d\n", i, ib[i]);
            failures++;
        }
    }
    for (i = 0; i < 56; ++i) {
        if (ix[i] != i) {
            printf("FAIL ix %d: got %d\n", i, ix[i]);
            failures++;
            break;
        }
    }
    if (failures == 0) {
        printf("ok index words\n");
    }

    /* The sort path, which the run above skips with nosort = 1.
     * That omission is how project-sisyphus-r8ic survived: this
     * was the only sis_build test and it disabled the sort, so
     * the inverted swap condition in sis_sort_by never ran here.
     *
     * This asserts only that the path is live: the sorted build
     * must leave a different list order than the unsorted one.
     * The passes' exact behavior is pinned next door in
     * test_olist.c against the orders
     * tests/phosphor/diff_1a7a8.rhai measured on the board.
     *
     * It is deliberately not asserting that the sort settles.
     * Three bubble passes at strides 1, 2 and 3 are a partial
     * sort network, and the board shows it does not: the same
     * five-entry order needs a second sequence to finish. */
    {
        static uint8_t sorted[8] = { 1, 2, 3, 0, 4, 0xFF, 0xFF, 0xFF };
        static uint8_t plain[8] = { 1, 2, 3, 0, 4, 0xFF, 0xFF, 0xFF };
        int moved = 0;

        count = 0;
        (void)sis_build(&t, plain, 0x08, 1, &xt, pg, &count);
        count = 0;
        (void)sis_build(&t, sorted, 0x08, 0, &xt, pg, &count);
        for (i = 0; i < 8; ++i) {
            if (plain[i] != sorted[i]) {
                moved = 1;
            }
        }
        if (!moved) {
            printf("FAIL sort path left the list untouched\n");
            failures++;
        } else {
            printf("ok sort path reorders the list\n");
        }
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all build tests pass\n");
    return 0;
}
