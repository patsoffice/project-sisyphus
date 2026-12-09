/* Host parity tests for sis_setup (FUN_000259b4).
 * Run A (state 1) pins the full wiring on three live slots and
 * one skipped slot: level-table positions, accumulator words,
 * field clearing, windrose, scroll, orientation triplets from
 * the independent model in /tmp/setup_model.py, gate skip,
 * spawn claims, and the under-2 timer clear. Run B (state 3)
 * pins the +$58 flavor bytes. Triplets use small synthetic
 * ade/b2c tables; the algorithm itself is pinned by
 * test_orient.c against live ROM bytes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "slots.h"

#define SLOT_BASE 0x100u
#define POS_BASE 0x400u
#define STATE_ADDR 0x600u
#define COUNT_ADDR 0x602u
#define HI_ADDR 0x604u
#define LO_ADDR 0x606u
#define ADE_OFF 0x700u
#define B2C_OFF 0x760u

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

static unsigned hexval(char c)
{
    if (c >= '0' && c <= '9')
        return (unsigned)(c - '0');
    return (unsigned)(c - 'a' + 10);
}

static void unpack(uint8_t *dst, const char *hex, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        dst[i] = (uint8_t)((hexval(hex[i * 2]) << 4) | hexval(hex[i * 2 + 1]));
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

static const int8_t d4[8] = { 2, 2, 0, -2, -4, -2, 0, 4 };
static const int8_t d5[8] = { 2, -2, -4, -2, 0, 2, 4, 0 };

/* Type-1 fixture record, same shape as the olist tests. */
static const uint8_t near_rec[24] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0x00, 0x03, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00
};

static const uint8_t *const eff6[8] = {
    near_rec, near_rec, near_rec, near_rec,
    near_rec, near_rec, near_rec, near_rec
};

static const struct sis_ext_tables tables = {
    eff6, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL
};

static uint8_t mem_image[0x1000];
static struct sis_extent_head slots[SIS_OLIST_NSLOTS];
static uint8_t list[SIS_OLIST_LISTLEN];
static struct sis_pstate pst;
static struct sis_sstate sst;
static int16_t sums[128];
static struct sis_wtables wt;
static struct sis_orient orient;

static void base_mem(uint16_t state)
{
    unsigned int i;

    memset(mem_image, 0, sizeof mem_image);
    memset(slots, 0, sizeof slots);
    memset(list, 0, sizeof list);
    memset(&pst, 0, sizeof pst);
    memset(&sst, 0, sizeof sst);
    memset(sums, 0, sizeof sums);
    pst.tx = 99;
    pst.ty = 99;
    for (i = 0; i < 8; i++) {
        put16(mem_image, ADE_OFF + i * 2u, (uint16_t)(0x100 + i));
        mem_image[B2C_OFF + i] = (uint8_t)(i + 1);
    }
    put16(mem_image, POS_BASE + 0x14u, 0x0000);
    put16(mem_image, POS_BASE + 0x16u, 0x0101);
    put16(mem_image, POS_BASE + 0x18u, 0x0202);
    mem_image[SLOT_BASE + 0x18] = 3;
    mem_image[SLOT_BASE + 0x19] = 0;
    mem_image[SLOT_BASE + 0xE2 + 0x18] = 3;
    mem_image[SLOT_BASE + 0xE2 + 0x19] = 5;
    mem_image[SLOT_BASE + 2u * 0xE2 + 0x18] = 3;
    mem_image[SLOT_BASE + 2u * 0xE2 + 0x19] = 7;
    mem_image[SLOT_BASE + 3u * 0xE2 + 0x18] = 1;
    mem_image[SLOT_BASE + 3u * 0xE2 + 0x19] = 9;
    put16(mem_image, STATE_ADDR, state);
    put16(mem_image, COUNT_ADDR, 4);
    memset(&wt, 0, sizeof wt);
    wt.mem = mem_image;
    wt.sums = sums;
    wt.bound = 0;
    memset(&orient, 0, sizeof orient);
    orient.mem = mem_image;
    orient.ade = ADE_OFF;
    orient.b2c = B2C_OFF;
    orient.state = (int)state;
    sis_list_reset(slots, list);
}

static void run_setup(void)
{
    struct sis_setup t;

    memset(&t, 0, sizeof t);
    t.mem = mem_image;
    t.slot_base = SLOT_BASE;
    t.pos_base = POS_BASE;
    t.hi_addr = HI_ADDR;
    t.lo_addr = LO_ADDR;
    t.state_addr = STATE_ADDR;
    t.count_addr = COUNT_ADDR;
    t.pst = &pst;
    t.wt = &wt;
    t.d4 = d4;
    t.d5 = d5;
    t.scroll_ref = 0x200;
    t.sst = &sst;
    t.sight = NULL;
    t.orient = &orient;
    t.slots = slots;
    t.list = list;
    t.ext = &tables;
    sis_setup(&t);
}

static void check_region(const char *label, uint32_t base,
                         const char *want_hex, size_t n)
{
    static uint8_t want[0x48];
    const uint8_t *slot = mem_image + base;

    unpack(want, want_hex, n);
    check(memcmp(slot + 0x74, want, n) == 0, label);
}

int main(void)
{
    base_mem(1);
    run_setup();
    check(get16(mem_image, HI_ADDR) == 0xFFFF, "A accumulators");
    check(get16(mem_image, LO_ADDR) == 0xFFFF, "A accumulators-lo");
    check(memcmp(mem_image + SLOT_BASE + 0x0C,
                 "\x00\x04\x00\x00", 4) == 0, "A s0 position");
    check(memcmp(mem_image + SLOT_BASE + 0xE2 + 0x0C,
                 "\x00\x0C\x00\x00", 4) == 0, "A s1 position");
    check(memcmp(mem_image + SLOT_BASE + (size_t)(2u * 0xE2) + 0x0C,
                 "\x00\x14\x00\x00", 4) == 0, "A s2 position");
    check_region("A s0 basis-triplets", SLOT_BASE,
                 "100010000000f000e000f00000002000"
                 "1000f000e000f0000000100020000000"
                 "00000000000000000000000000000000"
                 "01060084025a00000084025a00000088"
                 "02580000008c025a", 0x48);
    check_region("A s1 triplets", SLOT_BASE + 0xE2,
                 "100010000000f000e000f00000002000"
                 "1000f000e000f0000000100020000000"
                 "00000000000000000000000000000000"
                 "01060084025200000084025200000088"
                 "02500000008c0252", 0x48);
    check_region("A s2 triplets", SLOT_BASE + 2u * 0xE2,
                 "100010000000f000e000f00000002000"
                 "1000f000e000f0000000100020000000"
                 "00000000000000000000000000000000"
                 "01060084024a00000084024a00000088"
                 "02480000008c024a", 0x48);
    check(mem_image[SLOT_BASE + 0x18] == 1, "A s0 live");
    check(mem_image[SLOT_BASE + 0x1C] == 0, "A s0 gate-skip");
    check(get16(mem_image + SLOT_BASE + 0x6A, 0) == 0, "A s0 timer");
    check(mem_image[SLOT_BASE + 0x6C] == 9, "A s0 mode9");
    check(mem_image[SLOT_BASE + 0x6E] == 0xFF, "A s0 mode-ff");
    check(mem_image[SLOT_BASE + 2u * 0xE2 + 0x18] == 1,
          "A s2 keep-path");
    check(mem_image[SLOT_BASE + 3u * 0xE2 + 0x18] == 0,
          "A s3 cleared");
    check(mem_image[SLOT_BASE + 3u * 0xE2 + 0x19] == 9,
          "A s3 untouched");
    check(slots[0].type == 1 && slots[0].index == 0, "A spawn0");
    check(slots[1].type == 1 && slots[1].index == 5, "A spawn1");
    check(slots[2].type == 1 && slots[2].index == 7, "A spawn2");
    /* Identical extents overlap, so each later spawn sorts to the
     * front; slot claims still go 0, 1, 2 in call order. */
    check(list[0] == 2 && list[1] == 1 && list[2] == 0 &&
          list[3] == SIS_OLIST_END, "A spawn order");

    base_mem(3);
    run_setup();
    check(mem_image[SLOT_BASE + 0x58] == 0x17, "B s0 flavor");
    check(mem_image[SLOT_BASE + 0x59] == 0xFF, "B s0 flavor-ff");
    check(mem_image[SLOT_BASE + 0xE2 + 0x58] == 0x18, "B s1 flavor");
    check(mem_image[SLOT_BASE + 2u * 0xE2 + 0x58] == 0x18,
          "B s2 flavor");

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all setup tests pass\n");
    return 0;
}
