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
#include "memmap.h"   /* the cells sis_177f8 reads, now that it is the
                       * only height query */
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

/* SCRATCH FOR THE TWO DEREFERENCES. $177F8 reaches its tile table
 * through the pointer at $40065A and its corner base through the level
 * record at $400474, so a fixture has to supply a target for each -
 * where the old context flattened both into a field. The level record
 * also carries the bound word at +$18. */
#define H_TILES 0x1400u
#define H_LVLREC 0x1800u
/* The row table $266DC..$266FA builds: ($400474) + w($40045C) + $2A,
 * with the subq already folded in. The walk steps four bytes per row
 * before each read, so row r is at H_MROW + 4 + r * 4. */
#define H_MROW (H_LVLREC + 0x2Au)
#define H_TERRAIN 0x600u

/* The map destinations are scattered across four megabytes, so clear
 * them by name rather than memsetting a span that would touch every
 * page in between. */
static void hstage_clear(uint8_t *mem)
{
    memset(mem + SIS_RSHIFT_ADDR, 0, 0x80);
    memset(mem + SIS_RWINDOW_ADDR, 0, 0x40);
    memset(mem + SIS_RBIAS_ADDR, 0, 0x40);
    memset(mem + SIS_CORNERMASK_ADDR, 0, 0x20);
    memset(mem + SIS_REFS_ADDR, 0, 0x100);
    memset(mem + SIS_RLINKS_ADDR, 0, 0x40);
    memset(mem + SIS_PLAYFIELD_ADDR, 0, 0x40);
}

static void base_tables(uint8_t *mem, int16_t *sums,
                        struct sis_sight *t)
{
    memset(mem, 0, 0x2000);
    memset(sums, 0, 128 * sizeof *sums);
    memset(t, 0, sizeof *t);
    /* THE HEIGHT TABLES AT THEIR MAP ADDRESSES. These were staged at
     * $200, $210, $230, $240, $400, $600, $300, $740 and $1000 for the
     * retired sis_height, which took each as a context field; the
     * survivor reads the map, so the VALUES are unchanged and only the
     * destinations move. Two of those destinations were subtly wrong
     * as separate fields: $230 sat $30 past $200 where the ROM's pair
     * is $2C apart, and nothing could notice while the fixture chose
     * both. */
    hstage_clear(mem);
    mem[SIS_RSHIFT_ADDR + 7] = 0x10;
    mem[SIS_RSHIFT_ADDR + 8] = 0x10;
    mem[SIS_RSHIFT_ADDR + 10] = 0x10;
    put16(mem, SIS_RWINDOW_ADDR + 12, 0x20);
    put16(mem, SIS_RWINDOW_ADDR + 14, 0x30);
    mem[SIS_RSHIFT_ADDR + 0x2C + 7] = 3;
    mem[SIS_RSHIFT_ADDR + 0x2C + 8] = 4;
    mem[SIS_RSHIFT_ADDR + 0x2C + 10] = 5;
    put16(mem, SIS_RBIAS_ADDR + 0x24, 0x50);
    /* Tile extract words and long sources. The tile table is reached
     * through the POINTER at $40065A, as $17864 does, and the corner
     * base through the level record at $400474 - two dereferences the
     * old context flattened into `tiles` and `terrain`. */
    put32(mem, SIS_TSEARCH_BOUNDS_ADDR, H_TILES);
    put16(mem, H_TILES + 0x2CE, 0xF07F);
    put16(mem, H_TILES + 0x2C0, 0xF07F);
    put32(mem, SIS_LVLREC_ADDR, H_LVLREC);
    put32(mem, H_LVLREC, H_TERRAIN);
    put16(mem, H_LVLREC + 0x18, 0x0040);
    /* MINUS TWO, which is $17854's `subq.l #0x2,D1` on the shift byte
     * before it is added to the playfield base - and the FOURTH place
     * the retired sis_height had drifted: it formed `wbase + (b0 + w1)`
     * with no subtraction, so this fixture staged the long two bytes
     * further on and the two agreed with each other. */
    put32(mem, SIS_PLAYFIELD_ADDR - 2u, 0x2C0);
    put32(mem, SIS_PLAYFIELD_ADDR + 0x2Eu, 0x12345678);
    put32(mem, SIS_PLAYFIELD_ADDR + 0x3Eu, 0xABCDEF01);
    /* Row-table directory and records. AT THE ROM'S OWN ADDRESSES:
     * these were staged at $700, $600, $620, $630 and $670 - five
     * fixture-chosen spots - while the routine was handed the same
     * five through a context. The addresses are $264AA's immediates
     * and tools/extents.py already carries the real tables there in
     * the cartridge, so a fixture pointing anywhere else is testing
     * its own invention. */
    put32(mem, SIS_SIGHT_ROWDIR, 0x800);
    put32(mem, SIS_SIGHT_ROWDIR + 4, 0x800);
    put32(mem, SIS_SIGHT_ROWDIR + 8, 0x800);
    put16(mem, 0x800, 1);
    put16(mem, 0x802, 0);
    put16(mem, 0x804, 0);
    put16(mem, 0x806, 3);
    put16(mem, 0x808, 0);
    put16(mem, 0x80A, 0x77);
    put16(mem, 0x80C, 0xFFFF);
    put16(mem, 0x810, 0);
    /* Row-type, mask, and slope tables. $600 is BOTH sis_walk's
     * `terrain` and, through the level record above, the corner base
     * sis_177f8 reads - the same bytes either way, which is what the
     * old `terrain = 0x600` was standing in for. */
    mem[H_TERRAIN + 2] = 0x15;
    mem[H_TERRAIN + 3] = 0x15;
    mem[H_TERRAIN + 4] = 0x15;
    mem[SIS_SIGHT_CORNERMASK] = 1;
    put32(mem, H_MROW + 4, 0xA00);
    put32(mem, H_MROW + 8, 0xA10);
    put32(mem, H_MROW + 0xC, 0xA20);
    mem[0xA00] = 0x01;
    mem[0xA10] = 0x01;
    mem[0xA20] = 0x01;
    /* Height helper tables: the corner PAIR at $2417E, two longs that
     * are displacements onto the corner base, and the MASK at $24176.
     * Both were `h417e`/`h4182`/`h4176` fields pointed at $740. */
    put32(mem, SIS_CORNERPAIR_ADDR, 0x760);
    put32(mem, SIS_CORNERPAIR_ADDR + 4, 0x760);
    mem[H_TERRAIN + 0x160] = 7;
    put16(mem, SIS_CORNERMASK_ADDR, 0xF000);
    put16(mem, SIS_CORNERMASK_ADDR + 2, 0xF000);
    /* The row bases, in the array sis_walk takes by pointer AND at
     * $400478 where sis_177f8 reads them. One set of values, two
     * readers, which is what `sums` was hiding. */
    sums[12] = 0x100;
    sums[14] = 0x120;
    put16(mem, SIS_REFS_ADDR + 12 * 2, 0x100);
    put16(mem, SIS_REFS_ADDR + 14 * 2, 0x120);
    /* NO `mem`: sis_sight reaches these through SIS_AT, and this
     * fixture's image IS the SIS_AT base (sis_host_image below).
     *
     * `eabf = 0x608` and `eac4 = 0x610` ARE GONE WITH THE FIELDS.
     * They spaced the three step runs EIGHT apart where the ROM
     * spaces them five - the fixture had copied the port's invented
     * shape. Runs 1 and 2 read zeros at either spacing here, so the
     * vectors are unchanged. */
    t->rowdir = SIS_SIGHT_ROWDIR;
    t->steps = SIS_SIGHT_STEPS;
    t->cornermask = SIS_SIGHT_CORNERMASK;
    t->shape = SIS_SIGHT_SHAPE;
    t->rise = SIS_SIGHT_RISE;
    /* THE ROW TABLE HANGS OFF THE LEVEL RECORD, and this fixture had
     * the cell two ways. `t->lvl = 0` and `t->var45c = 0x8D6` put the
     * table at mem + $900, while line 135 stages ($400474) as
     * H_LVLREC for the bound sis_177f8 reads at +$18 - one ROM cell,
     * two spellings, disagreeing. $266E4 loads ($400474) for the row
     * table too, so there is only one base: H_MROW below. w($40045C)
     * is zero here, which keeps the arithmetic to the part this
     * fixture is actually exercising. */
    put16(mem, SIS_RAM_45C_ADDR, 0);
    /* THE HEIGHT TABLES LEFT WITH sis_height. hed0a, heb3a, hed36,
     * hed62, h417e, h4182, h4176 and s98a were staged here at low
     * scratch for the port this file used to drive; sis_177f8 reads
     * $1ED0A, $1EB3A, $1ED36, $1ED62, $2417E, $24176 and
     * sis_probebias out of the map, so a fixture cannot choose them
     * and does not need to. `tiles`, `terrain`, `chain`, `wbase` and
     * `sums` went the same way with sis_walk, which is retired.
     *
     * `t->scroll = 0` AND `t->opt394 = 0` ARE GONE TOO. sis_sight
     * reads $40097E and $400394 itself, as $26918 and $26776 do, and
     * both cells are zero in this image, so the vectors below are
     * unchanged by the move. */
    /* The bound is the word at lvl + $18, and sis_177f8 reaches it
     * the way $17806 does - through the pointer at $400474. That cell
     * is zero in this image, so the dereference lands at 0 and the
     * bound is still the word at $18. */
    put16(mem, 0x18u, 0x0040);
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
     * Demand-paged, so the untouched middle costs nothing.
     *
     * AND IT SPANS THE PLAYFIELD, because sis_177f8 reads the tile word
     * through $A00000 where the retired sis_height took a `wbase` the
     * fixture chose. Same reason test_respawn's image is this size. */
    uint8_t *mem = calloc(SIS_PLAYFIELD_ADDR + 0x2000u, 1u);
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
    /* `wantC` STOOD HERE and went with fixture C - see the note at its
     * old position below. Its three triples were
     * { $8200, 0, $40 }, { $200, 8, $40 }, { $8200, $10, $40 }, kept in
     * this comment because they are the only record of what the
     * retired height query answered: the $8200/$0200 alternation in the
     * first word is the slope arm, and diff_264aa.rhai's V4 is the same
     * arm asserted against the ROM instead. */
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
    sis_sight((struct sis_rec_head *)slot, 0, NULL, &t);
    /* Emits land past the five cleared triplets, which is also
     * what the model vectors index. */
    check_trips("A normal emit", slot, 0x38, wantA, 3);
    check(slot[0x1C] == 9, "A keeps visibility");
    check(parity_now(mem) == 0, "A parity");

    /* Gate on the fixture-A image: off-frame clears, on-frame
     * binds and scans. */
    base_slot(slot);
    put16(slot, 0x20, (uint16_t)-0x20);
    parity_clear(mem);
    sis_gate((struct sis_rec_head *)slot, 1, &t);
    check(slot[0x1C] == 0, "gate hides off-frame slot");
    base_slot(slot);
    put16(slot, 0x20, 0x50);
    parity_clear(mem);
    sis_gate((struct sis_rec_head *)slot, 1, &t);
    check(slot[0x1C] == 1, "gate shows on-frame slot");
    /* AT THE RUN BASE, not past it. The emits overwrite the words the
     * clear loop zeroed - the ROM keeps its cursor in $40074E and the
     * clear walks a register copy - so every read here moved back by
     * the five triples the old port skipped. See src/phys.c. */
    check(get16(slot, 0x38) == 0x77, "gate runs scan");

    /* Fixture B: mask-path fallback, visibility cleared. */
    put32(mem, SIS_SIGHT_ROWDIR, 0x810);
    put32(mem, SIS_SIGHT_ROWDIR + 4, 0x810);
    put32(mem, SIS_SIGHT_ROWDIR + 8, 0x810);
    sums[0] = 0x1100;
    base_slot(slot);
    parity_clear(mem);
    sis_sight((struct sis_rec_head *)slot, 0, NULL, &t);
    check_trips("B fallback emit", slot, 0x38, wantB, 3);
    check(slot[0x1C] == 0, "B clears visibility");
    check(parity_now(mem) == 0, "B parity");

    /* FIXTURE C IS GONE AND diff_264aa.rhai REPLACED IT, which is the
     * only honest resolution available for it.
     *
     * It asserted three slope-shaped triples and the parity, and it was
     * GREEN BECAUSE OF A BUG: its expectations were derived against the
     * retired second port of $177F8, down to that port's `& 0xFF7F`
     * where $178E8 masks `& 0x7F`. Correcting the height query turned
     * all five of its assertions red, and the three triples cannot be
     * re-derived here - C chose its own sight and height TABLES, at
     * $200 through $748, and on a board those addresses are ROM. A
     * fixture that invents the tables can only ever be checked against
     * whatever port wrote its vectors.
     *
     * SO THE VECTORS MOVED TO THE BOARD. diff_264aa.rhai plants $264AA
     * on a machine that has played 600 frames of attract, so the walk
     * reads the ROM's own terrain, and asserts five vectors including
     * the slope arm C was reaching for - `local_c` raised from $40 to
     * $300, which moves every third word from $31 to $2F1. It also
     * pins two things C could not: that $264F6 clears ONE word per
     * triple and leaves the other two alone, and that the cursor lands
     * in $40074E.
     *
     * A, B, D and E STAY. Their expectations came from an independent
     * model rather than from the port, and all four pass against the
     * corrected height query once the fixture's playfield long moves
     * the two bytes $17854 subtracts. */

    /* Fixture D: kind 1 runs two rows then clears. */
    base_slot(slot);
    parity_clear(mem);
    sis_sight((struct sis_rec_head *)slot, 1, NULL, &t);
    check_trips("D kind-1 emit", slot, 0x38, wantD, 2);
    check(slot[0x1C] == 0, "D clears visibility");
    check(parity_now(mem) == 1, "D parity");

    /* Fixture E: kind 2 through the referenced record. */
    put32(mem, H_MROW + 0x40, 0x950);
    mem[0x950] = 0;
    mem[0x951] = 0;
    mem[0x952] = 0;
    mem[0x953] = 0;
    base_slot(slot);
    slot[0x1C] = 7;
    put_slot32(slot, 0x58, 0x940);
    parity_clear(mem);
    sis_sight((struct sis_rec_head *)slot, 2, NULL, &t);
    check_trips("E referenced emit", slot, 0x2C, wantE, 3);
    check(slot[0x1C] == 7, "E leaves visibility to caller");
    check(parity_now(mem) == 0, "E parity");

    /* Gate early-outs: full house clears, mode 4 keeps. */
    base_slot(slot);
    put16(slot, 0x20, 0x50);
    slot[0x58] = 1;
    slot[0x59] = 0;
    parity_clear(mem);
    sis_gate((struct sis_rec_head *)slot, 1, &t);
    check(slot[0x1C] == 0, "gate clears on full record");
    base_slot(slot);
    put16(slot, 0x20, 0x50);
    slot[0x1A] = 4;
    parity_clear(mem);
    sis_gate((struct sis_rec_head *)slot, 1, &t);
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
    sis_gate((struct sis_rec_head *)slot, 1, &t);
    check(get16(slot, 0x38) == 0x77 && slot[0x1C] == 0,
          "gate -$10 is outside: no scan, and +0x1C cleared");
    base_slot(slot);
    put16(slot, 0x20, (uint16_t)-0x0F);
    put16(slot, 0x38, 0x77);
    parity_clear(mem);
    sis_gate((struct sis_rec_head *)slot, 1, &t);
    check(get16(slot, 0x38) != 0x77, "gate -$F is inside: the scan runs");
    base_slot(slot);
    put16(slot, 0x20, 0xFF);
    put16(slot, 0x38, 0x77);
    parity_clear(mem);
    sis_gate((struct sis_rec_head *)slot, 1, &t);
    check(get16(slot, 0x38) != 0x77, "gate $FF is inside: the scan runs");
    base_slot(slot);
    put16(slot, 0x20, 0x100);
    put16(slot, 0x38, 0x77);
    parity_clear(mem);
    sis_gate((struct sis_rec_head *)slot, 1, &t);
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
    sis_gate((struct sis_rec_head *)slot, 0, &t);
    check(slot[0x1C] == 1, "gate non-player skips the kind-0 guard");

    /* THE TWO DIRECT HEIGHT CASES STOOD HERE and are deleted with the
     * routine they drove. They staged eleven tables into a private
     * $2000 buffer and asserted sis_height's pair path and its
     * chain/ed62 path - and both expectations were derived from that
     * port, which is why neither caught the three places it had
     * drifted from $177F8.
     *
     * THE SURVIVOR IS BETTER COVERED THAN A FIXTURE COULD MAKE IT:
     * sis_177f8 has diff_177f8.rhai against the board and an ab_sub row
     * in routines.rhai with 60 live calls, where this asserted two
     * hand-staged answers. Re-staging them here would mean putting
     * eleven MAP addresses and the $A00000 playfield into the image to
     * reproduce two numbers the board already checks - and deriving
     * those numbers from the port again. */

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem);
        return 1;
    }
    printf("all sight tests pass\n");
    free(mem);
    return 0;
}
