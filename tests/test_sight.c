/* Host parity tests for sis_sight, sis_gate, and sis_height.
 * Fixtures A through E come from the independent Python model
 * in /tmp/sight_model.py: row-table normal emit, mask-path
 * fallback, slope-shaped emit, the kind-1 count-3 variant, and
 * the kind-2 referenced record. Direct height tests pin the
 * pair and chain/ed62 paths the fixtures never reach. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "membus.h"   /* sis_host_image, the base SIS_AT adds on a host */
#include "phys.h"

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

/* THE PARITY IS A RAM CELL AND THE TEST NOW READS IT THERE. These five
 * cases used to assert on `struct sis_sstate`'s copy, which is gone -
 * sis_sight keeps a local and writes $400988 through. Reading the cell
 * is the better check anyway: it is what a board holds and what the
 * effects oracle compares, where the port-side copy was neither.
 *
 * CLEARED BEFORE EACH CALL, which is what the `memset(&st, ...)` it
 * replaces was for: the cell is written only on rows that reach the
 * parity path, so without the clear a fixture that never reaches it
 * would read the previous case's answer. */
#define SGT_PARITY 0x400988u

static void parity_clear(uint8_t *mem)
{
    put32(mem, SGT_PARITY, 0);
}

static int parity_now(const uint8_t *mem)
{
    return (int)((uint32_t)((uint32_t)mem[SGT_PARITY] << 24) |
                 (uint32_t)((uint32_t)mem[SGT_PARITY + 1] << 16) |
                 (uint32_t)((uint32_t)mem[SGT_PARITY + 2] << 8) |
                 (uint32_t)mem[SGT_PARITY + 3]);
}

static void put_slot32(uint8_t *slot, uint32_t off, uint32_t v)
{
    slot[off] = (uint8_t)(v >> 24);
    slot[off + 1] = (uint8_t)(v >> 16);
    slot[off + 2] = (uint8_t)(v >> 8);
    slot[off + 3] = (uint8_t)v;
}

static void base_tables(uint8_t *mem, int16_t *sums,
                        struct sis_sight *t)
{
    memset(mem, 0, 0x2000);
    memset(sums, 0, 128 * sizeof *sums);
    memset(t, 0, sizeof *t);
    /* Shared extract tables. */
    mem[0x200 + 7] = 0x10;
    mem[0x200 + 8] = 0x10;
    mem[0x200 + 10] = 0x10;
    put16(mem, 0x210 + 12, 0x20);
    put16(mem, 0x210 + 14, 0x30);
    mem[0x230 + 7] = 3;
    mem[0x230 + 8] = 4;
    mem[0x230 + 10] = 5;
    put16(mem, 0x240 + 0x24, 0x50);
    /* Tile extract words and long sources. */
    put16(mem, 0x400 + 0x2CE, 0xF07F);
    put16(mem, 0x400 + 0x2C0, 0xF07F);
    put32(mem, 0x1000, 0x2C0);
    put32(mem, 0x1030, 0x12345678);
    put32(mem, 0x1040, 0xABCDEF01);
    /* Row-table directory and records. */
    put32(mem, 0x700, 0x800);
    put32(mem, 0x704, 0x800);
    put32(mem, 0x708, 0x800);
    put16(mem, 0x800, 1);
    put16(mem, 0x802, 0);
    put16(mem, 0x804, 0);
    put16(mem, 0x806, 3);
    put16(mem, 0x808, 0);
    put16(mem, 0x80A, 0x77);
    put16(mem, 0x80C, 0xFFFF);
    put16(mem, 0x810, 0);
    /* Row-type, mask, and slope tables. */
    mem[0x600 + 2] = 0x15;
    mem[0x600 + 3] = 0x15;
    mem[0x600 + 4] = 0x15;
    mem[0x620 + 0] = 1;
    put32(mem, 0x904, 0xA00);
    put32(mem, 0x908, 0xA10);
    put32(mem, 0x90C, 0xA20);
    mem[0xA00] = 0x01;
    mem[0xA10] = 0x01;
    mem[0xA20] = 0x01;
    /* Height helper tables. */
    put32(mem, 0x740, 0x760);
    put32(mem, 0x744, 0x760);
    mem[0x760] = 7;
    put16(mem, 0x748, 0xF000);
    put16(mem, 0x74A, 0xF000);
    sums[12] = 0x100;
    sums[14] = 0x120;
    t->mem = mem;
    t->ea2a = 0x700;
    t->eaca = 0x620;
    t->ead2 = 0x630;
    t->eaf4 = 0x670;
    t->eaba = 0x600;
    t->eabf = 0x608;
    t->eac4 = 0x610;
    t->lvl = 0;
    t->var45c = 0x8D6;
    t->hed0a = 0x200;
    t->heb3a = 0x210;
    t->hed36 = 0x230;
    t->hed62 = 0x240;
    t->tiles = 0x400;
    t->terrain = 0x600;
    t->chain = 0x300;
    t->wbase = 0x1000;
    t->sums = sums;
    t->scroll = 0;
    t->lvlscroll = 0;
    t->opt394 = 0;
    /* The bound is the word at lvl + $18 now, not a field. `lvl`
     * is 0 in this fixture, so $40 goes at $18 - which is where
     * the board's own harvest accidentally read it from. */
    put16(mem, t->lvl + 0x18u, 0x0040);
    t->s98a = 0;
    t->h417e = 0x740;
    t->h4182 = 0x744;
    t->h4176 = 0x748;
}

static void base_slot(uint8_t *slot)
{
    memset(slot, 0, 0x100);
    put_slot32(slot, 0x0C, 0);
    put_slot32(slot, 0x10, 0);
    put_slot32(slot, 0x14, 0);
    put_slot32(slot, 0x1E, 5);
    slot[0x1A] = 1;
    slot[0x1C] = 9;
}

static void check_trips(const char *label, const uint8_t *slot,
                        uint32_t base, const uint16_t want[][3], int n)
{
    int i;

    for (i = 0; i < n; ++i) {
        if (get16(slot, base + (uint32_t)(i * 6)) != want[i][0] ||
            get16(slot, base + (uint32_t)(i * 6 + 2)) != want[i][1] ||
            get16(slot, base + (uint32_t)(i * 6 + 4)) != want[i][2]) {
            printf("FAIL %s row %d: got %04x %04x %04x want %04x %04x %04x\n",
                   label, i, get16(slot, base + (uint32_t)(i * 6)),
                   get16(slot, base + (uint32_t)(i * 6 + 2)),
                   get16(slot, base + (uint32_t)(i * 6 + 4)),
                   want[i][0], want[i][1], want[i][2]);
            failures++;
        }
    }
    if (failures == 0) {
        printf("ok %s\n", label);
    }
}

int main(void)
{
    /* Heap image: an out-of-range offset meets an ASan redzone
     * and aborts instead of landing in .bss padding.
     *
     * SIZED TO THE REAL CELLS NOW. sis_sight writes its emit cursor to
     * $40074E and its parity to $400988, the two $264AA keeps in RAM,
     * so a 0x2000 image met SIS_AT with a null base and took a SEGV.
     * Demand-paged, so the untouched middle costs nothing. */
    uint8_t *mem = calloc(0x400990u + 0x10u, 1u);
    static int16_t sums[128];
    static uint8_t slot[0x100];
    struct sis_sight t;

    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    /* The base SIS_AT adds for the two cells sis_sight reaches. */
    sis_host_image = mem;
    static const uint16_t wantA[][3] = {
        { 0x0077, 0x0000, 0x0000 },
        { 0x0077, 0x0008, 0x0000 },
        { 0x0077, 0x0010, 0x0000 }
    };
    static const uint16_t wantB[][3] = {
        { 0x6CE0, 0x0000, 0xFFF6 },
        { 0x6CE0, 0x0008, 0xFFF6 },
        { 0x6CE0, 0x0010, 0xFFF6 }
    };
    static const uint16_t wantC[][3] = {
        { 0x8200, 0x0000, 0x0040 },
        { 0x0200, 0x0008, 0x0040 },
        { 0x8200, 0x0010, 0x0040 }
    };
    static const uint16_t wantD[][3] = {
        { 0x6CE0, 0x0000, 0xFFE4 },
        { 0x6CE0, 0x0008, 0xFFE4 },
        { 0, 0, 0 }
    };
    static const uint16_t wantE[][3] = {
        { 0x6CE0, 0x0000, 0xFFD1 },
        { 0x6CE0, 0x0008, 0xFFD1 },
        { 0x6CE0, 0x0010, 0xFFD1 }
    };

    /* Fixture A: row-table normal emit, visibility kept. */
    base_tables(mem, sums, &t);
    base_slot(slot);
    parity_clear(mem);
    sis_sight(slot, 0, NULL, &t);
    /* Emits land past the five cleared triplets, which is also
     * what the model vectors index. */
    check_trips("A normal emit", slot, 0x38 + 5 * 6, wantA, 3);
    check(slot[0x1C] == 9, "A keeps visibility");
    check(parity_now(mem) == 0, "A parity");

    /* Gate on the fixture-A image: off-frame clears, on-frame
     * binds and scans. */
    base_slot(slot);
    put16(slot, 0x20, (uint16_t)-0x20);
    parity_clear(mem);
    sis_gate(slot, 1, &t);
    check(slot[0x1C] == 0, "gate hides off-frame slot");
    base_slot(slot);
    put16(slot, 0x20, 0x50);
    parity_clear(mem);
    sis_gate(slot, 1, &t);
    check(slot[0x1C] == 1, "gate shows on-frame slot");
    check(get16(slot, 0x38 + 5 * 6) == 0x77, "gate runs scan");

    /* Fixture B: mask-path fallback, visibility cleared. */
    put32(mem, 0x700, 0x810);
    put32(mem, 0x704, 0x810);
    put32(mem, 0x708, 0x810);
    sums[0] = 0x1100;
    base_slot(slot);
    parity_clear(mem);
    sis_sight(slot, 0, NULL, &t);
    check_trips("B fallback emit", slot, 0x38 + 5 * 6, wantB, 3);
    check(slot[0x1C] == 0, "B clears visibility");
    check(parity_now(mem) == 0, "B parity");

    /* Fixture C: slope-shaped emit, visibility kept. */
    sums[0] = 0x0FF1;
    sums[1] = 0x0FD5;
    put16(mem, 0x670, 0x200);
    put16(mem, 0x6B0, 0x30);
    base_slot(slot);
    parity_clear(mem);
    sis_sight(slot, 0, NULL, &t);
    check_trips("C slope emit", slot, 0x38 + 5 * 6, wantC, 3);
    check(slot[0x1C] == 9, "C keeps visibility");
    check(parity_now(mem) == 1, "C parity");

    /* Fixture D: kind 1 runs two rows then clears. */
    base_slot(slot);
    parity_clear(mem);
    sis_sight(slot, 1, NULL, &t);
    check_trips("D kind-1 emit", slot, 0x38 + 5 * 6, wantD, 2);
    check(slot[0x1C] == 0, "D clears visibility");
    check(parity_now(mem) == 1, "D parity");

    /* Fixture E: kind 2 through the referenced record. */
    put32(mem, 0x940, 0x950);
    mem[0x950] = 0;
    mem[0x951] = 0;
    mem[0x952] = 0;
    mem[0x953] = 0;
    base_slot(slot);
    slot[0x1C] = 7;
    put_slot32(slot, 0x58, 0x940);
    parity_clear(mem);
    sis_sight(slot, 2, NULL, &t);
    check_trips("E referenced emit", slot, 0x2C + 5 * 6, wantE, 3);
    check(slot[0x1C] == 7, "E leaves visibility to caller");
    check(parity_now(mem) == 0, "E parity");

    /* Gate early-outs: full house clears, mode 4 keeps. */
    base_slot(slot);
    put16(slot, 0x20, 0x50);
    slot[0x58] = 1;
    slot[0x59] = 0;
    parity_clear(mem);
    sis_gate(slot, 1, &t);
    check(slot[0x1C] == 0, "gate clears on full record");
    base_slot(slot);
    put16(slot, 0x20, 0x50);
    slot[0x1A] = 4;
    parity_clear(mem);
    sis_gate(slot, 1, &t);
    check(slot[0x1C] == 1, "gate keeps mode-4 visibility");
    check(get16(slot, 0x38) == 0, "gate skips scan on mode 4");

    /* THE FOUR WINDOW EDGES, moved here when sis_1281c - a second port
     * of $1281C that recorded the builder call instead of making it -
     * was retired. Both ends are off by one from the obvious reading,
     * so a port with >= or <= anywhere still looks right in the
     * middle: -$10 is OUT and -$F is IN, $FF is IN and $100 is OUT.
     *
     * THE WITNESS IS WHETHER THE BUILDER RAN, not what +$1C ends up
     * holding, and the difference is why the assertions could not be
     * transplanted as they stood. sis_sight ZEROES its cursor words on
     * entry, so a sentinel at slot+$38 says plainly whether sis_gate
     * called through. +$1C cannot: the gate sets it to 1 inside the
     * window and the scan may then clear it again on a slot whose rows
     * are all blocked, which is exactly what -$F does here. The retired
     * port's test read +$1C because its builder never ran at all. */
    base_slot(slot);
    put16(slot, 0x20, (uint16_t)-0x10);
    put16(slot, 0x38, 0x77);
    parity_clear(mem);
    sis_gate(slot, 1, &t);
    check(get16(slot, 0x38) == 0x77 && slot[0x1C] == 0,
          "gate -$10 is outside: no scan, and +0x1C cleared");
    base_slot(slot);
    put16(slot, 0x20, (uint16_t)-0x0F);
    put16(slot, 0x38, 0x77);
    parity_clear(mem);
    sis_gate(slot, 1, &t);
    check(get16(slot, 0x38) != 0x77, "gate -$F is inside: the scan runs");
    base_slot(slot);
    put16(slot, 0x20, 0xFF);
    put16(slot, 0x38, 0x77);
    parity_clear(mem);
    sis_gate(slot, 1, &t);
    check(get16(slot, 0x38) != 0x77, "gate $FF is inside: the scan runs");
    base_slot(slot);
    put16(slot, 0x20, 0x100);
    put16(slot, 0x38, 0x77);
    parity_clear(mem);
    sis_gate(slot, 1, &t);
    check(get16(slot, 0x38) == 0x77 && slot[0x1C] == 0,
          "gate $100 is outside: no scan, and +0x1C cleared");

    /* THE FLAG IS INVERTED, which is what `primary` buys: a player
     * slot takes kind 0 and everything else kind 1. Only kind 0 runs
     * $264AA's extra guard, so the full-record fixture above - which
     * clears at primary 1 - must KEEP its visibility at primary 0. A
     * port that read the flag as "is a player" passes every test that
     * does not stage both. */
    base_slot(slot);
    put16(slot, 0x20, 0x50);
    slot[0x58] = 1;
    slot[0x59] = 0;
    parity_clear(mem);
    sis_gate(slot, 0, &t);
    check(slot[0x1C] == 1, "gate non-player skips the kind-0 guard");

    /* Direct height: pair path, then chain/ed62 path. */
    {
        static uint8_t hm[0x2000];
        static int16_t hsums[64];
        struct sis_sight h;
        int16_t got;

        memset(hm, 0, sizeof hm);
        memset(hsums, 0, sizeof hsums);
        memset(&h, 0, sizeof h);
        h.mem = hm;
        h.hed0a = 0x100;
        h.heb3a = 0x110;
        h.hed36 = 0x120;
        h.hed62 = 0x130;
        h.tiles = 0x400;
        h.terrain = 0x600;
        h.chain = 0x300;
        h.wbase = 0x1000;
        h.sums = hsums;
        /* h.lvl is 0 from the memset, so the bound word lands at
         * $18. See the note in the shared fixture above. */
        put16(hm, h.lvl + 0x18u, 0x0040);
        h.s98a = 0;
        h.h417e = 0x740;
        h.h4182 = 0x744;
        h.h4176 = 0x748;
        hm[0x100 + 2] = 0;
        put16(hm, 0x110, 0);
        hm[0x120 + 2] = 0;
        put32(hm, 0x1000, 0x0100);
        put16(hm, 0x400 + 0x100, 0x0001);
        put32(hm, 0x740, 0x760);
        put32(hm, 0x744, 0x760);
        hm[0x760] = 7;
        hm[0xD61] = 0x40;
        hsums[0] = 0x100;
        got = sis_height(&h, 0, 0, 0, 0);
        check(got == 0xC0, "height pair path");
        put16(hm, 0x400 + 0x100, 0x0800);
        put16(hm, 0x300, 0x1000);
        put16(hm, 0x130, 0x10);
        hsums[0] = (int16_t)0xF080;
        got = sis_height(&h, 0, 0, 0, 0);
        check(got == 0x30, "height chain ed62 path");
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem);
        return 1;
    }
    printf("all sight tests pass\n");
    free(mem);
    return 0;
}
