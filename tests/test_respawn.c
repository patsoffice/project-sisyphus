/* Host tests for src/respawn.c: the $25FC2 respawn chain.
 * Fixture layout matches tests/models/respawn_model.py, and every
 * expected value below is a model vector from that file.
 * Sound ids are observed through the latch byte, reset to
 * $FF before each run. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dchain.h"
#include "memmap.h"   /* the real addresses the absolute cells sit at */
#include "membus.h"   /* sis_host_image, the base SIS_AT adds on a host */
#include "records.h"  /* the record types, for fixtures that hold one */
#include "respawn.h"
#include "romdata.h"  /* sis_respawntab, which tests/romdata_fixture.c defines */

#define SLOT 0x100u
#define ANIM0 0x1100u
/* THE PLAYER ARRAY AT ITS REAL BASE, because sis_rprox sweeps
 * $400018 for $400396 records as its own literals. This was $0800.
 * SLOT above stays a fixture address: it is the record the caller
 * hands in, not one of the swept arrays, and the cases that pass
 * SLOT + $E2 are testing the `q == slot` skip against the array. */
#define BASE0 SIS_SLOTS_ADDR
/* THE REAL QUEUE AND ENTRY TABLE: sis_unqueue dropped `mem`, `q` and
 * `t1`, which $18F52 and $18F70 load as immediates. The image runs to
 * sis_palette at $B00000, so both are spanned. */
#define Q3BC SIS_DLIST_ADDR
#define T1E2 SIS_IDMAP_ADDR
/* THE THREE RESPAWN RESULT CELLS, named this commit. $262B2 and
 * $2637A write them as absolutes - two longs and a byte, which is
 * what `move.l`/`move.l`/`move.b` say - and $2591A reads all three
 * back. These were $1340, $1344 and $1348. */
#define G462 SIS_RESPAWN_X_ADDR
#define G466 SIS_RESPAWN_Y_ADDR
#define G472 SIS_RESPAWN_ATTR_ADDR
/* THE PUBLISH TRIPLE MOVES WITH THE TILE PAIR, because on the machine
 * all five are one block: $400690, $400692, $400694, $400696 and
 * $400698 are the display block's pub_x, pub_y, norm, tile_x and
 * tile_y. Moving only tile_x and tile_y split it - sis_rpub published
 * the first three at $1350 and then compared the last two at $400696,
 * so the before/after test read cells nothing had written, and twelve
 * assertions failed at once. Five contiguous cells move together or
 * not at all. */
#define G690 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_x))
#define G692 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.pub_y))
#define G694 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.norm))
/* THE REAL TILE PAIR. These were $1356 and $1358; $1CABA and $1CC62
 * read $400696 and $400698 as absolutes, which are the display
 * block's tile_x and tile_y at outer +$2C and +$2E. Three other
 * routines read the same two cells - $29CCE as words, $1881C as low
 * bytes - so the fixture now stages where all of them look. */
#define G696 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_x))
#define G698 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.tile_y))
/* THE REAL ADDRESS, not a fixture one: sis_1778e reads the height word
 * absolutely now, and the closures that still carry it as a cell
 * ($1BB08's, $1BAB2's) have to name the same cell or the two readers
 * see different heights. */
#define H97E SIS_H97E_ADDR
/* The level word, the proximity witness and the per-level respawn
 * table, all three reached absolutely now. S394 was $0A00, IDX $135E
 * and TABE $1360. TABE is ROM and holds six pointers; the fixture
 * writes one of them and points it at its own list. */
#define S394 SIS_LEVEL_ADDR
#define IDX SIS_PROX_IDX_ADDR
#define TABE SIS_RESPAWNTAB_ADDR
#define C38 (E1C28 + 0x10u)
#define C42 (E1C28 + 0x1Au)
#define C36 (E1C28 + 0x0Eu)
#define C2C (E1C28 + 0x04u)
/* THE PLAYFIELD, which is hardware and never moves: $1CB36 adds
 * $A00000 to a window offset. This was $1700. The image already
 * spanned it - the allocation reaches the palette. */
#define WIN SIS_PLAYFIELD_ADDR
#define DISPZ 0x1C20u
/* The slot count, which sis_rprox reads as its own literal. Defined
 * twice at the same value; this is the live one and the duplicate
 * below is gone. */
#define NSL SIS_NSLOTS_ADDR
#define D3F4 0x1380u
#define D3FC 0x1390u
/* And the publish base those three sit inside: the family counts from
 * +$16, which is what boardrespawn.c wires and memmap.py explains. */
#define DISP (SIS_DISPBLOCK_ADDR + 0x16u)
/* THE REAL CELLS THE $1CC62 CLOSURE READS. Every one was a fixture
 * address and every one is an instruction literal in $1CABA or
 * $1CC62 - boardrespawn.c cited them individually before this, which
 * is why the move is a rename rather than a search.
 *
 * E1C28 IS THE HEIGHT BLOCK and keeps its name: $1CABE writes four
 * words there and $1CC62 reads them back through C38/C42/C36/C2C,
 * which are still spelled as displacements off it below. */
#define EXTB SIS_REFS_ADDR
#define E1C28 (SIS_CELLS_ADDR + 0x118Cu)
/* T65A is the TABLE; T65PTR is the cell that points at it. $1CB5A
 * reads a long from that cell and indexes what it finds, which this
 * fixture used to skip - it put the table where the pointer goes and
 * the port read it the same way, so both were wrong together and the
 * test passed. On a board t65a is sis_tsearch_bounds, whose first
 * long holds the terrain table's address, and reading the pointer's
 * own bytes as extent words cost every enemy that spawns on terrain.
 * The pointer lives in the gap above NSL.
 *
 * SO IT IS T65PTR THAT MOVES, NOT T65A. $40065A is the POINTER cell -
 * the note above says so - and sis_rcaba reaches it with
 * `at_u32(SIS_TSEARCH_BOUNDS_ADDR)`. The table it points at stays a
 * fixture address, because the board's is the terrain table and this
 * suite stages its own. Pointing T65A at sis_tsearch_bounds instead
 * put the table ON the pointer, which is exactly the bug the note
 * describes, and g0b caught it. */
#define T65A 0x1560u
#define T65PTR SIS_TSEARCH_BOUNDS_ADDR
#define ED0A SIS_RSHIFT_ADDR
#define EB3A SIS_RWINDOW_ADDR
/* ED36 was $1640 and is DEAD: it is ED0A + $2C, which the port
 * computes, and boardrespawn.c's `ed36` field said as much before it
 * was removed. Kept as the derivation so the staging below still
 * names what it writes. */
#define ED36 (SIS_RSHIFT_ADDR + 0x2Cu)
#define ED62 SIS_RBIAS_ADDR
#define T76E SIS_RLINKS_ADDR
#define STP0 SIS_RSTEP0_ADDR
#define STP1 SIS_RSTEP1_ADDR
#define PIB SIS_LVLREC_ADDR
/* WIN was defined twice at the same value; the live one is above, now
 * SIS_PLAYFIELD_ADDR. */
/* The other two arrays sis_rprox sweeps, also its own: the two
 * marble records and the four type-4 records inside sis_cells at
 * +$866, which rom3.c has spelled that way for board_rsp's `.foes`.
 * These were $1800 and $1900. */
#define R2B SIS_MARBREC_ADDR
#define R3B (SIS_CELLS_ADDR + 0x866u)
/* The real cells, as Q3BC above. */
#define KQ SIS_DLIST_ADDR
#define KT1 SIS_IDMAP_ADDR
#define KCNT 0x1A40u
#define KACC 0x1A42u
#define KT2 0x1A44u
#define KT3 0x1A60u
#define KBASE 0x1A80u
#define LVL 0x1AA0u
/* The display block again: $4006A2 is pub.slope at outer +$38,
 * $4006A4/$4006A6 the gdelta pair at +$3A/+$3C that $25DF6 also
 * reads, and $40069E pub.sub_x at +$34 with sub_y the word after -
 * which is why `m69e + 2` was always enough. */
#define G6A2 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.slope))
#define G6A4 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.gdelta_0))
#define G6A6 (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.gdelta_1))
#define M69E (SIS_DISPBLOCK_ADDR + SIS_DISP_AT(pub.sub_x))
/* DIS is a WORD: $158B0 tests both bytes, so the latch cannot be
 * DIS+1 - an id written there reads back as "disabled".
 *
 * THE REAL CELLS NOW, $4003B8 and $401C48, which the map already keeps
 * apart. sis_rspawn raises its three sounds against them directly -
 * `dis` and `latch` left struct sis_respawn's reach when $25BAE took
 * the record - and the contexts in this file that still carry the pair
 * name the same two addresses, so one pair serves both paths. */
#define DIS SIS_SND_DISABLE_ADDR
#define LATCH SIS_SND_LATCH_ADDR
#define ROM0 0x600u
#define TREQ 0x900u
#define TRECC 0x980u
#define TRECT 0x940u
#define RSTATE 0x0A00u
#define RFLAGS 0x0A02u
#define RTIMER 0x0A04u
#define RREC 0x0B00u
#define RSTAB 0x0E00u

/* The whole allocation, so fresh() can clear it without a list; see
 * the note there. Spans the palette because that is where the image
 * already ended. */
#define IMAGE_BYTES (SIS_PALETTE_ADDR + SIS_PALETTE_LEN + 8u)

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

static void put16(uint8_t *p, uint32_t off, uint16_t v)
{
    p[off] = (uint8_t)(v >> 8);
    p[off + 1] = (uint8_t)v;
}

static uint16_t get16(const uint8_t *p, uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)p[off] << 8) | p[off + 1]);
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

static void base_scr(struct sis_script *l)
{
    memset(l, 0, sizeof *l);
    l->dis = DIS;
    l->latch = LATCH;
    l->rom0 = ROM0;
    l->base = BASE0;
    l->nslots = NSL;
    l->stab = 0x1500u;
    /* script.rec's four cells were wired here; sis_recctl reads them
     * out of the map now. */
}

static void base_respawn(struct sis_respawn *t)
{
    memset(t, 0, sizeof *t);
    t->anim0 = ANIM0;
    t->scr062 = 0x1B00u;
    t->scr_fd2 = 0x1B10u;
    t->scr_faa = 0x1B20u;
    t->scr_fb6 = 0x1B30u;
    t->scr_15f = 0x1B40u;
    t->base0 = BASE0;
    t->q3bc = Q3BC;
    t->t1e2 = T1E2;
    t->dis = DIS;
    t->latch = LATCH;
    t->g462 = G462;
    t->g466 = G466;
    t->g472 = G472;
    t->tab1e = TABE;
    t->d3f4 = D3F4;
    t->d3fc = D3FC;
    t->g690 = G690;
    t->g692 = G692;
    t->g694 = G694;
    t->g696 = G696;
    t->g698 = G698;
    t->h97e = H97E;
    t->state = RSTATE;
    t->win = WIN;
    t->extb = EXTB;
    t->t65a = T65PTR;
    put32(mem, T65PTR, T65A);
    t->ed0a = ED0A;
    t->eb3a = EB3A;
    t->ed36 = ED36;
    t->ed62 = ED62;
    t->t76e = T76E;
    t->stp0 = STP0;
    t->stp1 = STP1;
    t->outb = E1C28;
    t->pib = PIB;
    t->g6a2 = G6A2;
    t->g6a4 = G6A4;
    t->g6a6 = G6A6;
    t->c38 = C38;
    t->c42 = C42;
    t->c36 = C36;
    t->c2c = C2C;
    t->m69e = M69E;
    t->idx = IDX;
    t->r2b = R2B;
    t->r3b = R3B;
    t->nslots = NSL;
    /* No kill staging: struct sis_kill is gone. See slots.h for where
     * its seven fields went - the last two were $15BD0's own player
     * base and count word. */
    t->req.state = RSTATE;
    t->req.flags = RFLAGS;
    t->req.timer = RTIMER;
    t->req.rec = RREC;
    t->req.rstab = RSTAB;
    t->req.scr0b = 0x1D766u;
    t->req.scr0d = 0x1D7ACu;
    base_scr(&t->req.script);
    t->req.sp3.lvl = LVL;
}

/* THE WHOLE IMAGE, not MEMSZ plus a hand-kept list. This used to
 * memset $4000 and then clear two absolute cells by name, with a note
 * calling that "the whole list" - and the list was right until the
 * $1CC62 closure stopped threading its context, at which point
 * seventeen more cells sat above the block and would have outlived
 * their tests.
 *
 * ENUMERATING THEM WAS THE BUG WAITING TO HAPPEN. A bound that has to
 * grow every time a cell is named is the same trap that let
 * test_t6g's MEMSZ and test_slots' ATL_MEMSZ each lag a repoint until
 * a sanitiser caught it. The allocation is 11.5MB of calloc,
 * demand-paged, and 38 tests clearing it costs milliseconds; paying
 * that buys a fixture that cannot leak state between cases no matter
 * which cell moves next. */
static void fresh(void)
{
    memset(mem, 0, IMAGE_BYTES);
    mem[LATCH] = 0xFF;
}

/* Proximity returns across the three tables, then a miss. */
static void v_prox(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    put16(mem, NSL, 1);
    mem[BASE0 + 0x18] = 1;
    put16(mem, BASE0 + 0x0C, 0x0010);
    put16(mem, BASE0 + 0x10, 0x0020);
    check(sis_rprox((const struct sis_rec_head *)(mem + SLOT + 0xE2),
               0x10, 0x20, 0x180) == 1,
          "p0 one");
    check(get32(mem, IDX) == 0, "p0 idx");

    fresh();
    base_respawn(&t);
    mem[R2B + 0x18] = 1;
    put16(mem, R2B + 0x0C, 0x0030);
    put16(mem, R2B + 0x10, 0x0040);
    check(sis_rprox((const struct sis_rec_head *)(mem + SLOT),
               0x30, 0x40, 0x180) == 2,
          "p0b two");

    fresh();
    base_respawn(&t);
    mem[R3B + 2 * 0x60 + 0x18] = 1;
    put16(mem, R3B + 2 * 0x60 + 0x0C, 0x0050);
    put16(mem, R3B + 2 * 0x60 + 0x10, 0x0060);
    check(sis_rprox((const struct sis_rec_head *)(mem + SLOT),
               0x50, 0x60, 0x180) == 4,
          "p0c four");

    fresh();
    base_respawn(&t);
    check(sis_rprox((const struct sis_rec_head *)(mem + SLOT),
               0x10, 0x20, 0x180) == 0,
          "p0d none");
}

/* Spawn sub-op plants. */
static void v_spawn(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 6;
    /* THE ROM'S OWN SCRIPT POINTERS NOW, not the fixture's: $25BF2 is
     * `move.l #0x20fde,(0x5a,A2)` and $25C1C is `#0x21062`, both
     * immediates, so `.anim0` and `.scr062` stopped being anything a
     * caller could choose. */
    sis_rspawn((struct sis_player_rec *)(mem + SLOT), 2, &t);
    check(mem[SLOT + 0x18] == 3, "s0 live");
    check(mem[LATCH] == 0x38, "s0 sfx");
    check(get32(mem, SLOT + 0x5A) == 0x20FDEu, "s0 ptr");
    check(mem[SLOT + 0x1A] == 2, "s0 mode");

    fresh();
    base_respawn(&t);
    sis_rspawn((struct sis_player_rec *)(mem + SLOT), 9, &t);
    check(get32(mem, SLOT + 0x5A) == 0x21062u, "s1 ptr");
    check(mem[SLOT + 0x1A] == 9, "s1 mode");
}

/* Full level-entry setup through the table search. */
static void setup_base(struct sis_respawn *t)
{
    /* LEVEL 0 SELECTS THE LIST, which is how the machine selects it
     * too. The five bytes that used to be poked at $1600 with the
     * table pointed at them are fx_lvl0 in tests/romdata_fixture.c -
     * one point, attribute 7, then the terminator - because
     * sis_respawntab is a C array now and there is no table in the
     * image to repoint. */
    put16(mem, S394, 0);
    mem[SLOT + 0x1D] = 7;
    put16(mem, SLOT + 0x32, 2);
    put16(mem, SLOT + 0x34, 3);
    put16(mem, C38, 0x0010);
    put16(mem, C42, 0x0004);
    put16(mem, C36, 0x0020);
    put16(mem, M69E, 0x0002);
    put16(mem, M69E + 2, 0x0003);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    put32(mem, 0x1C00 + 0x0C, 0);
    /* THE REAL TABLE, because sis_rsetup reaches $1D3F4 and $1D3FC
     * itself now - $25B52 and $25B66 are immediates inside $25B40, so
     * no caller ever chose them. The dedicated windrose test below
     * still stages its own pair and passes them in, which is what
     * sis_windrose's two pointer parameters are for. */
    mem[0x1D3F4u] = 0x02;
    base_respawn(t);
}

static void v_setup(void)
{
    struct sis_respawn t;

    fresh();
    setup_base(&t);
    sis_rsetup((struct sis_player_rec *)(mem + SLOT), &t);
    check(get32(mem, SLOT + 0x0C) == 0x00140000u, "t0 x");
    check(get32(mem, SLOT + 0x10) == 0x001C0000u, "t0 y");
    check(mem[SLOT + 0x1B] == 7, "t0 cls");
    /* PUBLISH WRITES THREE OF THE CELLS sis_rground READS, which the
     * fixture's old layout hid completely: sis_pubsplit sets
     * pub.slope, pub.sub_x and pub.sub_y, all three absolutely, and
     * sis_rsetup publishes BEFORE it grounds. While G6A2 sat at $1AB0
     * and M69E at $1AC6 none of that could happen - DISP was $13A0
     * and disjoint from both, so publish wrote into dead space and
     * the fixture asserted the first arm against a stale zero and its
     * own staged multipliers. The board never behaved that way.
     * diff_2591a.rhai passes either way because it plants the real
     * routine - it is the port that was fine and the fixture that was
     * measuring a layout.
     *
     * THE ANSWER IS ZERO, NOT THE $00120000 AN EARLIER PASS DERIVED
     * HERE, and the paragraph below says why: the publish also moves
     * the tile pair, which rebuilds the heights the multipliers would
     * have used. */
    /* ZERO, AND THE STAGED HEIGHTS NEVER REACH sis_rground AT ALL.
     * Measured, after guessing twice and being wrong twice: slope
     * comes out 1 and sub_x/sub_y come out 4 and 4, but C2C, C36, C38
     * and C42 all read ZERO - not the $10/$04/$20 staged above.
     *
     * THE WHOLE CHAIN RUNS, which is what the old layout hid.
     * sis_rsetup writes $FFFF to the tile pair, then sis_rbab2
     * publishes - and publish sets tile_x and tile_y from the slot,
     * which CHANGES them. sis_rbab2 compares the pair before and
     * after and calls sis_rcaba on a change, and sis_rcaba REBUILDS
     * the four height words at $401C28. So sis_rground reads what
     * rcaba just wrote, which against this fixture's empty tables is
     * zero. The staged heights are dead on this path.
     *
     * None of that could happen while G6A2, M69E and the heights sat
     * at fixture addresses disjoint from DISP: publish wrote into
     * dead space, the tile pair never changed, rcaba never ran, and
     * the staged heights survived to be multiplied. The fixture was
     * measuring its own layout.
     *
     * THIS ASSERTION IS NOW WEAK - it says the chain runs and lands
     * on zero, not that the arithmetic is right. h0, h0b and h0c
     * below call sis_rground directly with staged heights and are
     * where that is actually checked. */
    check(get32(mem, SLOT + 0x14) == 0u, "t0 gnd");
    check(get16(mem, SLOT + 0x74) == 0x1000u, "t0 w74");
    check(mem[LATCH] == 0xFF, "t0 quiet");
}

/* Player anim: mid under the line plants FAA, over the
 * line with a safe velocity runs spawn 2. */
static void v_anim(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[BASE0 + 0x1A] = 3;
    put16(mem, RSTATE, 0);
    sis_ranim((struct sis_player_rec *)(mem + BASE0), 5, &t);
    check(mem[BASE0 + 0x1A] == 1, "a0 mode");
    check(get32(mem, BASE0 + 0x5A) == 0x1B20u, "a0 ptr");
    check(mem[LATCH] == 0x39, "a0 sfx");

    fresh();
    base_respawn(&t);
    mem[BASE0 + 0x1A] = 1;
    mem[BASE0 + 0x56] = 0x10;
    mem[BASE0 + 0x57] = 0x30;
    put16(mem, BASE0 + 0x20, 0);
    put16(mem, RSTATE, 0);
    sis_ranim((struct sis_player_rec *)(mem + BASE0), 0, &t);
    check(mem[BASE0 + 0x1A] == 2, "a0b mode");
    check(mem[LATCH] == 0x38, "a0b sfx");
}

/* Player anim with wild velocity runs the full setup. */
static void v_anim_wild(void)
{
    struct sis_respawn t;

    fresh();
    setup_base(&t);
    mem[BASE0 + 0x1A] = 1;
    mem[BASE0 + 0x19] = 7;
    mem[BASE0 + 0x56] = 0x10;
    mem[BASE0 + 0x57] = 0x30;
    put16(mem, BASE0 + 0x20, 0x0100);
    sis_ranim((struct sis_player_rec *)(mem + BASE0), 0, &t);
    check(mem[BASE0 + 0x57] == 100, "a0c v57");
    check(mem[BASE0 + 0x1A] == 4, "a0c mode");
    check(get16(mem, BASE0 + 0xD2) == 1, "a0c d2");
    check(mem[LATCH] == 0x3D, "a0c last");
}

/* Foreign slot with a big step kills and respawns. */
static void v_anim_kill(void)
{
    struct sis_respawn t;
    uint32_t q = BASE0 + 0x100;

    fresh();
    base_respawn(&t);
    mem[q + 0x1A] = 3;
    mem[q + 0x19] = 9;
    mem[KQ] = 0xFF;
    sis_ranim((struct sis_player_rec *)(mem + q), 0x20, &t);
    check(mem[q + 0x1A] == 2, "a1 mode");
    check(mem[q + 0x18] == 2, "a1 dead");
    check(mem[LATCH] == 0x38, "a1 last");
}

/* Step counter inside the window advances the pointer. */
static void v_step_counter(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 2;
    put32(mem, SLOT + 0x5A, ANIM0 + 0x28);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    put32(mem, SLOT + 0x62, 0x100);
    mem[SLOT + 0x66] = 0;
    sis_rstep((struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[SLOT + 0x66] == 0, "r0 cnt");
    check(get32(mem, SLOT + 0x62) == 0x104u, "r0 ptr");
    check(get32(mem, SLOT + 0x5A) == ANIM0 + 0x2Cu, "r0 adv");
}

/* Frame 9 plants the 0x15F script with sound. */
static void v_step_frame9(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 2;
    put32(mem, SLOT + 0x5A, ANIM0 + 0x20);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x20] = 0;
    sis_rstep((struct sis_player_rec *)(mem + SLOT), &t);
    check(get32(mem, SLOT + 0x62) == 0x1B40u, "r1 tab");
    check(mem[SLOT + 0x66] == 0 && mem[SLOT + 0x67] == 1,
          "r1 f67");
    check(mem[LATCH] == 0x5F, "r1 sfx");
}

/* End of script replants by mode and counter byte. */
static void v_step_replant(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 1;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x56] = 5;
    sis_rstep((struct sis_player_rec *)(mem + SLOT), &t);
    /* $26094's ble goes to the $20FD2 arm, so a +0x56 at or
     * under 6 takes scr_fd2 and only one above it takes
     * scr_fb6. This was the other way round until the $25FC2
     * differential measured it. */
    check(get32(mem, SLOT + 0x5A) == 0x1B10u, "r2 ptr");
    check(mem[SLOT + 0x5F] == 0 && mem[SLOT + 0x60] == 2,
          "r2 mode");

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 1;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x56] = 7;
    sis_rstep((struct sis_player_rec *)(mem + SLOT), &t);
    check(get32(mem, SLOT + 0x5A) == 0x1B30u, "r2b ptr");

    /* The compare is signed, so $80 is -128 and takes the
     * at-or-under arm. */
    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 5;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x56] = 0x80;
    sis_rstep((struct sis_player_rec *)(mem + SLOT), &t);
    check(get32(mem, SLOT + 0x5A) == 0x1B10u, "r2c ptr");

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 2;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x56] = 0;
    sis_rstep((struct sis_player_rec *)(mem + SLOT), &t);
    check(get32(mem, SLOT + 0x5A) == 0x1B10u, "r3 ptr");
    check(mem[SLOT + 0x56] == 1, "r3 flv");
}

/* Counter-1 death and the bank-2 unqueue. */
static void v_step_death(void)
{
    struct sis_respawn t;
    uint32_t q = BASE0 + 0x100;

    fresh();
    base_respawn(&t);
    mem[SLOT + 0x1A] = 2;
    mem[SLOT + 0x19] = 7;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    mem[SLOT + 0x56] = 1;
    put16(mem, RSTATE, 3);
    sis_rstep((struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[SLOT + 0x1A] == 2, "r4 mode");
    check(mem[LATCH] == 0x38, "r4 last");

    fresh();
    base_respawn(&t);
    mem[q + 0x1A] = 2;
    mem[q + 0x19] = 5;
    mem[q + 0x18] = 2;
    put32(mem, q + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[q + 0x5F] = 0;
    mem[q + 0x60] = 1;
    mem[q + 0x56] = 2;
    put16(mem, RSTATE, 0);
    mem[Q3BC] = 0;
    mem[Q3BC + 1] = 0xFF;
    put32(mem, T1E2, 0x1400);
    mem[0x1400] = 2;
    mem[0x1401] = 5;
    sis_rstep((struct sis_player_rec *)(mem + q), &t);
    check(mem[Q3BC] == 0xFF && mem[0x1400] == 0, "r5 q");
    check(mem[q + 0x18] == 0, "r5 live");
}

/* Other modes ride the 0x65 respawn into setup. */
static void v_step_other(void)
{
    struct sis_respawn t;

    fresh();
    setup_base(&t);
    mem[SLOT + 0x1A] = 7;
    mem[SLOT + 0x19] = 7;
    put32(mem, SLOT + 0x5A, 0x1B50);
    put32(mem, 0x1B54, 0xFFFFFFFFu);
    mem[SLOT + 0x5F] = 0;
    mem[SLOT + 0x60] = 1;
    sis_rstep((struct sis_player_rec *)(mem + SLOT), &t);
    check(mem[SLOT + 0x57] == 0x65, "r6 flv");
    check(mem[SLOT + 0x1A] == 4, "r6 mode");
}

/* Backward scan plants from the tail. */
static void v_find_back(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    /* LEVEL 1 SELECTS fx_lvl1: two points, attributes 9 and 7. A
     * record with +$1D of 8 gives the near scan a c1 of 8, which
     * neither carries, so it leaves the sentinel and this routine
     * walks back from the terminator with u5 = 7 - taking the LAST
     * entry, which is the one the reverse order exists to prefer. */
    put16(mem, S394, 1);
    mem[SLOT + 0x1D] = 8;
    put16(mem, SLOT + 0x32, 2);
    put16(mem, SLOT + 0x34, 3);
    mem[BASE0 + 0x18] = 1;
    put16(mem, BASE0 + 0x0C, 0x0024);
    put16(mem, BASE0 + 0x10, 0x002C);
    put16(mem, NSL, 1);
    sis_rfind((const struct sis_player_rec *)(mem + SLOT));
    check(get32(mem, G462) == 0x84u, "f0 x");
    check(get32(mem, G466) == 0x84u, "f0 y");
    check(mem[G472] == 7, "f0 cls");
}

/* Extent rebuild: zero fill and const fill. */
static void v_caba(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    put16(mem, G696, 0);
    put16(mem, G698, 0x14);
    put16(mem, EB3A, 0x0020);
    mem[ED0A + 0x15] = 2;
    mem[ED0A + 0x41] = 0;
    put32(mem, WIN, 0);
    put16(mem, T65A, 0);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    sis_rcaba();
    check(get16(mem, E1C28) == 0 && get16(mem, E1C28 + 30) == 0,
          "g0 w0");

    fresh();
    base_respawn(&t);
    put16(mem, G696, 0);
    put16(mem, G698, 0x14);
    put16(mem, EB3A, 0x0020);
    mem[ED0A + 0x15] = 2;
    mem[ED0A + 0x41] = 0;
    put32(mem, WIN + 0x20, 0x12345678);
    put16(mem, T65A + 0x678, 0xF123);
    put16(mem, EXTB, 0x0100);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    sis_rcaba();
    check(get16(mem, E1C28) == 0xE3u, "g0b w0");
    check(get16(mem, E1C28 + 30) == 0xE3u, "g0b w30");
}

/* Publish with and without the scroll move.
 *
 * THE STAGED TILE PAIR IS THE ONLY DIFFERENCE between the two cases
 * now. $1BAB2 latches tile_x and tile_y, quantizes, and rebuilds the
 * heights only when the quantize moved them - so staging the pair at
 * exactly `pos >> 3` is the calm case and staging it anywhere else is
 * the moving one. The old fixture manufactured that difference by
 * handing the quantize A DIFFERENT BLOCK BASE through `t.disp`, which
 * it can no longer do: $1BB50's seven cells are instruction literals
 * and it takes no argument at all.
 *
 * THE HEIGHT SENTINEL MAKES BOTH CHECKS OBSERVATIONS. Without it the
 * calm case would be asserting against a freshly cleared image, which
 * a rebuild that zero-fills would also satisfy. */
static void v_publish(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    put16(mem, SLOT + 0x0C, 0x0018);
    put16(mem, SLOT + 0x10, 0x0028);
    put16(mem, SLOT + 0x14, 0x0038);
    /* $18 >> 3 and $28 >> 3: the pair the quantize is about to
     * write, so the compare at $1BAEA finds it unmoved. */
    put16(mem, G696, 3);
    put16(mem, G698, 5);
    put16(mem, E1C28, 0xA5A5);
    sis_rbab2((const struct sis_rec_head *)(mem + SLOT));
    check(get16(mem, G690) == 0x18u && get16(mem, G692) == 0x28u,
          "b0a pub");
    check(get16(mem, G694) == 0x38u, "b0a norm");
    check(get16(mem, G696) == 3 && get16(mem, G698) == 5, "b0a idx");
    check(get16(mem, E1C28) == 0xA5A5u, "b0a calm");

    fresh();
    base_respawn(&t);
    put16(mem, SLOT + 0x0C, 0x0018);
    put16(mem, SLOT + 0x10, 0x0028);
    put16(mem, SLOT + 0x14, 0x0038);
    put16(mem, G696, 0x14);
    put16(mem, G698, 0x14);
    put16(mem, EB3A, 0x0020);
    mem[ED0A + 0x15] = 2;
    mem[ED0A + 0x41] = 0;
    put32(mem, WIN, 0);
    put16(mem, T65A, 0);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    put16(mem, E1C28, 0xA5A5);
    sis_rbab2((const struct sis_rec_head *)(mem + SLOT));
    check(get16(mem, G696) == 3, "b0b scroll");
    check(get16(mem, E1C28) == 0 && get16(mem, E1C28 + 6) == 0,
          "b0b out");
}

/* Scroll pack, history shift, and the slice bump. */
static void v_scroll(void)
{
    struct sis_respawn t;

    fresh();
    base_respawn(&t);
    put16(mem, SLOT + 0x14, 0x0010);
    mem[SLOT + 0x58] = 0;
    put32(mem, SLOT, 0);
    put16(mem, G690, 0x0100);
    put16(mem, G692, 0x0200);
    put16(mem, H97E, 0x0040);
    put32(mem, SLOT + 0x1E, 0x11111111u);
    put32(mem, SLOT + 0x22, 0x22222222u);
    put32(mem, SLOT + 0x26, 0x33333333u);
    sis_rscroll((struct sis_scroll_rec *)(mem + SLOT), 0);
    check(get16(mem, G696) == 0 && get16(mem, G698) == 0,
          "sc0 same");
    check(get32(mem, SLOT + 0x1E) == 0x008800A4u, "sc0 new");
    check(get32(mem, SLOT + 0x22) == 0x11111111u &&
          get32(mem, SLOT + 0x26) == 0x22222222u, "sc0 shift");

    fresh();
    base_respawn(&t);
    put16(mem, SLOT + 0x0C, 0x0001);
    put16(mem, SLOT + 0x14, 0x0010);
    mem[SLOT + 0x58] = 0x30;
    put32(mem, SLOT, 0x00005000u);
    put16(mem, H97E, 0x0040);
    put32(mem, SLOT + 0x1E, 0x11111111u);
    put32(mem, SLOT + 0x22, 0x22222222u);
    put32(mem, SLOT + 0x26, 0x33333333u);
    sis_rscroll((struct sis_scroll_rec *)(mem + SLOT), 0);
    check(get32(mem, SLOT + 0x1E) == 0x008700A6u, "sc0b new");
}

/* Windrose tables and the ground query both ways. */
static void v_wind_ground(void)
{
    struct sis_respawn t;
    unsigned int i;
    static const uint8_t d4[8] = { 2, 2, 0, 0xFE, 0xFC, 0xFE, 0, 4 };
    static const uint8_t d5[8] = { 2, 0xFE, 0xFC, 0xFE, 0, 2, 4, 0 };

    fresh();
    base_respawn(&t);
    for (i = 0; i < 8; i++) {
        mem[D3F4 + i] = d4[i];
        mem[D3FC + i] = d5[i];
    }
    {
        /* THE RECORD, so the checks name fields rather than the same
         * offsets the routine reaches. */
        struct sis_player_rec *rec = (struct sis_player_rec *)(mem + SLOT);

        sis_windrose(rec, (const int8_t *)(mem + D3F4),
                     (const int8_t *)(mem + D3FC));
        check(rec->rose[SIS_ROSE_X][0] == 0x1000u, "w0 a");
        check(rec->rose[SIS_ROSE_Y][0] == 0x1000u, "w0 b");
        check(rec->rose[SIS_ROSE_X][7] == 0x2000u &&
              rec->rose[SIS_ROSE_Z][0] == 0 && rec->rose_sel == 0,
              "w0 z");
    }

    fresh();
    base_respawn(&t);
    put16(mem, G6A2, 0);
    put16(mem, C38, 0x0010);
    put16(mem, C42, 0x0004);
    put16(mem, C36, 0x0020);
    put16(mem, M69E, 0x0002);
    put16(mem, M69E + 2, 0x0003);
    check(sis_rground(0) == 0x000D0000, "h0 ret");
    check(get16(mem, G6A4) == 12, "h0 g4");
    check(get16(mem, G6A6) == 16, "h0 g6");

    fresh();
    base_respawn(&t);
    put16(mem, G6A2, 1);
    put16(mem, C36, 0x0020);
    put16(mem, C2C, 0x0008);
    put16(mem, C42, 0x0004);
    put16(mem, M69E, 0x0002);
    put16(mem, M69E + 2, 0x0003);
    check(sis_rground(0) == 0x000B8000, "h0b ret");

    fresh();
    base_respawn(&t);
    put16(mem, G696, 0);
    put16(mem, G698, 0x14);
    put16(mem, EB3A, 0x0020);
    mem[ED0A + 0x15] = 2;
    mem[ED0A + 0x41] = 0;
    put32(mem, WIN, 0);
    put16(mem, T65A, 0);
    put32(mem, PIB, 0x1C00);
    put16(mem, 0x1C00 + 0x18, 5);
    put16(mem, M69E, 0x0002);
    put16(mem, M69E + 2, 0x0003);
    check(sis_rground(1) == 0, "h0c ret");
    check(get16(mem, E1C28) == 0, "h0c out");
}

/* Scatter fixtures: the atl scratch cells from
 * tests/models/atl_model.py. The palette and queue live
 * in RAM, so the tests stage them in the work image like
 * any table. Every expected value below is a model vector
 * from that file. */
#define A_AREC 0x2100u
#define A_PAL 0x2200u
#define A_PTAB0 0x2300u
#define A_PTAB1 0x2360u
#define A_RANDST 0x2400u
/* sis_dlist, its computed bound and sis_idmap, where $18E7C,
 * $18EA4 and $18EB8 reach them. These were $2420, $243C and $2440. */
#define A_QTAB SIS_DLIST_ADDR
#define A_QEND (SIS_DLIST_ADDR + SIS_DLIST_LEN - 1u)
#define A_BTAB SIS_IDMAP_ADDR
/* sis_olist, where $18E82 reads it. This was $2480. */
#define A_SPAWN SIS_OLIST_ADDR
#define A_SEND 0x2580u
#define A_SCR 0x2600u
#define A_COUNT 0x2B43u

static void atl_scat_init(struct sis_18cd2 *t)
{
    memset(t, 0, sizeof *t);
    t->randst = A_RANDST;
    t->arec = A_AREC;
    t->pal = A_PAL;
    t->ptab0 = A_PTAB0;
    t->ptab1 = A_PTAB1;
    t->count = A_COUNT;
}

/* PRNG scatter plus the queue/table drop arms. */
static void v_scatter(void)
{
    struct sis_18cd2 t;
    unsigned int i;

    /* S0: count-2 explicit-flavor scatter. */
    fresh();
    atl_scat_init(&t);
    put16(mem, A_RANDST, 0x1234);
    sis_18cd2(2, 5, &t);
    check(mem[A_COUNT] == 2, "s0 count");
    check(get16(mem, 0x2100) == 0x0BD0u, "s0 rec0 x");
    check(get16(mem, 0x2102) == 0x0920u, "s0 rec0 y");
    check(get16(mem, 0x2108) == 0x2800u, "s0 rec0 dir");
    check(get16(mem, 0x210A) == 0x1030u, "s0 rec1 x");
    check(get16(mem, 0x210C) == 0x0460u, "s0 rec1 y");
    check(get16(mem, 0x2112) == 0x2800u, "s0 rec1 dir");

    /* S1: flavor -1 rebuilds the palette and rolls
     * rand(8) directions. */
    fresh();
    atl_scat_init(&t);
    put16(mem, A_RANDST, 0x1234);
    put16(mem, A_PTAB0, 0x1111);
    put16(mem, A_PTAB0 + 2, 0x2222);
    put16(mem, A_PTAB0 + 4, 0x3333);
    put16(mem, A_PTAB1, 0x4444);
    put16(mem, A_PTAB1 + 2, 0x5555);
    put16(mem, A_PTAB1 + 4, 0x6666);
    sis_18cd2(1, -1, &t);
    check(mem[A_COUNT] == 1, "s1 count");
    check(get16(mem, 0x2200) == 0xAFFFu &&
          get16(mem, 0x2202) == 0xCFC0u, "s1 pal0");

    /* S2: negative flavor other than -1 rolls rand(2)
     * directions and leaves the palette alone. */
    fresh();
    atl_scat_init(&t);
    put16(mem, A_RANDST, 0x1234);
    sis_18cd2(1, -2, &t);
    check(get16(mem, A_PAL) == 0, "s2 pal");
    check(mem[A_COUNT] == 1, "s2 count");

    /* S3: zero count plants nothing. */
    fresh();
    atl_scat_init(&t);
    put16(mem, A_RANDST, 0x1234);
    sis_18cd2(0, 5, &t);
    check(mem[A_COUNT] == 0, "s3 count");
    check(get32(mem, 0x2100) == 0, "s3 untouched");

    /* E1: full queue drops the spawn. */
    fresh();
    atl_scat_init(&t);
    for (i = 0; i < 0x1C; i++)
        mem[A_QTAB + i] = 1;
    sis_spawnrec(0x2C, 7);
    check(mem[A_SPAWN] == 0, "e1 kept");

    /* E2: full table drops the spawn; the stride leaves
     * a tail past the last record. */
    fresh();
    atl_scat_init(&t);
    mem[A_QTAB] = 0xFF;
    /* THE WHOLE OLIST: 434 bytes, 31 records on a $0E stride.
     * $100 filled only nineteen of them and left the twentieth
     * free, which was enough while the fixture also set the end
     * bound - and the ROM computes that bound. */
    for (i = 0; i < SIS_OLIST_LEN; i++)
        mem[A_SPAWN + i] = 1;
    sis_spawnrec(0x2C, 7);
    check(mem[A_QTAB] == 0xFF, "e2 kept");
}

/* $17346 fixture map, mirroring
 * tests/models/setup_model.py: the seven stride-$42 acid
 * records, the level table plus fixed and random entry
 * lists, the fixed spawn tables, the position chains,
 * the RNG cell, the level index, the height-table target,
 * the publish block, the hitbox tables, and the giant
 * overlap box. Terrain, queue, spawn, publish, and
 * player-scan cells reuse the fixtures above. */
#define H_ACID 0x2ED0u
#define H_GSTRIDE 0x42u
#define H_LVLTAB 0x2D00u
#define H_LV0 0x2D20u
#define H_LV2 0x2D38u
#define H_TERM 0x2D70u
#define H_T62 0x2D78u
#define H_T66 0x2D90u
#define H_T6A 0x2DA8u
#define H_T82 0x2DB8u
#define H_C0 0x2DD0u
#define H_C1 0x2DD8u
#define H_CR 0x2DE0u
#define H_RAND 0x2DE8u
#define H_LVIDX 0x2DEAu
#define H_PI 0x2DECu
/* THE REAL PUBLISH BASE, which was $2E0C. sis_1bb08 writes $400690
 * and $400692 as instruction literals and the quantize behind it does
 * the same for the other five, so the assertions below have to read
 * the block the routines write. The +$10 and +$16 displacements are
 * unchanged - they are offsets from the publish base either way. */
#define H_PUB (SIS_DISPBLOCK_ADDR + 0x16u)
/* sis_extab_t0e, where sis_extents reads it. This was $2E30,
 * `spawn.ext.f07a`. */
#define H_M12 SIS_EXTAB_T0E_ADDR
#define H_M12R 0x2E50u
#define H_BP 0x2E90u
#define H_BOX 0x2E98u
#define H_BTAB 0x2EA4u

/* The sub-contexts sis_17346 now POINTS at rather than holds.
 * File scope so the context can take their addresses; base17346
 * fills them exactly as it used to fill the members.
 *
 * `h_pub_g` STOOD HERE, a struct sis_1bb08: sis_1bb08 takes a record
 * and nothing else. */
static struct sis_respawn h_rsp_g;

static void base17346(struct sis_17346 *t)
{
    unsigned int i;
    uint8_t k;

    memset(mem, 0, IMAGE_BYTES);
    mem[LATCH] = 0xFF;
    base_respawn(&h_rsp_g);
    t->ground = &h_rsp_g;
    for (i = 0; i < 8; i++)
        put32(mem, H_LVLTAB + i * 4u, H_TERM);
    put32(mem, H_LVLTAB + 2u * 4u, H_LV2);
    put32(mem, H_LVLTAB + 5u * 4u, H_LV0);
    put16(mem, H_LVIDX, 0);
    put16(mem, H_RAND, 0x1234u);
    for (k = 0; k < 7; k++)
        mem[H_ACID + (uint32_t)k * H_GSTRIDE + 0x19u] = 7;
    for (i = 0; i < 0x20u; i++)
        mem[Q3BC + i] = 0xFFu;
    for (i = 0; i < 0x1Cu; i++)
        mem[A_QTAB + i] = 0xFFu;
    put16(mem, G696, 0);
    put16(mem, G698, 0);
    put16(mem, H97E, 0x0040u);
    put16(mem, EB3A, 0x0020u);
    mem[ED0A + 0x15u] = 2;
    mem[ED0A + 0x41u] = 0;
    put32(mem, WIN, 0);
    put16(mem, T65A, 0);
    put32(mem, PIB, H_PI);
    put16(mem, H_PI + 0x18u, 0);
    put16(mem, G6A2, 0);
    put16(mem, C38, 0x0010u);
    put16(mem, C42, 0x0004u);
    put16(mem, C36, 0x0020u);
    put16(mem, M69E, 0x0002u);
    put16(mem, M69E + 2u, 0x0003u);
    for (k = 0; k < 8; k++)
        put32(mem, H_M12 + (uint32_t)k * 4u, H_M12R);
    put16(mem, H_M12R + 0x0Cu, 0x0010u);
    put16(mem, H_M12R + 0x10u, 0x0020u);
    put16(mem, H_M12R + 0x14u, 0x0030u);
    put32(mem, H_M12R + 0x3Au, H_BP);
    put32(mem, H_BP, H_BP);
    mem[H_BP + 4u] = 2;
    mem[H_BP + 5u] = 3;
    mem[H_BP + 6u] = 4;
    mem[H_BP + 7u] = 5;
    for (k = 0; k < 9; k++)
        put32(mem, H_BTAB + (uint32_t)k * 4u, H_BOX);
    put16(mem, H_BOX, 0xFC18u);
    put16(mem, H_BOX + 2u, 0xFC18u);
    put16(mem, H_BOX + 4u, 0xFC18u);
    put16(mem, H_BOX + 6u, 0x03E8u);
    put16(mem, H_BOX + 8u, 0x03E8u);
    put16(mem, H_BOX + 10u, 0x03E8u);
    put16(mem, KCNT, 0);
    t->rec = H_ACID;
    t->lvl_tab = H_LVLTAB;
    t->lvl_idx = H_LVIDX;
    t->randcell = H_RAND;
    t->t62 = H_T62;
    t->t66 = H_T66;
    t->t6a = H_T6A;
    t->t82 = H_T82;
    /* `.move` left struct sis_17346 with struct sis_acidmove: its four
     * fields were a base we supplied, a slot the ROM reads off the
     * stack, and the player table and count, which $1D242 holds as
     * absolutes. Nothing to stage. */
    /* No pack: sis_1778e reaches the display pair and the height word
     * absolutely now, so there is nothing here to point it at. */
    t->unq = Q3BC;
    t->unt1 = T1E2;
}

static void put_foe_entry(uint32_t e, uint8_t b0, uint8_t b1,
                          uint32_t ptr, uint8_t b6)
{
    mem[e] = b0;
    mem[e + 1u] = b1;
    put32(mem, e + 2u, ptr);
    mem[e + 6u] = b6;
    mem[e + 8u] = 0xFFu;
}

static void stage17346fixed(void)
{
    uint32_t r0 = H_ACID;
    uint32_t r1 = H_ACID + H_GSTRIDE;

    put_foe_entry(H_LV0, 0, 0x19u, H_C0, 3);
    put_foe_entry(H_LV0 + 8u, 0, 0x19u, H_C1, 3);
    mem[H_C0] = 0x30u;
    mem[H_C0 + 1u] = 0x28u;
    mem[H_C0 + 2u] = 1;
    mem[H_C0 + 3u] = 0;
    mem[H_C0 + 4u] = 0x2Fu;
    mem[H_C0 + 5u] = 0x27u;
    mem[H_C0 + 6u] = 2;
    mem[H_C0 + 7u] = 0;
    mem[H_C1] = 0x32u;
    mem[H_C1 + 1u] = 0x2Bu;
    mem[H_C1 + 2u] = 1;
    mem[H_C1 + 3u] = 0;
    mem[H_C1 + 4u] = 0x33u;
    mem[H_C1 + 5u] = 0x2Au;
    mem[H_C1 + 6u] = 2;
    mem[H_C1 + 7u] = 0;
    put16(mem, H_LVIDX, 5);
    mem[r0 + 0x18u] = 1;
    put16(mem, r0 + 0x34u, 0x001Au);
    mem[r0 + 0x19u] = 0x41u;
    put32(mem, r0 + 0x30u, 0x00FF0000ul);
    mem[r1 + 0x18u] = 1;
    put16(mem, r1 + 0x34u, 0x0005u);
    put16(mem, r1 + 0x36u, 0x0020u);
    mem[r1 + 0x19u] = 0x42u;
    put32(mem, r1 + 0x30u, 0x00FF0000ul);
}

static void stage17346random(void)
{
    unsigned int j;
    uint32_t r0 = H_ACID;
    uint32_t r1 = H_ACID + H_GSTRIDE;

    put_foe_entry(H_LV2, 0x0Eu, 0x24u, 0, 5);
    for (j = 1; j < 6; j++)
        put_foe_entry(H_LV2 + j * 8u, 0x11u, 0x2Au, 0, 6);
    put32(mem, H_T66, H_CR);
    put32(mem, H_T62, H_CR);
    mem[H_CR] = 0x3Du;
    mem[H_CR + 1u] = 0x3Bu;
    mem[H_CR + 2u] = 1;
    mem[H_CR + 3u] = 0;
    mem[H_CR + 4u] = 0x3Bu;
    mem[H_CR + 5u] = 0x3Bu;
    mem[H_CR + 6u] = 2;
    mem[H_CR + 7u] = 0;
    put16(mem, H_LVIDX, 2);
    mem[r0 + 0x18u] = 1;
    put16(mem, r0 + 0x34u, 0x0025u);
    mem[r0 + 0x19u] = 0x41u;
    put32(mem, r0 + 0x30u, 0x00FF0000ul);
    mem[r1 + 0x18u] = 1;
    put16(mem, r1 + 0x34u, 0x0020u);
    mem[r1 + 0x19u] = 0x42u;
    put32(mem, r1 + 0x30u, 0x00FF0000ul);
}

/* Acid transition spawner: fixed-arm plant plus sweep. */
static void v_acid17346(void)
{
    struct sis_17346 t;

    base17346(&t);
    stage17346fixed();
    sis_17346(0x1A, 0, &t);
    /* gh0: 1 sweep clear */
    check((mem[H_ACID + 0u * H_GSTRIDE + 0x18u] == 0), "gh0 live0");
    check((mem[H_ACID + 0u * H_GSTRIDE + 0x1Bu] == 0), "gh0 kind0");
    check((get16(mem, H_ACID + 0u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh0 x0");
    check((get16(mem, H_ACID + 0u * H_GSTRIDE + 0x10u) == 0x0000), "gh0 y0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE) == 0x00000000), "gh0 v0_0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 4u) == 0x00000000), "gh0 v1_0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 0x14u) == 0x00000000), "gh0 gnd0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 0x28u) == 0x00000000), "gh0 pk0");
    check((mem[H_ACID + 0u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 0u * H_GSTRIDE + 0x25u] == 0), "gh0 m0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 0u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh0 fr0");
    check((get16(mem, H_ACID + 0u * H_GSTRIDE + 0x34u) == 0x001a && get16(mem, H_ACID + 0u * H_GSTRIDE + 0x36u) == 0x0000), "gh0 bd0");
    check((mem[H_ACID + 0u * H_GSTRIDE + 0x19u] == 65), "gh0 id0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 0u * H_GSTRIDE + 0x30u) == 0x00ff0000), "gh0 t0");
    check((mem[H_ACID + 1u * H_GSTRIDE + 0x18u] == 1), "gh0 live1");
    check((mem[H_ACID + 1u * H_GSTRIDE + 0x1Bu] == 0), "gh0 kind1");
    check((get16(mem, H_ACID + 1u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh0 x1");
    check((get16(mem, H_ACID + 1u * H_GSTRIDE + 0x10u) == 0x0000), "gh0 y1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE) == 0x00000000), "gh0 v0_1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 4u) == 0x00000000), "gh0 v1_1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 0x14u) == 0x00000000), "gh0 gnd1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 0x28u) == 0x00000000), "gh0 pk1");
    check((mem[H_ACID + 1u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 1u * H_GSTRIDE + 0x25u] == 0), "gh0 m1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 1u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh0 fr1");
    check((get16(mem, H_ACID + 1u * H_GSTRIDE + 0x34u) == 0x0005 && get16(mem, H_ACID + 1u * H_GSTRIDE + 0x36u) == 0x0020), "gh0 bd1");
    check((mem[H_ACID + 1u * H_GSTRIDE + 0x19u] == 66), "gh0 id1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 1u * H_GSTRIDE + 0x30u) == 0x00ff0000), "gh0 t1");
    check((mem[H_ACID + 2u * H_GSTRIDE + 0x18u] == 0), "gh0 live2");
    check((mem[H_ACID + 2u * H_GSTRIDE + 0x1Bu] == 0), "gh0 kind2");
    check((get16(mem, H_ACID + 2u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh0 x2");
    check((get16(mem, H_ACID + 2u * H_GSTRIDE + 0x10u) == 0x0000), "gh0 y2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE) == 0x00000000), "gh0 v0_2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 4u) == 0x00000000), "gh0 v1_2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 0x14u) == 0x00000000), "gh0 gnd2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 0x28u) == 0x00000000), "gh0 pk2");
    check((mem[H_ACID + 2u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 2u * H_GSTRIDE + 0x25u] == 0), "gh0 m2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 2u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh0 fr2");
    check((get16(mem, H_ACID + 2u * H_GSTRIDE + 0x34u) == 0x0000 && get16(mem, H_ACID + 2u * H_GSTRIDE + 0x36u) == 0x0000), "gh0 bd2");
    check((mem[H_ACID + 2u * H_GSTRIDE + 0x19u] == 7), "gh0 id2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 2u * H_GSTRIDE + 0x30u) == 0x00000000), "gh0 t2");
    check((mem[H_ACID + 3u * H_GSTRIDE + 0x18u] == 0), "gh0 live3");
    check((mem[H_ACID + 3u * H_GSTRIDE + 0x1Bu] == 0), "gh0 kind3");
    check((get16(mem, H_ACID + 3u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh0 x3");
    check((get16(mem, H_ACID + 3u * H_GSTRIDE + 0x10u) == 0x0000), "gh0 y3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE) == 0x00000000), "gh0 v0_3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 4u) == 0x00000000), "gh0 v1_3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 0x14u) == 0x00000000), "gh0 gnd3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 0x28u) == 0x00000000), "gh0 pk3");
    check((mem[H_ACID + 3u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 3u * H_GSTRIDE + 0x25u] == 0), "gh0 m3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 3u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh0 fr3");
    check((get16(mem, H_ACID + 3u * H_GSTRIDE + 0x34u) == 0x0000 && get16(mem, H_ACID + 3u * H_GSTRIDE + 0x36u) == 0x0000), "gh0 bd3");
    check((mem[H_ACID + 3u * H_GSTRIDE + 0x19u] == 7), "gh0 id3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 3u * H_GSTRIDE + 0x30u) == 0x00000000), "gh0 t3");
    check((mem[H_ACID + 4u * H_GSTRIDE + 0x18u] == 0), "gh0 live4");
    check((mem[H_ACID + 4u * H_GSTRIDE + 0x1Bu] == 0), "gh0 kind4");
    check((get16(mem, H_ACID + 4u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh0 x4");
    check((get16(mem, H_ACID + 4u * H_GSTRIDE + 0x10u) == 0x0000), "gh0 y4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE) == 0x00000000), "gh0 v0_4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 4u) == 0x00000000), "gh0 v1_4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 0x14u) == 0x00000000), "gh0 gnd4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 0x28u) == 0x00000000), "gh0 pk4");
    check((mem[H_ACID + 4u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 4u * H_GSTRIDE + 0x25u] == 0), "gh0 m4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 4u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh0 fr4");
    check((get16(mem, H_ACID + 4u * H_GSTRIDE + 0x34u) == 0x0000 && get16(mem, H_ACID + 4u * H_GSTRIDE + 0x36u) == 0x0000), "gh0 bd4");
    check((mem[H_ACID + 4u * H_GSTRIDE + 0x19u] == 7), "gh0 id4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 4u * H_GSTRIDE + 0x30u) == 0x00000000), "gh0 t4");
    check((mem[H_ACID + 5u * H_GSTRIDE + 0x18u] == 1), "gh0 live5");
    check((mem[H_ACID + 5u * H_GSTRIDE + 0x1Bu] == 3), "gh0 kind5");
    check((get16(mem, H_ACID + 5u * H_GSTRIDE + 0x0Cu) == 0x0190), "gh0 x5");
    check((get16(mem, H_ACID + 5u * H_GSTRIDE + 0x10u) == 0x0158), "gh0 y5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE) == 0x00080000), "gh0 v0_5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 4u) == 0x00000000), "gh0 v1_5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 0x14u) == 0x00000000), "gh0 gnd5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 0x28u) == 0x0050ff20), "gh0 pk5");
    check((mem[H_ACID + 5u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 5u * H_GSTRIDE + 0x25u] == 2), "gh0 m5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 0x3Eu) == 0x00020ea4 && get32(mem, H_ACID + 5u * H_GSTRIDE + 0x3Au) == 0x00020ea4), "gh0 fr5");
    check((get16(mem, H_ACID + 5u * H_GSTRIDE + 0x34u) == 0x0000 && get16(mem, H_ACID + 5u * H_GSTRIDE + 0x36u) == 0x0019), "gh0 bd5");
    check((mem[H_ACID + 5u * H_GSTRIDE + 0x19u] == 7), "gh0 id5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 0x2Cu) == 0x00002ddc && get32(mem, H_ACID + 5u * H_GSTRIDE + 0x30u) == 0x00002dd8), "gh0 t5");
    check((mem[H_ACID + 6u * H_GSTRIDE + 0x18u] == 1), "gh0 live6");
    check((mem[H_ACID + 6u * H_GSTRIDE + 0x1Bu] == 3), "gh0 kind6");
    check((get16(mem, H_ACID + 6u * H_GSTRIDE + 0x0Cu) == 0x0180), "gh0 x6");
    check((get16(mem, H_ACID + 6u * H_GSTRIDE + 0x10u) == 0x0140), "gh0 y6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE) == 0xfff80000), "gh0 v0_6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 4u) == 0x00000000), "gh0 v1_6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 0x14u) == 0x00000000), "gh0 gnd6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 0x28u) == 0x0048ff34), "gh0 pk6");
    check((mem[H_ACID + 6u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 6u * H_GSTRIDE + 0x25u] == 2), "gh0 m6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 0x3Eu) == 0x00020f24 && get32(mem, H_ACID + 6u * H_GSTRIDE + 0x3Au) == 0x00020f24), "gh0 fr6");
    check((get16(mem, H_ACID + 6u * H_GSTRIDE + 0x34u) == 0x0000 && get16(mem, H_ACID + 6u * H_GSTRIDE + 0x36u) == 0x0019), "gh0 bd6");
    check((mem[H_ACID + 6u * H_GSTRIDE + 0x19u] == 7), "gh0 id6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 0x2Cu) == 0x00002dd4 && get32(mem, H_ACID + 6u * H_GSTRIDE + 0x30u) == 0x00002dd0), "gh0 t6");
    check((get16(mem, H_PUB + 0x10u) == 0x0190 && get16(mem, H_PUB + 0x12u) == 0x0158), "gh0 g690");
    check((get16(mem, H_PUB + 0x16u) == 0x0032 && get16(mem, H_PUB + 0x18u) == 0x002b && get16(mem, H_PUB + 0x1Eu) == 0x0000 && get16(mem, H_PUB + 0x20u) == 0x0000 && get16(mem, H_PUB + 0x22u) == 0x0001), "gh0 fold");
    check((get16(mem, H_RAND) == 0x1234u), "gh0 seed");
    check((mem[A_SPAWN] == 0x0E && mem[A_SPAWN + 1u] == 7), "gh0 sp0");
    check((mem[A_SPAWN + 0x0Eu] == 0x0E && mem[A_SPAWN + 0x0Eu + 1u] == 7), "gh0 sp1");
    /* Index order. $18E6C splices each new record at the first
     * queued entry whose box is NOT strictly before the new
     * one; this fixture leaves the spawn records' boxes zeroed,
     * so every comparison answers "strictly before" and each
     * record appends at the end.
     *
     * This flipped from 1, 0 when sis_boxover was fixed to read
     * both boxes at +2 as $1A80A does - before that it read a
     * record's flavour and index BYTES as the box's first word.
     * See tests/phosphor/diff_18e6c.rhai. */
    check((mem[A_QTAB] == 0 && mem[A_QTAB + 1u] == 1), "gh0 queue");
    check((get16(mem, E1C28) == 0 && get16(mem, E1C28 + 0x10u) == 0), "gh0 out");

    base17346(&t);
    stage17346random();
    sis_17346(0x25, 0x24, &t);
    /* gh1: 1 sweep clear */
    check((mem[H_ACID + 0u * H_GSTRIDE + 0x18u] == 0), "gh1 live0");
    check((mem[H_ACID + 0u * H_GSTRIDE + 0x1Bu] == 0), "gh1 kind0");
    check((get16(mem, H_ACID + 0u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh1 x0");
    check((get16(mem, H_ACID + 0u * H_GSTRIDE + 0x10u) == 0x0000), "gh1 y0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE) == 0x00000000), "gh1 v0_0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 4u) == 0x00000000), "gh1 v1_0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 0x14u) == 0x00000000), "gh1 gnd0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 0x28u) == 0x00000000), "gh1 pk0");
    check((mem[H_ACID + 0u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 0u * H_GSTRIDE + 0x25u] == 0), "gh1 m0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 0u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh1 fr0");
    check((get16(mem, H_ACID + 0u * H_GSTRIDE + 0x34u) == 0x0025 && get16(mem, H_ACID + 0u * H_GSTRIDE + 0x36u) == 0x0000), "gh1 bd0");
    check((mem[H_ACID + 0u * H_GSTRIDE + 0x19u] == 65), "gh1 id0");
    check((get32(mem, H_ACID + 0u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 0u * H_GSTRIDE + 0x30u) == 0x00ff0000), "gh1 t0");
    check((mem[H_ACID + 1u * H_GSTRIDE + 0x18u] == 1), "gh1 live1");
    check((mem[H_ACID + 1u * H_GSTRIDE + 0x1Bu] == 0), "gh1 kind1");
    check((get16(mem, H_ACID + 1u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh1 x1");
    check((get16(mem, H_ACID + 1u * H_GSTRIDE + 0x10u) == 0x0000), "gh1 y1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE) == 0x00000000), "gh1 v0_1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 4u) == 0x00000000), "gh1 v1_1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 0x14u) == 0x00000000), "gh1 gnd1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 0x28u) == 0x00000000), "gh1 pk1");
    check((mem[H_ACID + 1u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 1u * H_GSTRIDE + 0x25u] == 0), "gh1 m1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 1u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh1 fr1");
    check((get16(mem, H_ACID + 1u * H_GSTRIDE + 0x34u) == 0x0020 && get16(mem, H_ACID + 1u * H_GSTRIDE + 0x36u) == 0x0000), "gh1 bd1");
    check((mem[H_ACID + 1u * H_GSTRIDE + 0x19u] == 66), "gh1 id1");
    check((get32(mem, H_ACID + 1u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 1u * H_GSTRIDE + 0x30u) == 0x00ff0000), "gh1 t1");
    check((mem[H_ACID + 2u * H_GSTRIDE + 0x18u] == 0), "gh1 live2");
    check((mem[H_ACID + 2u * H_GSTRIDE + 0x1Bu] == 0), "gh1 kind2");
    check((get16(mem, H_ACID + 2u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh1 x2");
    check((get16(mem, H_ACID + 2u * H_GSTRIDE + 0x10u) == 0x0000), "gh1 y2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE) == 0x00000000), "gh1 v0_2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 4u) == 0x00000000), "gh1 v1_2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 0x14u) == 0x00000000), "gh1 gnd2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 0x28u) == 0x00000000), "gh1 pk2");
    check((mem[H_ACID + 2u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 2u * H_GSTRIDE + 0x25u] == 0), "gh1 m2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 2u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh1 fr2");
    check((get16(mem, H_ACID + 2u * H_GSTRIDE + 0x34u) == 0x0000 && get16(mem, H_ACID + 2u * H_GSTRIDE + 0x36u) == 0x0000), "gh1 bd2");
    check((mem[H_ACID + 2u * H_GSTRIDE + 0x19u] == 7), "gh1 id2");
    check((get32(mem, H_ACID + 2u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 2u * H_GSTRIDE + 0x30u) == 0x00000000), "gh1 t2");
    check((mem[H_ACID + 3u * H_GSTRIDE + 0x18u] == 0), "gh1 live3");
    check((mem[H_ACID + 3u * H_GSTRIDE + 0x1Bu] == 0), "gh1 kind3");
    check((get16(mem, H_ACID + 3u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh1 x3");
    check((get16(mem, H_ACID + 3u * H_GSTRIDE + 0x10u) == 0x0000), "gh1 y3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE) == 0x00000000), "gh1 v0_3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 4u) == 0x00000000), "gh1 v1_3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 0x14u) == 0x00000000), "gh1 gnd3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 0x28u) == 0x00000000), "gh1 pk3");
    check((mem[H_ACID + 3u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 3u * H_GSTRIDE + 0x25u] == 0), "gh1 m3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 3u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh1 fr3");
    check((get16(mem, H_ACID + 3u * H_GSTRIDE + 0x34u) == 0x0000 && get16(mem, H_ACID + 3u * H_GSTRIDE + 0x36u) == 0x0000), "gh1 bd3");
    check((mem[H_ACID + 3u * H_GSTRIDE + 0x19u] == 7), "gh1 id3");
    check((get32(mem, H_ACID + 3u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 3u * H_GSTRIDE + 0x30u) == 0x00000000), "gh1 t3");
    check((mem[H_ACID + 4u * H_GSTRIDE + 0x18u] == 0), "gh1 live4");
    check((mem[H_ACID + 4u * H_GSTRIDE + 0x1Bu] == 0), "gh1 kind4");
    check((get16(mem, H_ACID + 4u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh1 x4");
    check((get16(mem, H_ACID + 4u * H_GSTRIDE + 0x10u) == 0x0000), "gh1 y4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE) == 0x00000000), "gh1 v0_4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 4u) == 0x00000000), "gh1 v1_4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 0x14u) == 0x00000000), "gh1 gnd4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 0x28u) == 0x00000000), "gh1 pk4");
    check((mem[H_ACID + 4u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 4u * H_GSTRIDE + 0x25u] == 0), "gh1 m4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 4u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh1 fr4");
    check((get16(mem, H_ACID + 4u * H_GSTRIDE + 0x34u) == 0x0000 && get16(mem, H_ACID + 4u * H_GSTRIDE + 0x36u) == 0x0000), "gh1 bd4");
    check((mem[H_ACID + 4u * H_GSTRIDE + 0x19u] == 7), "gh1 id4");
    check((get32(mem, H_ACID + 4u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 4u * H_GSTRIDE + 0x30u) == 0x00000000), "gh1 t4");
    check((mem[H_ACID + 5u * H_GSTRIDE + 0x18u] == 0), "gh1 live5");
    check((mem[H_ACID + 5u * H_GSTRIDE + 0x1Bu] == 0), "gh1 kind5");
    check((get16(mem, H_ACID + 5u * H_GSTRIDE + 0x0Cu) == 0x0000), "gh1 x5");
    check((get16(mem, H_ACID + 5u * H_GSTRIDE + 0x10u) == 0x0000), "gh1 y5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE) == 0x00000000), "gh1 v0_5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 4u) == 0x00000000), "gh1 v1_5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 0x14u) == 0x00000000), "gh1 gnd5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 0x28u) == 0x00000000), "gh1 pk5");
    check((mem[H_ACID + 5u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 5u * H_GSTRIDE + 0x25u] == 0), "gh1 m5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 0x3Eu) == 0x00000000 && get32(mem, H_ACID + 5u * H_GSTRIDE + 0x3Au) == 0x00000000), "gh1 fr5");
    check((get16(mem, H_ACID + 5u * H_GSTRIDE + 0x34u) == 0x0000 && get16(mem, H_ACID + 5u * H_GSTRIDE + 0x36u) == 0x0000), "gh1 bd5");
    check((mem[H_ACID + 5u * H_GSTRIDE + 0x19u] == 7), "gh1 id5");
    check((get32(mem, H_ACID + 5u * H_GSTRIDE + 0x2Cu) == 0x00000000 && get32(mem, H_ACID + 5u * H_GSTRIDE + 0x30u) == 0x00000000), "gh1 t5");
    check((mem[H_ACID + 6u * H_GSTRIDE + 0x18u] == 1), "gh1 live6");
    check((mem[H_ACID + 6u * H_GSTRIDE + 0x1Bu] == 5), "gh1 kind6");
    check((get16(mem, H_ACID + 6u * H_GSTRIDE + 0x0Cu) == 0x01e8), "gh1 x6");
    check((get16(mem, H_ACID + 6u * H_GSTRIDE + 0x10u) == 0x01d8), "gh1 y6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE) == 0xfff80000), "gh1 v0_6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 4u) == 0x00000000), "gh1 v1_6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 0x14u) == 0x00000000), "gh1 gnd6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 0x28u) == 0x0078feb4), "gh1 pk6");
    check((mem[H_ACID + 6u * H_GSTRIDE + 0x24u] == 0 && mem[H_ACID + 6u * H_GSTRIDE + 0x25u] == 2), "gh1 m6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 0x3Eu) == 0x00020f24 && get32(mem, H_ACID + 6u * H_GSTRIDE + 0x3Au) == 0x00020f24), "gh1 fr6");
    check((get16(mem, H_ACID + 6u * H_GSTRIDE + 0x34u) == 0x000e && get16(mem, H_ACID + 6u * H_GSTRIDE + 0x36u) == 0x0024), "gh1 bd6");
    check((mem[H_ACID + 6u * H_GSTRIDE + 0x19u] == 7), "gh1 id6");
    check((get32(mem, H_ACID + 6u * H_GSTRIDE + 0x2Cu) == 0x00002de4 && get32(mem, H_ACID + 6u * H_GSTRIDE + 0x30u) == 0x00002de0), "gh1 t6");
    check((get16(mem, H_PUB + 0x10u) == 0x01e8 && get16(mem, H_PUB + 0x12u) == 0x01d8), "gh1 g690");
    check((get16(mem, H_PUB + 0x16u) == 0x003d && get16(mem, H_PUB + 0x18u) == 0x003b && get16(mem, H_PUB + 0x1Eu) == 0x0000 && get16(mem, H_PUB + 0x20u) == 0x0000 && get16(mem, H_PUB + 0x22u) == 0x0001), "gh1 fold");
    check((get16(mem, H_RAND) == 0x48D1u), "gh1 seed");
    check((mem[A_SPAWN] == 0x0E && mem[A_SPAWN + 1u] == 7), "gh1 sp0");
    check((mem[A_SPAWN + 0x0Eu] == 0 && mem[A_SPAWN + 0x0Eu + 1u] == 0), "gh1 sp1");
    check((mem[A_QTAB] == 0 && mem[A_QTAB + 1u] == 255), "gh1 queue");
    check((get16(mem, E1C28) == 0 && get16(mem, E1C28 + 0x10u) == 0), "gh1 out");
}

int main(void)
{
    /* The image has to reach the real addresses, not a fixture
     * window: sis_1778e publishes the display pair at $400690
     * absolutely, the $1CC62 closure reads the height words inside
     * sis_cells, and $1CABA indexes the playfield at $A00000.
     * Demand-paged, so the untouched middle costs address space
     * rather than memory, and fresh() now clears the whole thing - see
     * the note there for why a hand-kept list was worse. */
    mem = calloc(IMAGE_BYTES, 1u);
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = mem;
    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    v_prox();
    v_spawn();
    v_setup();
    v_anim();
    v_anim_wild();
    v_anim_kill();
    v_step_counter();
    v_step_frame9();
    v_step_replant();
    v_step_death();
    v_step_other();
    v_find_back();
    v_caba();
    v_publish();
    v_scroll();
    v_wind_ground();
    v_scatter();
    v_acid17346();
    if (failures == 0)
        printf("all respawn checks passed\n");
    free(mem);
    return failures != 0;
}
