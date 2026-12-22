/* Host parity tests for src/phys.c. Walker vectors come from
 * the independent Python model in /tmp/walk_model.py, which
 * drives flat-fill, tile-record, out-of-bounds, and ed62 paths
 * through one constructed fixture. The remaining routines use
 * hand-computed vectors straight from the decompile. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "phys.h"
#include "records.h"   /* sis_player_rec and the be accessors */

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

static uint16_t get16(const uint8_t *mem, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1]);
}

int main(void)
{
    /* Heap image: an out-of-range offset meets an ASan redzone
     * and aborts instead of landing in .bss padding. */
    uint8_t *mem = calloc(0x2000u, 1u);
    static int16_t sums[128];
    struct sis_wtables t;
    struct sis_pstate st;

    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    memset(mem, 0, 0x2000u);
    memset(sums, 0, sizeof sums);
    memset(&t, 0, sizeof t);
    /* Step table: four groups of three shorts. */
    put16(mem, 0x100, 0);
    put16(mem, 0x102, 2);
    put16(mem, 0x104, 8);
    put16(mem, 0x106, 0);
    put16(mem, 0x108, 100);
    put16(mem, 0x10A, (uint16_t)-16);
    put16(mem, 0x10C, 2);
    put16(mem, 0x10E, (uint16_t)-100);
    put16(mem, 0x110, 8);
    put16(mem, 0x112, 0);
    put16(mem, 0x114, 0);
    put16(mem, 0x116, 8);
    /* Bit-extract tables. */
    mem[0x200 + 7] = 0x10;
    mem[0x200 + 8] = 0x10;
    mem[0x200 + 10] = 0x10;
    put16(mem, 0x210 + 12, 0x20);
    put16(mem, 0x210 + 14, 0x30);
    mem[0x230 + 7] = 3;
    mem[0x230 + 8] = 4;
    mem[0x230 + 10] = 5;
    /* ed62 index 0x24 selects 0x50. */
    put16(mem, 0x240 + 0x24, 0x50);
    /* Extract words and longs. */
    put16(mem, 0x400 + 0x2CE, 0xF123);
    put16(mem, 0x400 + 0x5E0, 0x0100);
    put16(mem, 0x400 + 0x678, 0x5900);
    put32(mem, 0x1030, 0x12345678);
    put32(mem, 0x1040, 0xABCDEF01);
    /* Terrain record bytes. */
    mem[0x600 + 0x100] = 5;
    mem[0x600 + 0x102] = 7;
    sums[12] = 0x100;
    sums[14] = 0x120;
    t.mem = mem;
    t.wbase = 0x1000;
    t.stepA = 0x100;
    t.stepB = 0x120;
    t.ed0a = 0x200;
    t.eb3a = 0x210;
    t.ed36 = 0x230;
    t.ed62 = 0x240;
    t.tiles = 0x400;
    t.terrain = 0x600;
    t.chain = 0x300;
    t.bound = 40;
    t.sums = sums;

    /* Quantize, including a negative coordinate. */
    memset(&st, 0, sizeof st);
    st.x = 0x11;
    st.y = 0x1A;
    sis_quantize(&st);
    check(st.fx == 1 && st.tx == 2, "quantize x");
    check(st.fy == 2 && st.ty == 3, "quantize y");
    check(st.slope == 1, "quantize slope");
    st.x = -9;
    sis_quantize(&st);
    check(st.fx == 7 && st.tx == -2, "quantize negative");

    /* Direction tables land shifted exactly like the ROM bytes. */
    {
        static uint8_t slot[0x100];
        static const int8_t d4[8] = { 2, 2, 0, -2, -4, -2, 0, 4 };
        static const int8_t d5[8] = { 2, -2, -4, -2, 0, 2, 4, 0 };
        /* THE RECORD, not an image and an offset. Every check below
         * named a bare offset into the same bytes the routine was
         * already reaching through SIS_PLAYER_AT, so a wrong one here
         * was invisible on both sides. */
        struct sis_player_rec *rec = (struct sis_player_rec *)slot;

        memset(slot, 0xAA, sizeof slot);
        sis_windrose(rec, d4, d5);
        check(rec->rose_sel == 0, "windrose mode clear");
        check(rd_be16(rec->rose_x) == 0x1000, "windrose vec0 x");
        check(rd_be16(rec->rose_y) == 0x1000, "windrose vec0 y");
        check(rd_be16(rec->rose_x + 6) == 0xF000, "windrose vec3 x");
        check(rd_be16(rec->rose_z) == 0, "windrose zero pair");
    }

    /* Publish plus the modeled height walk. */
    {
        static uint8_t slot[0x100];
        static const int16_t want[16] = {
            0xE3, 0xE3, 0xE3, 0xE3, 0, 0, 0, 0,
            0xA5, 0, 0xA7, 0, 0xE0, 0x90, 0xE0, 0x90
        };
        int rebuilt;

        memset(slot, 0, sizeof slot);
        memset(&st, 0, sizeof st);
        put16(slot, 0x0C, 0xA0);
        put16(slot, 0x10, 0x60);
        rebuilt = sis_publish((const struct sis_rec_head *)slot, &st, &t);
        check(rebuilt == 1, "publish rebuilds on tile change");
        check(st.x == 0xA0 && st.tx == 20, "publish x");
        check(st.y == 0x60 && st.ty == 12, "publish y");
        for (int i = 0; i < 16; ++i) {
            if (st.cache[i] != want[i]) {
                printf("FAIL cache %d: got %04x want %04x\n", i,
                       (unsigned)(uint16_t)st.cache[i],
                       (unsigned)want[i]);
                failures++;
            }
        }
        if (failures == 0) {
            printf("ok walker cache\n");
        }
        rebuilt = sis_publish((const struct sis_rec_head *)slot, &st, &t);
        check(rebuilt == 0, "publish quiet on same tile");
    }

    /* Ground query over the modeled cache, both slopes. */
    {
        int32_t g;

        st.fx = 3;
        st.fy = 5;
        st.slope = 0;
        g = sis_ground(&st, 0, NULL);
        check(g == 0x30C000, "ground flat");
        st.slope = 1;
        g = sis_ground(&st, 0, NULL);
        check(g == 0x6EC000, "ground slope");
    }

    /* Scroll tracker: speed bonus, history shift, settle. */
    {
        static uint8_t slot[0x100];
        int32_t sv;

        memset(slot, 0, sizeof slot);
        memset(&st, 0, sizeof st);
        st.tx = 2;
        st.ty = 4;
        put32(slot, 0, 0x5000);
        put16(slot, 0x0C, 0x11);
        put16(slot, 0x10, 0x22);
        put16(slot, 0x14, 0x30);
        slot[0x16] = '/';
        sis_scroll(slot, 0, &st, 0x40, NULL);
        sv = ((int32_t)0x99 << 16) | 0xAD;
        check(get16(slot, 0x1E) == (uint16_t)(sv >> 16) &&
              get16(slot, 0x20) == (uint16_t)sv,
              "scroll history shift");
        sis_scroll(slot, 0, &st, 0x40, NULL);
        check(get16(slot, 0x1E) == (uint16_t)(sv >> 16) &&
              get16(slot, 0x22) == 0,
              "scroll settle keeps history");
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem);
        return 1;
    }
    printf("all phys tests pass\n");
    free(mem);
    return 0;
}
