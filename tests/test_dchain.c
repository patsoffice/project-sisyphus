/* Host tests for src/dchain.c: the $1BB08 X/Y publish leaf
 * and the $1BBAA slot-loop guard. Fixture layout matches
 * tests/models/dchain_model.py; every expected value below
 * is a model vector from that file.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dchain.h"
#include "membus.h"   /* sis_host_image, the base SIS_AT adds on a host */
#include "memmap.h"   /* the real cells sis_pubreq reaches */
#include "records.h"  /* SIS_T789_STRIDE, off the record itself */

#define SLOT 0x0100u
/* THE REAL CELLS, not fixture ones: sis_199d6 and sis_1778e both reach
 * the display pair absolutely now, so a staged alias would be written
 * by neither. */
#define G690 (SIS_DISPBLOCK_ADDR + 0x26u)
#define G692 (SIS_DISPBLOCK_ADDR + 0x28u)
/* THE WHOLE GROUP GOES WITH THEM, and the names were right all along:
 * these were a relative layout at 0x01F0 with G690 at DISP+$10, which
 * is exactly DISPBLOCK+$16 with G690 at +$26. Each name already stated
 * its real address, so each is now spelled as one. Mixing the two -
 * the pair absolute and the rest relative - is what broke B1's fx/fy
 * and tx/ty: the writes went through DISP into the fixture region and
 * the checks read the real cells. */
#define G696 0x400696u
#define G698 0x400698u
#define G69E 0x40069Eu
#define G6A0 0x4006A0u
#define G6A2 0x4006A2u
/* The publish family's base: $40066A + $16, which records.h records as
 * the second base in play for this block. */
#define DISP (SIS_DISPBLOCK_ADDR + 0x16u)
/* The real cell, for the same reason REQ970 and PDISP below are: the
 * publish math reads it through SIS_AT now. dbase() stages it, so
 * leaving it at 0x082A staged a byte the routine no longer looks at
 * and the packed order pair came out of a zero instead. */
#define H97E SIS_H97E_ADDR
/* THE REAL CELLS, because sis_1bbaa lost both its context and its
 * `mem` and reaches all seven through SIS_AT. These names are shared
 * with the other fixtures in this file, which wire them into contexts
 * that are still passed - repointing them keeps the staging and the
 * wiring consistent rather than splitting them. */
#define THRESH 0x24A94u            /* $1BBD0, a byte per state */
#define CLASSES 0x24AAEu           /* $1BBB6, a long per state */
#define LIST 0x0320u
#define LIST2 0x0330u
#define SBASE SIS_SLOTS_ADDR       /* $1BBEC, stride $E2 */
#define STATE SIS_LEVEL_ADDR       /* $1BBAE, and again at $1BBCA */
#define FLAG 0x40076Cu             /* $1BBC0 tst, $1BC32 clear */
#define COUNT SIS_NSLOTS_ADDR      /* $1BC60 and $1BC78 bounds */
#define CMP 0x400444u              /* $1BBDA compare byte */

/* SIZED TO THE REAL CELLS, as test_script.c already is. sis_pubreq
 * lost its context and reaches the publish-request pair through
 * SIS_AT, so an image that stopped at 0x2000 met a redzone the moment
 * this file's publish path ran. The highest cell it touches is the
 * request pair; everything else sis_pubreq reads - the pen tables,
 * the award map, the queue - sits below it. */
/* The top is the TYPE $0F array's now. sis_cells holds four record
 * arrays end to end and this file reaches the last two: the nine $28
 * records from +$DF4 end at +$F5C, which is where the ten $38 records
 * begin, and those end at +$11AC - the whole region, so the image spans
 * all of it. */
#define MEMSZ (SIS_CELLS_ADDR + 0x11ACu)

/* Heap image: an out-of-range offset meets an ASan redzone and
 * aborts instead of landing in .bss padding. calloc keeps the
 * old zeroed-array start state. */
static uint8_t *mem;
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

/* `PUB` STOOD HERE, a struct sis_1bb08 of G690, G692 and DISP.
 * sis_1bb08 names all three itself now. */

#define SEA2A 0x0700u
#define SEACA 0x0620u
#define SEAD2 0x0630u
#define SEAF4 0x0670u
#define SEABA 0x0600u
#define SEABF 0x0608u
#define SEAC4 0x0610u
#define SHED0A 0x0200u
#define SHEB3A 0x0210u
#define SHED36 0x0230u
#define SHED62 0x0240u
#define STILES 0x0400u
#define STERR 0x0600u
#define SCHAIN 0x0300u
#define SWBASE 0x1000u
#define SH417E 0x0740u
#define SH4182 0x0744u
#define SH4176 0x0748u
#define EPAIRS 0x0D00u
#define EBOX 0x0D20u
#define ESND 0x0D40u
/* THE REAL BASE: the type $0F walks reach their ten records
 * absolutely, at sis_cells+$F5C, so a fixture address would be staged
 * for nothing. MEMSZ already spans past it. */
#define EREC (SIS_CELLS_ADDR + 0xF5Cu)
#define EDIS 0x0E80u
#define ELATCH 0x0E82u
#define ESPX 0x0E90u
#define EM16 0x0EA0u
#define EQ 0x0EC0u
#define EQEND 0x0EC0u
#define EPC 0x0A30u
#define ESREC 0x0940u

static int16_t esums[128];

static void sbase(void)
{
    memset(mem, 0, MEMSZ);
    memset(esums, 0, sizeof(esums));
    mem[0x200 + 7] = 0x10;
    mem[0x200 + 8] = 0x10;
    mem[0x200 + 10] = 0x10;
    put16(0x210 + 12, 0x20);
    put16(0x210 + 14, 0x30);
    mem[0x230 + 7] = 3;
    mem[0x230 + 8] = 4;
    mem[0x230 + 10] = 5;
    put16(0x240 + 0x24, 0x50);
    put16(0x400 + 0x2CE, 0xF07F);
    put16(0x400 + 0x2C0, 0xF07F);
    put32(0x1000, 0x2C0);
    put32(0x1030, 0x12345678);
    put32(0x1040, 0xABCDEF01);
    put32(0x700, 0x800);
    put32(0x704, 0x800);
    put32(0x708, 0x800);
    put16(0x800, 1);
    put16(0x802, 0);
    put16(0x804, 0);
    put16(0x806, 3);
    put16(0x808, 0);
    put16(0x80A, 0x77);
    put16(0x80C, 0xFFFF);
    put16(0x810, 0);
    mem[0x600 + 2] = 0x15;
    mem[0x600 + 3] = 0x15;
    mem[0x600 + 4] = 0x15;
    mem[0x620] = 1;
    put32(0x904, 0xA00);
    put32(0x908, 0xA10);
    put32(0x90C, 0xA20);
    mem[0xA00] = 0x01;
    mem[0xA10] = 0x01;
    mem[0xA20] = 0x01;
    put32(0x740, 0x760);
    put32(0x744, 0x760);
    mem[0x760] = 7;
    put16(0x748, 0xF000);
    put16(0x74A, 0xF000);
    esums[12] = 0x100;
    esums[14] = 0x120;
}

/* The contexts take sight by POINTER now, so this file keeps one
 * filled instance for them to share - the same shape board_rsp.c
 * took when BOARD_SIGHT stopped being a macro. */
static struct sis_sight dc_sight;

static void fill_sight(struct sis_sight *s)
{
    memset(s, 0, sizeof(*s));
    /* No `mem`: sis_sight reaches these through SIS_AT. SEABF and
     * SEAC4 went with the fields - they spaced the step runs eight
     * apart where the ROM spaces them five, and both read zero. */
    s->rowdir = SEA2A;
    s->steps = SEABA;
    s->cornermask = SEACA;
    s->shape = SEAD2;
    s->rise = SEAF4;
    /* The row table's two halves are cells now, as $266DC and $266E4
     * read them: `s->lvl = 0` and `s->var45c = 0x08D6` put it at
     * mem + $900, and ($400474) + w($40045C) comes to the same here. */
    put16(SIS_RAM_45C_ADDR, 0x08D6u);
    /* The height tables went with sis_height; sis_177f8 reads them out
     * of the map. `tiles`, `terrain`, `chain`, `wbase` and `sums` went
     * with sis_walk, and `scroll` and `opt394` are $40097E and $400394,
     * both zero in this image. See tests/test_sight.c. */
    /* The bound is the word at lvl + $18, reached through $400474 -
     * zero in this image, so $40 still goes at $18. */
    put16(0x18u, 0x0040);
}

static struct sis_150d0 make_150d0(void)
{
    struct sis_150d0 t;
    unsigned int i;

    for (i = 0; i < (unsigned int)sizeof(t); i++)
        ((uint8_t *)&t)[i] = 0;
    /* No publish cells: dchain_pkpack reaches all three absolutely,
     * and G690/G692/H97E above are already the real addresses. */
    fill_sight(&dc_sight);
    t.sight = &dc_sight;
    return t;
}

static struct sis_19e42 make_19e42(void)
{
    struct sis_19e42 t;
    unsigned int i;

    for (i = 0; i < (unsigned int)sizeof(t); i++)
        ((uint8_t *)&t)[i] = 0;
    /* No publish cells: dchain_pkpack reaches all three absolutely,
     * and G690/G692/H97E above are already the real addresses. */
    fill_sight(&dc_sight);
    t.sight = &dc_sight;
    return t;
}

static void ebase(void)
{
    put16(H97E, 0x0040u);
    mem[ESREC] = 0xAA;
    put32(ESREC, EPC);
    mem[EPC] = 0;
    mem[EPC + 1u] = 0;
    mem[EPC + 2u] = 0;
    mem[EPC + 3u] = 0;
}

/* THE REAL CELLS, as the publish request below already is. These were
 * eight scattered fixture addresses from $0E00 to $0E62, chosen when
 * the context carried them; the two strides are the machine's now - a
 * counter every TWO addresses and a cursor every FOUR - so a fixture
 * that staged them any other way would have been staging a layout the
 * board does not have. */
#define C456 SIS_DRIVE_COUNTS_ADDR
#define P44A SIS_DRIVE_CURSORS_ADDR
#define C458 (SIS_DRIVE_COUNTS_ADDR + 2u)
#define P44E (SIS_DRIVE_CURSORS_ADDR + 4u)
#define C45A (SIS_DRIVE_COUNTS_ADDR + 4u)
#define P452 (SIS_DRIVE_CURSORS_ADDR + 8u)
#define F75E SIS_RAM_75E_ADDR
#define W45C SIS_RAM_45C_ADDR
/* THE REAL CELLS. sis_pubreq takes only a slot now, so the publish
 * request lands at the map's addresses rather than wherever this
 * fixture chose to point a context. */
#define REQ970 SIS_PUBREQ_CELLS_ADDR
#define REQ974 (SIS_PUBREQ_CELLS_ADDR + 4u)
#define PDISP (SIS_DISPBLOCK_ADDR + 0x16u)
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
    /* NOTHING TO STAGE BUT THE SCRIPT CLOSURE. The base used to live
     * here so sis_13068 could take the record first the way every other
     * walker does; it takes the record first and has no base at all
     * now. The zero fill above is the whole of the setup. */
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
/* THE REAL PUBLISH BASE, which was $07F0 - the same base DISP above
 * already names. sis_pubsplit's seven cells are instruction literals,
 * so staging the readers anywhere else splits the publish from them.
 * The +$10, +$16 and +$1E displacements below are unchanged. */
#define CDISP DISP
#define G462 0x0820u
#define G466 0x0824u
#define G472 0x0828u
#define STW 0x082Cu
/* H97E lives with the E fixtures above: the scroll
 * reference is shared by the C and E tests. */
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
/* F scratch: the ground proximity cells and the
 * zero-fill walk tables (smax 0, so the rebuild
 * leaves the OUT block zeroed and the query returns
 * 0). The publish block is the real one; see CDISP.
 * FDISP was $0B00. */
#define FDISP DISP
#define FG462 0x0B30u
#define FG466 0x0B34u
#define FG472 0x0B38u
#define FSTW 0x0B3Au
#define FPIB 0x0B3Cu
#define FPI 0x0B40u
#define FOUT 0x0B60u
#define FSTP0 0x0B80u
#define FSTP1 0x0B98u
#define FC36 0x0BB0u
#define FC38 0x0BB4u
#define FC42 0x0BB8u
#define FC2C 0x0BBCu
#define FG6A4 0x0BC0u
#define FG6A6 0x0BC4u
/* W fixtures: the 18FFA seed records plus the collide,
 * step, hitbox, queue, and spawn tables. The grid and
 * step words copy ROM $24496/$244B6/$244D6, same as the
 * tests/models/dchain_model.py vectors. */
/* THE REAL ADDRESSES NOW, which the comment above already named: the
 * grid and step words were COPIES of ROM $24496/$244B6/$244D6 staged
 * at $1370/$1390/$13B0, and sis_bitmap and sis_stepvel load the
 * originals themselves - $1949C, $19984 and $1999C, all immediates. So
 * the copies tested only that each routine reads whatever table it was
 * handed. The records move with them: $193E8 loads $401890, which
 * falls inside sis_cells, so the base is cells-relative and the stride
 * comes off struct sis_t789_rec. MEMSZ already spans all of it. */
#define NREC18 (SIS_CELLS_ADDR + 0xDF4u)
#define NSTR18 SIS_T789_STRIDE
#define NT018 SIS_SOLIDMAP_ADDR
#define NT118 SIS_STEPX_ADDR
#define NT218 SIS_STEPY_ADDR
/* The real seed: $13AA2 reads $4003A6 as an absolute inside the rand
 * routine, so no context carries it and a copy here is read by
 * nothing. sis_rng names it. */
#define NRAND18 SIS_RNG_ADDR
#define NSCR18 0x13D2u
#define NM1418 0x13E0u
#define NHREC18 0x1408u
#define NBP18 0x1428u
#define NQ18 0x1430u
#define NQEND18 0x1440u
#define NBTAB18 0x1448u
#define NBOX18 0x1470u
#define NSPAWN18 0x1480u
#define NSEND18 0x1500u

static uint32_t get32(uint32_t off)
{
    return ((uint32_t)mem[off] << 24) | ((uint32_t)mem[off + 1u] << 16) |
           ((uint32_t)mem[off + 2u] << 8) | mem[off + 3u];
}

static struct sis_17934 make_gprox(void)
{
    struct sis_17934 t;
    struct sis_respawn *r = &t.rsp;

    memset(&t, 0, sizeof(t));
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

/* Wire the 19baa publish block and ground query
 * tables at the F scratch cells, mirroring make_gprox:
 * the publish words alias the display block, the tile
 * and fraction cells alias its quantize block, and the
 * cache cells point into the zeroed OUT block. */
/* sis_19baa takes ground by POINTER now, and sis_board_respawn is
 * const and board-wired, so this file keeps its own for the fixtures
 * to fill - the same shape dc_sight above took. */
static struct sis_respawn dc_ground;

static void make_ground(struct sis_respawn *r)
{
    r->g690 = FDISP + 0x10u;
    r->g692 = FDISP + 0x12u;
    r->g696 = FDISP + 0x16u;
    r->g698 = FDISP + 0x18u;
    r->g462 = FG462;
    r->g466 = FG466;
    r->g472 = FG472;
    r->state = FSTW;
    r->pib = FPIB;
    r->outb = FOUT;
    r->stp0 = FSTP0;
    r->stp1 = FSTP1;
    r->g6a2 = FDISP + 0x22u;
    r->g6a4 = FG6A4;
    r->g6a6 = FG6A6;
    r->c38 = FC38;
    r->c42 = FC42;
    r->c36 = FC36;
    r->c2c = FC2C;
    r->m69e = FDISP + 0x1Eu;
}

static void fbase(void)
{
    put16(FSTW, 4);
    put32(FPIB, FPI);
    put16(FPI + 0x18u, 0);
    put32(FC36, FOUT);
    put32(FC38, FOUT);
    put32(FC42, FOUT);
    put32(FC2C, FOUT);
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

static void base18ffa(struct sis_18ffa *t)
{
    static const uint16_t grid[16] = {0xFFFFu, 0xC739u, 0xC399u, 0xC389u,
                                      0xC08Fu, 0xC00Fu, 0xC70Fu, 0xC301u,
                                      0xC171u, 0xC031u, 0xC7F1u, 0xC3F1u,
                                      0xC011u, 0xC001u, 0xFFFFu, 0xFFFFu};
    static const uint16_t st1[16] = {0x0400u, 0x03B3u, 0x02CDu, 0x0188u,
                                     0x0000u, 0xFE78u, 0xFD33u, 0xFC4Du,
                                     0xFC00u, 0xFC4Du, 0xFD33u, 0xFE78u,
                                     0x0000u, 0x0188u, 0x02CDu, 0x03B3u};
    static const uint16_t st2[16] = {0x0000u, 0x0188u, 0x02CDu, 0x03B3u,
                                     0x0400u, 0x03B3u, 0x02CDu, 0x0188u,
                                     0x0000u, 0xFE78u, 0xFD33u, 0xFC4Du,
                                     0xFC00u, 0xFC4Du, 0xFD33u, 0xFE78u};
    unsigned int i;
    uint8_t k;

    memset(mem, 0, MEMSZ);
    for (i = 0; i < 16; i++) {
        put16(NT018 + i * 2u, grid[i]);
        put16(NT118 + i * 2u, st1[i]);
        put16(NT218 + i * 2u, st2[i]);
    }
    for (k = 0; k < 9; k++) {
        uint32_t r = NREC18 + (uint32_t)k * NSTR18;

        mem[r + 0x19u] = 7;
        put32(NM1418 + (uint32_t)k * 4u, NHREC18);
        put32(NBTAB18 + (uint32_t)k * 4u, NBOX18);
    }
    put16(NHREC18 + 0x0Cu, 0x0010u);
    put16(NHREC18 + 0x10u, 0x0020u);
    put16(NHREC18 + 0x14u, 0x0030u);
    put32(NHREC18 + 0x1Cu, NBP18);
    mem[NBP18 + 4u] = 2;
    mem[NBP18 + 5u] = 3;
    mem[NBP18 + 6u] = 4;
    mem[NBP18 + 7u] = 5;
    put16(NBOX18, 0xFC18u);
    put16(NBOX18 + 2u, 0xFC18u);
    put16(NBOX18 + 4u, 0xFC18u);
    put16(NBOX18 + 6u, 0x03E8u);
    put16(NBOX18 + 8u, 0x03E8u);
    put16(NBOX18 + 10u, 0x03E8u);
    for (i = 0; i < 0x10u; i++)
        mem[NQ18 + i] = 0xFFu;
    put16(H97E, 0x0040u);
    put16(NRAND18, 0x1234u);
    t->rec = NREC18;
    t->randcell = NRAND18;
    /* No `foe`: the eight fields staged here reached a member sis_18ffa
     * never read, so every one of them was this fixture talking to
     * itself. struct sis_foe is gone; the tables it named are reached
     * absolutely by the callees that own them. */
    /* No `pub`: sis_199d6 reaches all three absolutely. */
    t->spawn.ext.eff6 = 0;
    t->spawn.ext.effe = 0;
    t->spawn.ext.f006 = 0;
    t->spawn.ext.f07a = 0;
    t->spawn.ext.f096 = NM1418;
    t->spawn.ext.f0ba = 0;
    t->spawn.ext.f016 = 0;
    t->spawn.ext.w1658 = 0;
    t->spawn.ext.w098c = 0;
    t->spawn.q = NQ18;
    t->spawn.qend = NQEND18;
    t->spawn.spawn = NSPAWN18;
    t->spawn.send = NSEND18;
    t->spawn.btab = NBTAB18;
}

int main(void)
{
    mem = calloc(MEMSZ, 1u);
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = mem;
    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    put16(SLOT + 0x0Cu, 0x1234u);
    put16(SLOT + 0x10u, 0xFFECu);
    sis_1bb08((const struct sis_rec_head *)(mem + SLOT));
    check(get16(G690) == 0x1234u, "B1 g690");
    check(get16(G692) == 0xFFECu, "B1 g692");
    check(get16(G69E) == 0x0004u, "B1 fx");
    check(get16(G6A0) == 0x0004u, "B1 fy");
    check(get16(G696) == 0x0246u, "B1 tx");
    check(get16(G698) == 0xFFFDu, "B1 ty");
    check(get16(G6A2) == 0x0001u, "B1 slope");

    memset(mem, 0, MEMSZ);
    put16(SLOT + 0x0Cu, 0xFFF7u);
    put16(SLOT + 0x10u, 0x0008u);
    sis_1bb08((const struct sis_rec_head *)(mem + SLOT));
    check(get16(G69E) == 0x0007u, "B2 fx");
    check(get16(G6A0) == 0x0000u, "B2 fy");
    check(get16(G696) == 0xFFFEu, "B2 tx");
    check(get16(G698) == 0x0001u, "B2 ty");
    check(get16(G6A2) == 0x0000u, "B2 slope");

    memset(mem, 0, MEMSZ);
    put16(SLOT + 0x0Cu, 0x0007u);
    put16(SLOT + 0x10u, 0x0007u);
    sis_1bb08((const struct sis_rec_head *)(mem + SLOT));
    check(get16(G6A2) == 0x0001u, "B3 slope tie");
    check(get16(G696) == 0x0000u, "B3 tx");
    check(get16(G698) == 0x0000u, "B3 ty");

    memset(mem, 0, MEMSZ);
    base_fixture();
    poke_slot(0, 1, 0, 0x09u, 5);
    poke_slot(1, 1, 0, 0x0Bu, 3);
    sis_1bbaa();
    check(mem[FLAG] == 0, "A1 disarm");
    check(mem[SBASE + 0xCBu] == 1, "A1 mark0");
    check(mem[SBASE + 0xE2u + 0xCBu] == 1, "A1 sweep1");

    memset(mem, 0, MEMSZ);
    base_fixture();
    mem[FLAG] = 0;
    poke_slot(0, 1, 0, 0x09u, 5);
    poke_slot(1, 1, 0, 0x0Au, 3);
    sis_1bbaa();
    check(mem[FLAG] == 0, "A2 flag stays");
    check(mem[SBASE + 0xCBu] == 0, "A2 no mark");

    memset(mem, 0, MEMSZ);
    base_fixture();
    mem[THRESH + 1u] = 0x00u;
    poke_slot(0, 1, 0, 0x09u, 5);
    sis_1bbaa();
    check(mem[FLAG] == 1, "A3 gated");
    check(mem[SBASE + 0xCBu] == 0, "A3 no mark");

    memset(mem, 0, MEMSZ);
    base_fixture();
    put32(CLASSES + 4u, LIST2);
    poke_slot(0, 1, 0, 0x09u, 5);
    sis_1bbaa();
    check(mem[FLAG] == 1, "A4 empty list");
    check(mem[SBASE + 0xCBu] == 0, "A4 no mark");

    memset(mem, 0, MEMSZ);
    base_fixture();
    poke_slot(0, 1, 0, 0x09u, 7);
    poke_slot(1, 1, 0, 0x0Au, 2);
    sis_1bbaa();
    check(mem[FLAG] == 1, "A5 bounds miss");
    check(mem[SBASE + 0xCBu] == 0, "A5 no mark0");
    check(mem[SBASE + 0xE2u + 0xCBu] == 0, "A5 no mark1");

    memset(mem, 0, MEMSZ);
    base_fixture();
    poke_slot(0, 0, 0, 0x09u, 5);
    poke_slot(1, 1, 3, 0x0Au, 5);
    sis_1bbaa();
    check(mem[FLAG] == 1, "A6 status mode miss");
    check(mem[SBASE + 0xCBu] == 0, "A6 no mark0");
    check(mem[SBASE + 0xE2u + 0xCBu] == 0, "A6 no mark1");

    memset(mem, 0, MEMSZ);
    base_fixture();
    put16(COUNT, 1);
    poke_slot(0, 1, 0, 0x0Bu, 5);
    poke_slot(1, 1, 0, 0x09u, 5);
    sis_1bbaa();
    check(mem[FLAG] == 1, "A7 count trip");
    check(mem[SBASE + 0xE2u + 0xCBu] == 0, "A7 unscanned");

    {
        static const uint8_t l1[] = {0x06u};
        static const uint8_t e1[] = {0x16u, 0x0Au, 0x06u, 0x00u,
                                     0x16u, 0x0Fu, 0x06u, 0x00u};
        struct sis_17934 t = make_gprox();

        memset(mem, 0, MEMSZ);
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

        memset(mem, 0, MEMSZ);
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

        memset(mem, 0, MEMSZ);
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

        memset(mem, 0, MEMSZ);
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

        memset(mem, 0, MEMSZ);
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

        memset(mem, 0, MEMSZ);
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

    memset(mem, 0, MEMSZ);
    put32(DCUR, 5);
    put32(SLOT + 0x3Eu, DCUR);
    mem[SLOT + 0x1Eu] = 0;
    check(sis_132e0(SLOT) == 0, "E1 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F14ul, "E1 cursor");

    memset(mem, 0, MEMSZ);
    put32(DCUR, 0x11ul);
    put32(DCUR + 4u, 0xFFFFFFFFul);
    put32(SLOT + 0x3Eu, DCUR);
    put32(C4AX, 0x77ul);
    put32(SLOT + 0x4Au, C4AX);
    mem[SLOT + 0x1Au] = 1;
    put16(SLOT + 0x1Cu, 2);
    check(sis_132e0(SLOT) == 0, "E2 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F30ul, "E2 reload");
    check(get16(SLOT + 0x1Cu) == 1, "E2 count");

    memset(mem, 0, MEMSZ);
    put32(DCUR, 0x12ul);
    put32(DCUR + 4u, 0xFFFFFFFFul);
    put32(SLOT + 0x3Eu, DCUR);
    put32(C46X, 0x78ul);
    put32(SLOT + 0x46u, C46X);
    mem[SLOT + 0x1Au] = 2;
    put16(SLOT + 0x1Cu, 1);
    check(sis_132e0(SLOT) == 1, "E3 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F20ul, "E3 reload");
    check(get16(SLOT + 0x1Cu) == 0, "E3 count");

    memset(mem, 0, MEMSZ);
    put32(DCUR, 0x13ul);
    put32(DCUR + 4u, 0xFFFFFFFFul);
    put32(SLOT + 0x3Eu, DCUR);
    put32(C4AX, 0x79ul);
    put32(SLOT + 0x4Au, C4AX);
    mem[SLOT + 0x1Au] = 1;
    put16(SLOT + 0x1Cu, 1);
    check(sis_132e0(SLOT) == 1, "E4 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F30ul, "E4 reload");
    check(get16(SLOT + 0x1Cu) == 0, "E4 count");

    memset(mem, 0, MEMSZ);
    put32(DCUR, 7);
    put32(DCUR + 4u, 8);
    put32(SLOT + 0x3Eu, DCUR);
    mem[SLOT + 0x1Eu] = 1;
    check(sis_132e0(SLOT) == 0, "E5 hit");
    check(get32(SLOT + 0x3Eu) == 0x00000F18ul, "E5 double");

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, MEMSZ);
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
        sis_13068(SLOT, &t);
        check(get32(REQ970) == 0x00000F10ul, "R1 plant970");
        check(get32(REQ974) == 0x00000100ul, "R1 plant974");
        check(get32(SLOT + 0x0Cu) == 11, "R1 accum");
        check(get32(SLOT + 0x4Eu) == 0xA5A5A5A5ul, "R1 no pack");
        check(get32(SLOT + 0x42u) == 0x5A5A5A5Aul, "R1 no cur");
        check(get32(SLOT + 0x3Eu) == 0x00000F18ul, "R1 cursor");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, MEMSZ);
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 2;
        mem[SLOT + 0x1Eu] = 2;
        mem[SLOT + 0x1Fu] = 0;
        mem[SLOT + 0x23u] = 1;
        mem[SLOT + 0x22u] = 0;
        put32(DCUR, 3);
        put32(SLOT + 0x3Eu, DCUR);
        sis_13068(SLOT, &t);
        check(get32(REQ970) == 0x00000F10ul, "R2 plant970");
        check(get32(SLOT + 0x4Eu) == 0x00880094ul, "R2 pack");
        check(get32(SLOT + 0x42u) == 0x00000F10ul, "R2 cur");
        check(get32(SLOT + 0x3Eu) == 0x00000F18ul, "R2 cursor");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, MEMSZ);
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
        sis_13068(SLOT, &t);
        check(get32(SLOT + 0x3Eu) == 0x00000F30ul, "R3 cursor");
        check(get16(SLOT + 0x1Cu) == 7, "R3 count");
        check(mem[SLOT + 0x1Au] == 0, "R3 mode");
        check(get32(SLOT + 0x36u) == 0x00000F04ul, "R3 script");
        check(get32(SLOT + 0x4Eu) == 0x00880094ul, "R3 pack");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, MEMSZ);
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
        sis_13068(SLOT, &t);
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

        memset(mem, 0, MEMSZ);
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
        sis_13068(SLOT, &t);
        check(get16(W45C) == 0xFEE0u, "R5 fold");
        check(get32(SLOT + 0x42u) == 0x00000F10ul, "R5 cur");
        check(get32(SLOT + 0x3Eu) == 0x00000F14ul, "R5 cursor");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, MEMSZ);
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
        sis_13068(SLOT, &t);
        check(mem[SLOT + 0x25u] == 0x1E, "R6 count");
        check(mem[F75E] == 1, "R6 flag");
        check(get32(EBUF) == 0, "R6 buf0");
        check(get32(EBUF + 4u) == 0, "R6 buf1");
        check(get32(EBUF + 8u) == 0, "R6 buf2");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, MEMSZ);
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 4;
        mem[SLOT + 0x1Eu] = 0;
        mem[SLOT + 0x1Fu] = FL_PACK;
        put16(SLOT + 0x0Cu, 0x30u);
        put16(SLOT + 0x10u, 0x40u);
        put16(SLOT + 0x14u, 0x50u);
        sis_13068(SLOT, &t);
        check(get32(SLOT + 0x3Eu) == 0x00020C14ul, "R7 cursor");
        check(get32(SLOT + 0x42u) == 0x00020C14ul, "R7 cur");
        check(get32(SLOT + 0x4Eu) == 0x009800ACul, "R7 pack");
    }

    {
        struct sis_13068 t = make_driver();

        memset(mem, 0, MEMSZ);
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
        sis_13068(SLOT, &t);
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

        memset(mem, 0, MEMSZ);
        dbase();
        mem[SLOT + 0x18u] = 1;
        mem[SLOT + 0x1Au] = 1;
        mem[SLOT + 0x1Eu] = 0;
        mem[SLOT + 0x1Fu] = 0;
        mem[SLOT + 0x18u] = 0;
        put32(SLOT + 0x20u, 0x12345678ul);
        sis_13068(SLOT, &t);
        check(get32(SLOT + 0x20u) == 0x12345678ul, "R10 calm");
        check(mem[SLOT + 0x1Au] == 1, "R10 mode");
    }

    {
        struct sis_150d0 t;

        sbase();
        ebase();
        for (unsigned int i = 0; i < (unsigned int)sizeof(t); i++)
            ((uint8_t *)&t)[i] = 0;
        fill_sight(&dc_sight);
    t.sight = &dc_sight;
        put32(SLOT + 0x0C, 0x00800000ul);
        put32(SLOT + 0x10, 0x00800000ul);
        put32(SLOT + 0x14, 0x00400000ul);
        put32(SLOT + 0x58, ESREC);
        sis_150d0(mem, SLOT, &t);
        check(get16(SLOT + 0x4A) == 0, "P1 t0a");
        check(get16(SLOT + 0x4C) == 0, "P1 t0b");
        check(get16(SLOT + 0x4E) == 0, "P1 t0c");
        check(get16(SLOT + 0x50) == 0, "P1 t1a");
        check(get16(SLOT + 0x52) == 0, "P1 t1b");
        check(get16(SLOT + 0x54) == 0, "P1 t1c");
        check(get16(SLOT + 0x56) == 0, "P1 t2a");
        check(get16(SLOT + 0x58) == 0, "P1 t2b");
        check(get16(SLOT + 0x5A) == 0x0940u, "P1 t2c");
    }

    {
        struct sis_150d0 t;

        sbase();
        ebase();
        for (unsigned int i = 0; i < (unsigned int)sizeof(t); i++)
            ((uint8_t *)&t)[i] = 0;
        fill_sight(&dc_sight);
    t.sight = &dc_sight;
        mem[EPC + 2u] = 3;
        put32(SLOT + 0x0C, 0x00800000ul);
        put32(SLOT + 0x10, 0x00800000ul);
        put32(SLOT + 0x14, 0x00400000ul);
        put32(SLOT + 0x58, ESREC);
        sis_150d0(mem, SLOT, &t);
        check(get16(SLOT + 0x62) == 0, "P2 t4a");
        check(get16(SLOT + 0x64) == 0, "P2 t4b");
        check(get16(SLOT + 0x66) == 0, "P2 t4c");
    }

    {
        struct sis_150d0 t;

        sbase();
        ebase();
        for (unsigned int i = 0; i < (unsigned int)sizeof(t); i++)
            ((uint8_t *)&t)[i] = 0;
        fill_sight(&dc_sight);
    t.sight = &dc_sight;
        mem[EPC + 1u] = 0x90u;
        put32(SLOT + 0x0C, 0x00800000ul);
        put32(SLOT + 0x10, 0x00800000ul);
        put32(SLOT + 0x14, 0x00400000ul);
        put32(SLOT + 0x58, ESREC);
        sis_150d0(mem, SLOT, &t);
        check(get16(SLOT + 0x4A) == 0, "P4 t0a");
        check(get16(SLOT + 0x4C) == 0, "P4 t0b");
        check(get16(SLOT + 0x4E) == 0, "P4 t0c");
    }

    {
        struct sis_19e42 t;

        sbase();
        ebase();
        for (unsigned int i = 0; i < (unsigned int)sizeof(t); i++)
            ((uint8_t *)&t)[i] = 0;
        fill_sight(&dc_sight);
    t.sight = &dc_sight;
        put32(SLOT + 0x0C, 0x00800000ul);
        put32(SLOT + 0x10, 0x00800000ul);
        put32(SLOT + 0x14, 0x00400000ul);
        put16(SLOT + 0x26, 0xBEEFu);
        put16(SLOT + 0x28, 0xBEEFu);
        put16(SLOT + 0x2A, 0xBEEFu);
        put16(SLOT + 0x2C, 0xBEEFu);
        put16(SLOT + 0x32, 0xBEEFu);
        sis_19e42(mem, (struct sis_f0f_rec *)(mem + SLOT), &t);
        /* WAS 0x00880094, AND THAT VECTOR ENCODED A BUG. This block
         * builds its own zeroed context and never set `t.h97e`, so the
         * port read the word at address 0 and the expectation was
         * fitted to whatever sat there. The height word is reached
         * absolutely now - $40097E, which ebase() stages to $40 - so
         * lo is $40 + $40 + $54 - $80 = $54. */
        check(get32(SLOT + 0x20) == 0x00880054ul, "Q1 pack");
        check(get16(SLOT + 0x26) == 0, "Q1 z0");
        check(get16(SLOT + 0x28) == 0xBEEFu, "Q1 keep1");
        check(get16(SLOT + 0x2A) == 0xBEEFu, "Q1 keep2");
        check(get16(SLOT + 0x2C) == 0, "Q1 z1");
        check(get16(SLOT + 0x32) == 0, "Q1 z2");
    }

    {
        struct sis_19e42 t;

        sbase();
        ebase();
        for (unsigned int i = 0; i < (unsigned int)sizeof(t); i++)
            ((uint8_t *)&t)[i] = 0;
        fill_sight(&dc_sight);
    t.sight = &dc_sight;
        put16(H97E, 0x0100u);
        put32(SLOT + 0x0C, 0x01C80000ul);
        put32(SLOT + 0x10, 0x01A00000ul);
        put32(SLOT + 0x14, 0x00500000ul);
        sis_19e42(mem, (struct sis_f0f_rec *)(mem + SLOT), &t);
        check(get16(SLOT + 0x38) == 0, "Q2 t0a");
        check(get16(SLOT + 0x3A) == 0, "Q2 t0b");
        check(get16(SLOT + 0x3C) == 0, "Q2 t0c");
        check(get16(SLOT + 0x3E) == 0, "Q2 t1a");
        check(get16(SLOT + 0x40) == 0, "Q2 t1b");
        check(get16(SLOT + 0x42) == 0, "Q2 t1c");
        check(get16(SLOT + 0x44) == 0, "Q2 t2a");
        check(get16(SLOT + 0x46) == 0, "Q2 t2b");
        check(get16(SLOT + 0x48) == 0, "Q2 t2c");
    }

    {
        struct sis_150d0 t = make_150d0();

        sbase();
        ebase();
        put32(SLOT + 0x0C, 0x00800000ul);
        put32(SLOT + 0x10, 0x00800000ul);
        put32(SLOT + 0x14, 0x00400000ul);
        put32(SLOT + 0x58, ESREC);
        sis_150d0(mem, SLOT, &t);
        check(get16(SLOT + 0x4A) == 0, "P1 t0a");
        check(get16(SLOT + 0x4C) == 0, "P1 t0b");
        check(get16(SLOT + 0x4E) == 0, "P1 t0c");
        check(get16(SLOT + 0x50) == 0, "P1 t1a");
        check(get16(SLOT + 0x52) == 0, "P1 t1b");
        check(get16(SLOT + 0x54) == 0, "P1 t1c");
        check(get16(SLOT + 0x56) == 0, "P1 t2a");
        check(get16(SLOT + 0x58) == 0, "P1 t2b");
        check(get16(SLOT + 0x5A) == 0x0940u, "P1 t2c");
    }

    {
        struct sis_150d0 t = make_150d0();

        sbase();
        ebase();
        mem[EPC + 2u] = 3;
        put32(SLOT + 0x0C, 0x00800000ul);
        put32(SLOT + 0x10, 0x00800000ul);
        put32(SLOT + 0x14, 0x00400000ul);
        put32(SLOT + 0x58, ESREC);
        sis_150d0(mem, SLOT, &t);
        check(get16(SLOT + 0x62) == 0, "P2 t4a");
        check(get16(SLOT + 0x64) == 0, "P2 t4b");
        check(get16(SLOT + 0x66) == 0, "P2 t4c");
    }

    {
        struct sis_150d0 t = make_150d0();

        sbase();
        ebase();
        mem[EPC + 1u] = 0x90u;
        put32(SLOT + 0x0C, 0x00800000ul);
        put32(SLOT + 0x10, 0x00800000ul);
        put32(SLOT + 0x14, 0x00400000ul);
        put32(SLOT + 0x58, ESREC);
        sis_150d0(mem, SLOT, &t);
        check(get16(SLOT + 0x4A) == 0, "P4 t0a");
        check(get16(SLOT + 0x4C) == 0, "P4 t0b");
        check(get16(SLOT + 0x4E) == 0, "P4 t0c");
    }

    {
        struct sis_19e42 t = make_19e42();

        sbase();
        ebase();
        put32(SLOT + 0x0C, 0x00800000ul);
        put32(SLOT + 0x10, 0x00800000ul);
        put32(SLOT + 0x14, 0x00400000ul);
        put16(SLOT + 0x26, 0xBEEFu);
        put16(SLOT + 0x28, 0xBEEFu);
        put16(SLOT + 0x2A, 0xBEEFu);
        put16(SLOT + 0x2C, 0xBEEFu);
        put16(SLOT + 0x32, 0xBEEFu);
        sis_19e42(mem, (struct sis_f0f_rec *)(mem + SLOT), &t);
        check(get32(SLOT + 0x20) == 0x00880054ul, "Q1 pack");
        check(get16(SLOT + 0x26) == 0, "Q1 z0");
        check(get16(SLOT + 0x28) == 0xBEEFu, "Q1 keep1");
        check(get16(SLOT + 0x2A) == 0xBEEFu, "Q1 keep2");
        check(get16(SLOT + 0x2C) == 0, "Q1 z1");
        check(get16(SLOT + 0x32) == 0, "Q1 z2");
    }

    {
        struct sis_19e42 t = make_19e42();

        sbase();
        ebase();
        put16(H97E, 0x0100u);
        put32(SLOT + 0x0C, 0x01C80000ul);
        put32(SLOT + 0x10, 0x01A00000ul);
        put32(SLOT + 0x14, 0x00500000ul);
        sis_19e42(mem, (struct sis_f0f_rec *)(mem + SLOT), &t);
        check(get16(SLOT + 0x38) == 0, "Q2 t0a");
        check(get16(SLOT + 0x3A) == 0, "Q2 t0b");
        check(get16(SLOT + 0x3C) == 0, "Q2 t0c");
        check(get16(SLOT + 0x3E) == 0, "Q2 t1a");
        check(get16(SLOT + 0x40) == 0, "Q2 t1b");
        check(get16(SLOT + 0x42) == 0, "Q2 t1c");
        check(get16(SLOT + 0x44) == 0, "Q2 t2a");
        check(get16(SLOT + 0x46) == 0, "Q2 t2b");
        check(get16(SLOT + 0x48) == 0, "Q2 t2c");
    }

    {
        struct sis_19a40 t;
        unsigned int i;

        for (i = 0; i < (unsigned int)sizeof(t); i++)
            ((uint8_t *)&t)[i] = 0;
        t.e42 = make_19e42();
        t.spawn.q = EQ;
        t.spawn.qend = EQEND;
        t.dis = EDIS;
        t.latch = ELATCH;
        t.pairs = EPAIRS;
        t.box = EBOX;
        t.snd = ESND;
        /* No `rec`: reached absolutely, and EREC is that address. */
        sbase();
        ebase();
        for (i = 0; i < 10; i++) {
            if (i == 0) {
                mem[EREC + i * 0x38u + 0x18u] = 0;
            } else {
                mem[EREC + i * 0x38u + 0x18u] = 1;
                put32(EREC + i * 0x38u + 0x0Cu, 0x00080000ul);
            }
        }
        for (i = 0; i < 10; i++)
            mem[EPAIRS + i] = 0;
        put32(EBOX, 0x0D60u);
        put16(0x0D60u + 0x10u, 0xFFFFu);
        for (i = 0; i < 20; i++)
            mem[ESND + i] = 0;
        mem[EDIS] = 1;
        mem[ELATCH] = 0;
        sis_19a40(mem, &t);
        check(mem[EREC + 0x18u] == 1, "S1 status");
        check(mem[EREC + 0x1Au] == 1, "S1 mode");
        check(get32(EREC + 0x0Cu) == 0x00040000ul, "S1 x");
        check(get32(EREC + 0x10u) == 0x00040000ul, "S1 y");
        check(get32(EREC + 0x14u) == 0x3FD80000ul, "S1 z");
        check(get32(EREC + 0x1Cu) == 0x000224CAul, "S1 link");
        check(get32(EREC + 0x04u) == 0xFFFC0000ul, "S1 vel");
        check(get32(EREC + 0x20u) == 0x00884068ul, "S1 pack");
        check(get16(EREC + 0x26u) == 0, "S1 head");
        check(mem[ELATCH] == 0, "S1 latch shut");
        check(mem[EREC + 0x38u + 0x18u] == 1, "S1 busy kept");
    }

    {
        struct sis_19baa t;
        unsigned int i;

        for (i = 0; i < (unsigned int)sizeof(t); i++)
            ((uint8_t *)&t)[i] = 0;
        t.e42 = make_19e42();
        t.lvl = 0x0F00u;
        t.gate762 = 0x0F02u;
        t.lo10 = 0x0F04u;
        /* No `rec`: reached absolutely, and EREC is that address. */
        t.randcell = 0x0F08u;
        make_ground(&dc_ground);
        t.ground = &dc_ground;
        sbase();
        ebase();
        fbase();
        put16(0x0F00u, 4);
        mem[0x0F02u] = 0;
        put32(0x0F04u, 0);
        mem[EREC + 0x18u] = 1;
        mem[EREC + 0x1Au] = 1;
        mem[EREC + 0x24u] = 0;
        mem[EREC + 0x25u] = 5;
        put32(EREC + 0x0Cu, 0x00800000ul);
        put32(EREC + 0x10u, 0x00800000ul);
        put32(EREC + 0x14u, 0x00400000ul);
        sis_19baa(mem, &t);
        check(mem[EREC + 0x18u] == 1, "F1 status");
        check(mem[EREC + 0x24u] == 1, "F1 tick");
        check(mem[EREC + 0x1Au] == 1, "F1 mode");
        check(get32(EREC + 0x20u) == 0x00880054ul, "F1 pack");
        check(get16(EREC + 0x26u) == 0, "F1 head");
    }

    {
        struct sis_19baa t;
        unsigned int i;

        for (i = 0; i < (unsigned int)sizeof(t); i++)
            ((uint8_t *)&t)[i] = 0;
        t.e42 = make_19e42();
        t.lvl = 0x0F00u;
        t.gate762 = 0x0F02u;
        t.lo10 = 0x0F04u;
        /* No `rec`: reached absolutely, and EREC is that address. */
        t.randcell = 0x0F08u;
        make_ground(&dc_ground);
        t.ground = &dc_ground;
        sbase();
        ebase();
        fbase();
        put16(0x0F00u, 4);
        mem[0x0F02u] = 0;
        put32(0x0F04u, 0);
        put16(0x0F08u, 0);
        mem[EREC + 0x18u] = 1;
        mem[EREC + 0x1Au] = 1;
        mem[EREC + 0x1Bu] = 2;
        mem[EREC + 0x24u] = 0;
        mem[EREC + 0x25u] = 1;
        put32(EREC + 0x1Cu, 0x0D70u);
        put32(0x0D70u, 0x11223344ul);
        put32(0x0D74u, 0xFFFFFFFFul);
        put32(EREC + 0x04u, 0);
        put32(EREC + 0x0Cu, 0x00800000ul);
        put32(EREC + 0x10u, 0x00800000ul);
        put32(EREC + 0x14u, 0x7FFFFFFFul);
        sis_19baa(mem, &t);
        check(mem[EREC + 0x18u] == 1, "F2 status");
        check(mem[EREC + 0x24u] == 0, "F2 reset");
        check(mem[EREC + 0x1Au] == 0, "F2 mode");
        check(mem[EREC + 0x1Bu] == 1, "F2 rearm");
        check(mem[EREC + 0x25u] == 1, "F2 rate");
        check(get32(EREC + 0x04u) == 0, "F2 vel kept");
        check(get32(EREC + 0x1Cu) == 0x000224D6ul, "F2 link");
        check(get32(EREC + 0x20u) == 0x00888013ul, "F2 pack");
    }

    {
        /* P0: small positive point packs through. */
        memset(mem, 0, MEMSZ);
        put16(SLOT + 0x0Cu, 0x0100u);
        put16(SLOT + 0x10u, 0x0200u);
        put16(SLOT + 0x14u, 0x0010u);
        put16(H97E, 0x0000u);
        sis_199d6((struct sis_t789_rec *)(mem + SLOT));
        check(get32(SLOT + 0x20u) == 0x0188FEE4ul, "P0 pack");
        check(get16(G690) == 0x0100u, "P0 gx");
        check(get16(G692) == 0x0200u, "P0 gy");
    }

    {
        /* P1: negative point exercises the sign extension. */
        memset(mem, 0, MEMSZ);
        put16(SLOT + 0x0Cu, 0xFFF0u);
        put16(SLOT + 0x10u, 0x0008u);
        put16(SLOT + 0x14u, 0xFF00u);
        put16(H97E, 0x0010u);
        sis_199d6((struct sis_t789_rec *)(mem + SLOT));
        check(get32(SLOT + 0x20u) == 0x00A0FF68ul, "P1 pack");
        check(get16(G690) == 0xFFF0u, "P1 gx");
        check(get16(G692) == 0x0008u, "P1 gy");
    }

    {
        /* P2: large point wraps the low word. */
        memset(mem, 0, MEMSZ);
        put16(SLOT + 0x0Cu, 0x1000u);
        put16(SLOT + 0x10u, 0x0000u);
        put16(SLOT + 0x14u, 0x0000u);
        put16(H97E, 0x0000u);
        sis_199d6((struct sis_t789_rec *)(mem + SLOT));
        check(get32(SLOT + 0x20u) == 0xF088F854ul, "P2 pack");
        check(get16(G690) == 0x1000u, "P2 gx");
        check(get16(G692) == 0x0000u, "P2 gy");
    }

    {
        /* W0: a live record returns before any write or RNG step. */
        struct sis_18ffa t;

        memset(&t, 0, sizeof t);
        base18ffa(&t);
        mem[NREC18 + 2u * NSTR18 + 0x18u] = 1;
        mem[NREC18 + 2u * NSTR18 + 0x25u] = 0x99u;
        put32(NREC18 + 0x0Cu, 0x00BC0000ul);
        sis_18ffa(mem, &t);
        check(get16(NRAND18) == 0x1234u, "W0 seed kept");
        check(mem[NREC18 + 2u * NSTR18 + 0x25u] == 0x99u, "W0 kind kept");
        check(get32(NREC18 + 0x0Cu) == 0x00BC0000ul, "W0 pos kept");
        check(mem[NSPAWN18] == 0, "W0 spawn kept");
    }

    {
        /* W1: the full seed from 0x1234 with id 7. Every
         * value below is a tests/models/dchain_model.py
         * vector; the 17 retries prove the search arm ran. */
        struct sis_18ffa t;
        static const uint16_t wx[9] = {0x02DEu, 0x02EEu, 0x0322u,
                                       0x02DAu, 0x02E6u, 0x02F2u,
                                       0x0332u, 0x031Au, 0x0336u};
        static const uint16_t wy[9] = {0x033Eu, 0x030Eu, 0x02E2u,
                                       0x02EAu, 0x032Au, 0x02F6u,
                                       0x02FAu, 0x02FEu, 0x02EEu};
        static const uint8_t wkind[9] = {7, 7, 7, 8, 8, 8, 9, 9, 9};
        static const uint8_t wface[9] = {0x0Eu, 0x0Fu, 0x02u, 0x08u, 0x08u,
                                         0x08u, 0x00u, 0x00u, 0x10u};
        static const uint32_t wvel0[9] = {
            0x0000B340ul, 0x0000ECC0ul, 0x0000B340ul, 0xFFFC0000ul,
            0xFFFC0000ul, 0xFFFC0000ul, 0x00040000ul, 0x00040000ul, 0ul};
        static const uint32_t wvel1[9] = {
            0xFFFF4CC0ul, 0xFFFF9E00ul, 0x0000B340ul, 0ul, 0ul, 0ul, 0ul,
            0ul, 0ul};
        static const uint32_t wanim[9] = {
            0x00021F72ul, 0x00021F72ul, 0x00021F72ul, 0x000219EAul,
            0x000219EAul, 0x000219EAul, 0x00021D4Eul, 0x00021D4Eul,
            0x00021F06ul};
        static const uint32_t wpack[9] = {
            0x00E83CF4ul, 0x00A83D04ul, 0x00483D00ul, 0x00983D20ul,
            0x00CC3CFAul, 0x008C3D0Eul, 0x00503CECul, 0x006C3CF6ul,
            0x00403CF0ul};
        uint8_t k;

        memset(&t, 0, sizeof t);
        base18ffa(&t);
        sis_18ffa(mem, &t);
        check(get16(NRAND18) == 0xDCE4u, "W1 rand stepped");
        for (k = 0; k < 9; k++) {
            uint32_t r = NREC18 + (uint32_t)k * NSTR18;

            check(get16(r + 0x0Cu) == wx[k], "W1 x");
            check(get16(r + 0x10u) == wy[k], "W1 y");
            check(mem[r + 0x25u] == wkind[k], "W1 kind");
            check(mem[r + 0x18u] == 1, "W1 status");
            check(mem[r + 0x1Au] == 0, "W1 mode");
            check(mem[r + 0x26u] == wface[k], "W1 facing");
            check(get32(r) == wvel0[k], "W1 vel0");
            check(get32(r + 4u) == wvel1[k], "W1 vel1");
            check(get32(r + 0x14u) == 0x3F6E0000ul, "W1 fixed");
            check(get32(r + 0x1Cu) == wanim[k], "W1 anim");
            check(get32(r + 0x20u) == wpack[k], "W1 pack");
            check(mem[NSPAWN18 + (uint32_t)k * 0x0Eu] == wkind[k],
                  "W1 spawn kind");
            check(mem[NSPAWN18 + (uint32_t)k * 0x0Eu + 1u] == 7,
                  "W1 spawn id");
        }
        /* Index order, for the same reason as test_setup.c's q2
         * and test_respawn.c's gh0: $18E6C splices each record
         * at the first queued entry whose box is not strictly
         * before the new one, and this fixture leaves the spawn
         * records' boxes zeroed, so each record appends at the
         * end. Was 8, 7 while sis_boxover read its boxes two
         * bytes early. */
        check(mem[NQ18] == 0, "W1 queue head");
        check(mem[NQ18 + 1u] == 1, "W1 queue next");
        check(get16(G690) == 0x0336u, "W1 g690");
        check(get16(G692) == 0x02EEu, "W1 g692");
    }

    {
        /* Record walk: the nine cases diff_1912c.rhai runs on
         * the board, same order and same numbers.
         *
         * THE REAL ADDRESSES NOW, because sis_1912c reaches all four
         * absolutely - the level word, the player array, its count and
         * the type 7/8/9 record base. XSEQ stays a fixture address: it
         * stands in for the ROM sequences at $2197E and up, which this
         * image cannot hold, and the walk follows the pointer the
         * record carries rather than a base of its own. */
#define XGATE SIS_LEVEL_ADDR
#define XPLAY SIS_SLOTS_ADDR
#define XCNT SIS_NSLOTS_ADDR
#define XRECS (SIS_CELLS_ADDR + 0xDF4u)
#define XSEQ 0x700u
        /* NO CONTEXTS. struct sis_1912c held one field, a struct
         * sis_foe * for sis_facing, and struct sis_foe held eight that
         * all turned out to be callees' own - so both are gone and
         * this routine takes nothing, which is what $1912C takes. Note
         * XRECS above was ALREADY the real base. */
        unsigned int k;

        /* j0: a shut gate touches nothing, counter included. */
        memset(mem, 0, MEMSZ);
        put16(XCNT, 1);
        mem[XRECS + 0x18u] = 1;
        mem[XRECS + 0x24u] = 5;
        sis_1912c();
        check(mem[XRECS + 0x24u] == 5, "X0 a shut gate touches nothing");

        /* j1: open, but a dead record is skipped. */
        memset(mem, 0, MEMSZ);
        put16(XGATE, 4);
        put16(XCNT, 1);
        mem[XRECS + 0x24u] = 5;
        sis_1912c();
        check(mem[XRECS + 0x24u] == 5, "X1 a dead record is skipped");

        /* j2 and j3: the scan's one flag reaches +0x1A, clear
         * when nothing matched and 1 when something did. */
        memset(mem, 0, MEMSZ);
        put16(XGATE, 4);
        put16(XCNT, 1);
        mem[XRECS + 0x18u] = 1;
        mem[XRECS + 0x1Au] = 5;
        put32(XRECS + 0x1Cu, XSEQ);
        sis_1912c();
        check(mem[XRECS + 0x1Au] == 0, "X2 no match clears the mode");
        check(mem[XRECS + 0x24u] == 1, "X2 the counter bumps");

        memset(mem, 0, MEMSZ);
        put16(XGATE, 4);
        put16(XCNT, 1);
        mem[XPLAY + 0x18u] = 1;
        put16(XPLAY + 0x14u, 0x3F6Eu);
        mem[XPLAY + 0x1Bu] = 1;
        mem[XRECS + 0x18u] = 1;
        mem[XRECS + 0x1Au] = 5;
        put32(XRECS + 0x1Cu, XSEQ);
        sis_1912c();
        check(mem[XRECS + 0x1Au] == 1, "X3 a match sets the mode");

        /* j4: mode 2 keeps itself whatever the scan said. */
        memset(mem, 0, MEMSZ);
        put16(XGATE, 4);
        put16(XCNT, 1);
        mem[XPLAY + 0x18u] = 1;
        put16(XPLAY + 0x14u, 0x3F6Eu);
        mem[XPLAY + 0x1Bu] = 1;
        mem[XRECS + 0x18u] = 1;
        mem[XRECS + 0x1Au] = 2;
        put32(XRECS + 0x1Cu, XSEQ);
        sis_1912c();
        check(mem[XRECS + 0x1Au] == 2, "X4 mode 2 is kept");

        /* j5: mode 1's limit is 1, so the counter clears at
         * once where mode 3's would not. */
        memset(mem, 0, MEMSZ);
        put16(XGATE, 4);
        put16(XCNT, 1);
        mem[XPLAY + 0x18u] = 1;
        put16(XPLAY + 0x14u, 0x3F6Eu);
        mem[XPLAY + 0x1Bu] = 1;
        mem[XRECS + 0x18u] = 1;
        mem[XRECS + 0x1Au] = 1;
        put32(XRECS + 0x1Cu, XSEQ);
        sis_1912c();
        check(mem[XRECS + 0x24u] == 0, "X5 mode 1 clears the counter");

        /* j6: +0x25 of 7 with mode 2 only advances the pointer. */
        memset(mem, 0, MEMSZ);
        put16(XGATE, 4);
        put16(XCNT, 1);
        mem[XRECS + 0x18u] = 1;
        mem[XRECS + 0x1Au] = 2;
        mem[XRECS + 0x24u] = 3;
        mem[XRECS + 0x25u] = 7;
        put32(XRECS + 0x1Cu, XSEQ);
        sis_1912c();
        check(get32(XRECS + 0x1Cu) == XSEQ + 4u,
              "X6 mode 2 advances the pointer");

        /* j7: +0x25 of 7 with any other mode folds instead, and
         * bumps +0x1B rather than the pointer. */
        memset(mem, 0, MEMSZ);
        put16(XGATE, 4);
        put16(XCNT, 1);
        mem[XRECS + 0x18u] = 1;
        mem[XRECS + 0x24u] = 3;
        mem[XRECS + 0x25u] = 7;
        put32(XRECS + 0x1Cu, XSEQ);
        put32(XRECS, 0x10000u);
        put32(XRECS + 0x0Cu, 0x40000u);
        sis_1912c();
        check(get32(XRECS + 0x0Cu) == 0x50000u,
              "X7 the fold moves the position");
        check(get32(XRECS + 0x1Cu) == XSEQ, "X7 the pointer stays put");
        check(mem[XRECS + 0x1Bu] == 1, "X7 +0x1B bumped");

        /* j8: the ninth record is reached, which an off-by-one
         * count or a wrong stride would miss. */
        memset(mem, 0, MEMSZ);
        put16(XGATE, 4);
        put16(XCNT, 1);
        k = 8u;
        mem[XRECS + k * 0x28u + 0x18u] = 1;
        mem[XRECS + k * 0x28u + 0x1Au] = 5;
        put32(XRECS + k * 0x28u + 0x1Cu, XSEQ);
        sis_1912c();
        check(mem[XRECS + k * 0x28u + 0x24u] == 1,
              "X8 the ninth record is walked");
    }

    if (failures == 0)
        printf("dchain A/B/C/D/E-part ok\n");
    free(mem);
    return failures != 0;
}
