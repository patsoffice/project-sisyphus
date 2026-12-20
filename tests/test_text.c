/* Host tests for src/text.c: the $1365C class transition
 * engine and the $18A1E text position packer. Fixture layout
 * matches /tmp/text_model.py, and every expected value below
 * is a model vector from that file. Sound ids are observed
 * through the latch byte, reset to $FF before each run. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "membus.h"   /* sis_host_image, the base SIS_AT adds on a host */
#include "memmap.h"
#include "text.h"

#define SLOT 0x100u
#define TAB 0x1000u
#define RECB 0x1100u
#define S696 0x1200u
#define S698 0x1202u
#define S69A 0x1204u
#define S69C 0x1206u
#define ATTR 0x1208u
#define VEL0 0x1300u
#define VEL1 0x1310u
#define SNDT 0x1320u
#define QCUR 0x1340u
#define QBUF 0x1350u
#define QCAPV 0x136Fu
/* THE REAL CELLS, for the reason the sis_textpos block below gives:
 * sis_award dropped `mem` and its three address arguments, so the two
 * tables are $285B0's own immediates and the flag is sis_accum's. A
 * fixture staging at $1370/$1380/$13B0 could not have caught a wrong
 * table address, which is exactly what moving them is for. All three
 * sit below sis_hudrec, so IMGSZ already spans them. */
#define ACC SIS_SCORE_REQUEST_ADDR
#define AWT SIS_AWARDDELTA_ADDR
#define AWL SIS_AWARDLONG_ADDR
#define TPREC 0x1400u
/* THE REAL CELLS, because sis_textpos takes no context: all three are
 * instruction literals inside $18A1E and the port reads them from the
 * map. These were host-local $1420/$1422/$1424; IMGSZ already spans
 * $40097E, so nothing had to grow. */
#define G690 (SIS_DISPBLOCK_ADDR + 0x26u)
#define G692 (SIS_DISPBLOCK_ADDR + 0x28u)
#define H97E SIS_H97E_ADDR
#define STAB2 0x1500u
#define SCRB2 0x1520u
#define SCRD2 0x1540u
#define LVL 0x1560u
#define NSL 0x1562u
/* DIS is a WORD: $158B0 tests both bytes, so the latch cannot be
 * DIS+1 - an id written there reads back as "disabled". */
#define DIS 0x70u
#define LATCH 0x78u
#define ROM0 0x600u
/* sis_recctl's cells, AT THEIR REAL ADDRESSES: the routine reads them
 * out of the map now rather than off a context. Past the region the
 * per-case clear covers, so they are cleared by name. */
#define TREQ (SIS_PUBREQ_CELLS_ADDR + 4u)
#define TRECC SIS_RECCOUNT_ADDR
#define TRECT SIS_IDMAP_ADDR
#define TRECQ SIS_DLIST_ADDR
#define RSTATE 0xA00u
#define RFLAGS 0xA02u
#define RTIMER 0xA04u
#define RREC 0xB00u
#define RSTAB 0xE00u

/* The region fresh() clears. The IMAGE is larger, because sis_recctl's
 * cells live out past work RAM; clearing all of that per case would
 * touch pages the calloc leaves alone on purpose. */
#define MEMSZ 0x2000u
/* PAST sis_hudrec'S END, because the text walk reaches it at its real
 * address now: $40098C + 24 lands on $4009A4, where the map says the
 * marble records begin. The old bound was SIS_PUBREQ_CELLS_ADDR + $20,
 * which stops at $400990 - inside the first HUD record, which ASan
 * caught the moment the fixture staged there. */
#define IMGSZ (SIS_HUDREC_ADDR + SIS_HUDREC_LEN + 0x10u)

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

static void wrec(uint32_t addr, uint8_t b0, uint8_t b1, uint8_t lim,
                 uint8_t ca, uint8_t cb)
{
    mem[addr] = b0;
    mem[addr + 1] = b1;
    mem[addr + 2] = lim;
    mem[addr + 3] = ca;
    mem[addr + 4] = cb;
    mem[addr + 5] = 0;
}

static void base_loop(struct sis_script *l)
{
    memset(l, 0, sizeof *l);
    l->dis = DIS;
    l->latch = LATCH;
    l->rom0 = ROM0;
    l->base = RECB;
    l->nslots = NSL;
    l->stab = STAB2;
    /* rec.req/cnt/q/t1 were wired here; sis_recctl reads all four out
     * of the map, so the fixture stages them instead of naming them. */
}

static void base_text(struct sis_text *t)
{
    memset(t, 0, sizeof *t);
    t->state = RSTATE;
    t->s696 = S696;
    t->s698 = S698;
    t->s69a = S69A;
    t->s69c = S69C;
    t->attr = ATTR;
    t->tab = TAB;
    t->vel0 = VEL0;
    t->vel1 = VEL1;
    t->sndtab = SNDT;
    t->qcur = QCUR;
    t->qcapv = QCAPV;
    t->acc = ACC;
    t->awt = AWT;
    t->awl = AWL;
    t->rec = RREC;
    t->stab2 = STAB2;
    t->scr0b2 = SCRB2;
    t->scr0d2 = SCRD2;
    base_loop(&t->loop);
    t->req.state = RSTATE;
    t->req.flags = RFLAGS;
    t->req.timer = RTIMER;
    t->req.rec = RREC;
    t->req.rstab = RSTAB;
    t->req.scr0b = SCRB2;
    t->req.scr0d = SCRD2;
    base_loop(&t->req.script);
    t->req.sp3.lvl = LVL;
}

static void fresh(void)
{
    memset(mem, 0, MEMSZ);
    /* The sis_recctl cells sit past MEMSZ at their real addresses. */
    /* AND SO DO sis_textpos's THREE, since it stopped taking them as a
     * context. Without clearing them here, "e0 pack" leaves $400690
     * holding $0100 and the guard vector that follows reads it back -
     * "e1 skip" asserts the early return wrote NOTHING, so a stale
     * cell from the previous vector fails it. */
    memset(mem + G690, 0, 4);
    memset(mem + H97E, 0, 2);
    memset(mem + TREQ, 0, 8);
    memset(mem + TRECT, 0, 8);
    mem[TRECC] = 0;
    mem[TRECQ] = 0;
    mem[LATCH] = 0xFF;
}

/* Text position packer and its guard. */
/* The text position walk: the five cases diff_189e2.rhai runs
 * on the board, same order and same numbers. $18A1E publishes
 * the record's first two words to G690 and G692 only when the
 * +0x0A byte is not $FF, so poisoning those two cells says
 * whether a call happened, and the LAST call winning is what
 * pins the stride and the count together. */
/* THE REAL CELLS, because sis_189e2 lost its context: the three it
 * carried are the level word, sis_hudrec and the slot count, all of
 * which the ROM holds as immediates. These were $1800, $1820 and $1860
 * while the fixture could choose them. */
#define WGATE SIS_LEVEL_ADDR
#define WRECS SIS_HUDREC_ADDR
#define WCNT SIS_NSLOTS_ADDR

static void w_stage(void)
{
    unsigned int k;

    fresh();
    /* TWO RECORDS, WHICH IS HOW MANY THERE ARE. sis_hudrec is 24 bytes
     * on a $0C stride and the map says $4009A4 - the byte after it - is
     * where the marble records begin, so a third record would be
     * staging a layout the machine cannot have. The walk's own bound is
     * sis_nslots, which holds 1 or 2. */
    for (k = 0; k < SIS_HUDREC_LEN / 0x0Cu; k++) {
        uint32_t r = WRECS + k * 0x0Cu;

        put16(mem, r, (uint16_t)(0x1100u + k));
        put16(mem, r + 2u, (uint16_t)(0x2200u + k));
        mem[r + 0x0Au] = 0;
    }
    put16(mem, G690, 0x5A5A);
    put16(mem, G692, 0x5A5A);
}

static void v_walk189e2(void)
{
    /* j0: a nonzero gate walks nothing. */
    w_stage();
    put16(mem, WGATE, 4);
    put16(mem, WCNT, 2);
    sis_189e2();
    check(get16(mem, G690) == 0x5A5A, "189e2 a nonzero gate walks nothing");

    /* j1: a count of 0 walks nothing either. */
    w_stage();
    put16(mem, WGATE, 0);
    put16(mem, WCNT, 0);
    sis_189e2();
    check(get16(mem, G690) == 0x5A5A, "189e2 a count of 0 walks nothing");

    /* j2: one record publishes its two words. */
    w_stage();
    put16(mem, WGATE, 0);
    put16(mem, WCNT, 1);
    sis_189e2();
    check(get16(mem, G690) == 0x1100, "189e2 record 0 published");
    check(get16(mem, G692) == 0x2200, "189e2 record 0 second word");

    /* j3: BOTH records, and the last one wins - which is what proves
     * the walk advances at all. Two rather than three because two is
     * how many sis_hudrec holds; the count word itself only ever holds
     * 1 or 2. */
    w_stage();
    put16(mem, WGATE, 0);
    put16(mem, WCNT, 2);
    sis_189e2();
    check(get16(mem, G690) == 0x1101, "189e2 the second record wins");
    check(get16(mem, G692) == 0x2201, "189e2 its second word too");

    /* j4: $18A1E's own gate, so j2 cannot be read as "any call
     * publishes". */
    w_stage();
    put16(mem, WGATE, 0);
    put16(mem, WCNT, 1);
    mem[WRECS + 0x0Au] = 0xFF;
    sis_189e2();
    check(get16(mem, G690) == 0x5A5A,
          "189e2 a skipped record publishes nothing");
}

/* The isometric pack: the five cases diff_18972.rhai runs on
 * the board. Three observables each, the two scaled cells and
 * the packed long. */
#define IREC 0x1900u

/* No context to stage: struct sis_18972 is gone and the routine reaches
 * the display pair and the height word absolutely. G690, G692 and H97E
 * above are already the real cells, so the staging below is unchanged. */
static void i_stage(int x, int y, uint16_t d, uint16_t depth)
{
    fresh();
    memset(mem + IREC, 0, 0x14);
    mem[IREC + 4u] = (uint8_t)x;
    mem[IREC + 5u] = (uint8_t)y;
    put16(mem, IREC + 6u, d);
    put16(mem, H97E, depth);
    put32(mem, IREC + 0x0Cu, 0x5A5A5A5Au);
}

static void v_iso18972(void)
{
    /* j0: 1 and 2 scale to 8 and $10. */
    i_stage(1, 2, 0, 0);
    sis_18972((struct sis_row_rec *)(mem + IREC));
    check(get16(mem, G690) == 8, "18972 x scales by 8");
    check(get16(mem, G692) == 0x10, "18972 y scales by 8");
    check(get32(mem, IREC + 0x0Cu) == 0x00900048ul, "18972 the packed point");

    /* j1: a negative x sign-extends rather than zero-extends. */
    i_stage(-1, 0, 0, 0);
    sis_18972((struct sis_row_rec *)(mem + IREC));
    check(get16(mem, G690) == 0xFFF8u, "18972 x sign-extends");
    check(get32(mem, IREC + 0x0Cu) == 0x00900058ul, "18972 negative x packs");

    /* j2: the depth word and the record's +6 both count. */
    i_stage(1, 2, 0x10, 0x100);
    sis_18972((struct sis_row_rec *)(mem + IREC));
    check(get32(mem, IREC + 0x0Cu) == 0x00900158ul,
          "18972 depth and +6 both count");

    /* j3: both axes negative, so the halved sum must shift
     * arithmetically. */
    i_stage(-1, -1, 0, 0);
    sis_18972((struct sis_row_rec *)(mem + IREC));
    check(get32(mem, IREC + 0x0Cu) == 0x0088005Cul,
          "18972 the sum shifts signed");

    /* j4: a negative low word is masked rather than borrowing. */
    i_stage(1, 2, 0xFF00u, 0);
    sis_18972((struct sis_row_rec *)(mem + IREC));
    check(get32(mem, IREC + 0x0Cu) == 0x0090FF48ul,
          "18972 the low word is masked");
}

static void v_pos(void)
{
    fresh();
    put16(mem, TPREC, 0x0100);
    put16(mem, TPREC + 2, 0x0200);
    put16(mem, TPREC + 4, 0x0030);
    mem[TPREC + 10] = 0;
    put16(mem, H97E, 0x0040);
    sis_textpos((struct sis_hud_rec *)SIS_AT(TPREC));
    check(get16(mem, G690) == 0x0100u, "e0 g0");
    check(get16(mem, G692) == 0x0200u, "e0 g2");
    check(get32(mem, TPREC + 6) == 0x0188FF44u, "e0 pack");

    fresh();
    put16(mem, TPREC, 0x0100);
    mem[TPREC + 10] = 0xFF;
    sis_textpos((struct sis_hud_rec *)SIS_AT(TPREC));
    check(get16(mem, G690) == 0 && get32(mem, TPREC + 6) == 0,
          "e1 skip");
}

/* Scroll pairs unchanged: early return. */
static void v_nochange(void)
{
    struct sis_text t;

    fresh();
    base_text(&t);
    put16(mem, S696, 5);
    put16(mem, S698, 7);
    put16(mem, S69A, 5);
    put16(mem, S69C, 7);
    mem[SLOT + 0x1B] = 3;
    sis_text(mem, SLOT, &t);
    check(mem[SLOT + 0x1B] == 3, "t0 cls");
    check(mem[LATCH] == 0xFF, "t0 quiet");
}

/* Transition to -1 with the attrition path. */
static void v_attr(void)
{
    struct sis_text t;

    fresh();
    base_text(&t);
    put16(mem, RSTATE, 3);
    put16(mem, S696, 1);
    put16(mem, S698, 2);
    put16(mem, S69A, 5);
    put16(mem, S69C, 9);
    mem[ATTR] = 0xFF;
    mem[SLOT + 0x1B] = 5;
    mem[SLOT + 0x19] = 7;
    mem[SLOT + 0x18] = 0;
    put32(mem, TAB + 12, RECB);
    wrec(RECB, 5, 7, 10, 0xFF, 9);
    wrec(RECB + 6, 0, 0, 0, 0xFF, 0xFF);
    mem[VEL0 + 3] = 0x00;
    mem[VEL1 + 3] = 0x02;
    put32(mem, SNDT + 7 * 4u, 0x18);
    put32(mem, QCUR, QBUF);
    put16(mem, AWT + 18, 0x0044);
    put32(mem, AWL + 36, 0xABCD1234u);
    sis_text(mem, SLOT, &t);
    check(mem[SLOT + 0x1B] == 0xFF, "t1 cls");
    check(mem[ATTR] == 7, "t1 attr");
    check(mem[QBUF] == 13 && get32(mem, QCUR) == QBUF + 1u, "t1 q");
    check(get32(mem, SLOT + 0xBC) == 0x44u, "t1 acc");
    check(mem[ACC] == 0x80, "t1 accf");
    check(get32(mem, SLOT + 0xD4) == 0xABCD1234u, "t1 awl");
    check(mem[SLOT + 0x6D] == 0 && mem[SLOT + 0x6E] == 0xFF,
          "t1 6d");
    check(mem[SLOT + 0x1A] == 6, "t1 mode");
    check(get32(mem, SLOT + 0x00) == 0x00000000u, "t1 v0");
    check(get32(mem, SLOT + 0x04) == 0x00020000u, "t1 v4");
    check(mem[SLOT + 0x57] == 0x1E, "t1 s57");
    check(mem[LATCH] == 0x18, "t1 last");
}

/* State-0 attrition parks zero velocity for saved 3. */
static void v_attr0(void)
{
    struct sis_text t;

    fresh();
    base_text(&t);
    put16(mem, RSTATE, 0);
    put16(mem, S696, 1);
    put16(mem, S698, 2);
    put16(mem, S69A, 5);
    put16(mem, S69C, 9);
    mem[ATTR] = 0xFF;
    mem[SLOT + 0x1B] = 3;
    mem[SLOT + 0x19] = 7;
    mem[SLOT + 0x18] = 0;
    put32(mem, TAB, RECB);
    wrec(RECB, 5, 7, 10, 0xFF, 9);
    wrec(RECB + 6, 0, 0, 0, 0xFF, 0xFF);
    put32(mem, SNDT + 7 * 4u, 0x18);
    put32(mem, QCUR, QBUF);
    put16(mem, AWT + 6, 0x0011);
    put32(mem, AWL + 12, 0x12340000u);
    sis_text(mem, SLOT, &t);
    check(get32(mem, SLOT + 0x00) == 0, "t7 v0");
    check(get32(mem, SLOT + 0x04) == 0, "t7 v4");
    check(mem[QBUF] == 11, "t7 q");
    check(get32(mem, SLOT + 0xD4) == 0x12340000u, "t7 awl");
    check(mem[LATCH] == 0x18, "t7 last");
}

/* Class-4 loop with record control and a script run. */
static void v_loop4(void)
{
    struct sis_text t;

    fresh();
    base_text(&t);
    put16(mem, RSTATE, 3);
    put16(mem, S696, 1);
    put16(mem, S698, 2);
    put16(mem, S69A, 5);
    put16(mem, S69C, 9);
    mem[SLOT + 0x1B] = 9;
    put32(mem, TAB + 12, RECB);
    wrec(RECB, 5, 7, 10, 4, 9);
    wrec(RECB + 6, 0, 0, 0, 0xFF, 0xFF);
    mem[RREC + 0x18] = 1;
    mem[RREC + 0x1A] = 4;
    mem[RREC + 0x1B] = 0x20;
    put32(mem, TREQ, RREC);
    mem[RREC + 0x56 + 0x18] = 1;
    mem[RREC + 0x56 + 0x1A] = 2;
    mem[RREC + 0x56 + 0x1B] = 0x20;
    mem[RREC + 0x56 + 0x1F] = 0x0B;
    put16(mem, SCRB2, 0x03);
    put16(mem, SCRB2 + 2, 0xC0DE);
    put32(mem, STAB2 + 8, 0x55);
    sis_text(mem, SLOT, &t);
    check(mem[SLOT + 0x1B] == 4, "t2 cls");
    check(get32(mem, TREQ) == 0 && get32(mem, TREQ + 4) == 0,
          "t2 reqz");
    check(get32(mem, RREC + 0x56 + 0x36) == SCRB2 + 4u,
          "t2 recend");
    check(get16(mem, RREC + 0x56 + 0x1C) == 0xC0DEu, "t2 rec1c");
    check(mem[LATCH] == 0x55, "t2 last");
}

/* Transition to the saved class: no requester. */
static void v_same(void)
{
    struct sis_text t;

    fresh();
    base_text(&t);
    put16(mem, RSTATE, 3);
    put16(mem, S696, 1);
    put16(mem, S698, 2);
    put16(mem, S69A, 5);
    put16(mem, S69C, 9);
    mem[SLOT + 0x1B] = 5;
    put32(mem, TAB + 12, RECB);
    wrec(RECB, 5, 7, 10, 5, 9);
    wrec(RECB + 6, 0, 0, 0, 0xFF, 0xFF);
    sis_text(mem, SLOT, &t);
    check(mem[SLOT + 0x1B] == 5, "t3 cls");
    check(mem[LATCH] == 0xFF && mem[RFLAGS] == 0, "t3 quiet");
}

/* No transition walks off the end. */
static void v_walkoff(void)
{
    struct sis_text t;

    fresh();
    base_text(&t);
    put16(mem, RSTATE, 3);
    put16(mem, S696, 1);
    put16(mem, S698, 2);
    put16(mem, S69A, 3);
    put16(mem, S69C, 4);
    mem[SLOT + 0x1B] = 5;
    put32(mem, TAB + 12, RECB);
    wrec(RECB, 5, 7, 10, 5, 9);
    wrec(RECB + 6, 0, 0, 0, 0xFF, 0xFF);
    sis_text(mem, SLOT, &t);
    check(mem[SLOT + 0x1B] == 5, "t4 cls");
    check(mem[LATCH] == 0xFF, "t4 quiet");
}

/* Negative first byte with real table bytes. */
static void v_neg(void)
{
    struct sis_text t;

    fresh();
    base_text(&t);
    put16(mem, RSTATE, 3);
    put16(mem, S696, 0);
    put16(mem, S698, 60);
    put16(mem, S69A, 1);
    put16(mem, S69C, 61);
    mem[SLOT + 0x1B] = 5;
    put32(mem, TAB + 12, RECB);
    wrec(RECB, 0xD5, 0x3C, 0x36, 0, 1);
    wrec(RECB + 6, 0, 0, 0, 0xFF, 0xFF);
    sis_text(mem, SLOT, &t);
    check(mem[SLOT + 0x1B] == 5, "t5 cls");
    check(mem[LATCH] == 0xFF, "t5 quiet");
}

/* Negative first byte takes class [3], tail sounds $12. */
static void v_neg3(void)
{
    struct sis_text t;

    fresh();
    base_text(&t);
    put16(mem, RSTATE, 3);
    put16(mem, S696, 1);
    put16(mem, S698, 2);
    put16(mem, S69A, 7);
    put16(mem, S69C, 9);
    mem[SLOT + 0x1B] = 5;
    put32(mem, TAB + 12, RECB);
    wrec(RECB, 0xFB, 9, 10, 6, 9);
    wrec(RECB + 6, 0, 0, 0, 0xFF, 0xFF);
    sis_text(mem, SLOT, &t);
    check(mem[SLOT + 0x1B] == 6, "t6 cls");
    check(mem[LATCH] == 0x12, "t6 last");
    check(mem[RFLAGS] == 2, "t6 flag");
    check(get16(mem, RTIMER) == 0x003Cu, "t6 timer");
}

int main(void)
{
    mem = calloc(IMGSZ, 1u);
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = mem;
    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    v_pos();
    v_nochange();
    v_attr();
    v_attr0();
    v_loop4();
    v_same();
    v_walkoff();
    v_neg();
    v_neg3();
    v_walk189e2();
    v_iso18972();
    if (failures == 0)
        printf("all text checks passed\n");
    free(mem);
    return failures != 0;
}
