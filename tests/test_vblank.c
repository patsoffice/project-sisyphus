/* Host tests for src/vblank.c, the per-player animation publishers
 * $26BEE and $26C78.
 *
 * Every expectation here was first pinned on the board by
 * tests/phosphor/diff_26bee.rhai. The two routines are near-twins,
 * so most assertions come in pairs: the same staging run through
 * both, with different answers expected.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boot.h"

/* Declared rather than included: this file defines its own rd_w/wr_w
   helpers, which is why it has never included membus.h, and the two
   sets of names collide. All it needs is the base SIS_AT adds. */
extern uint8_t *sis_host_image;
#include "memmap.h"
#include "sysctl.h"
#include "vblank.h"

/* $28D02's seam window needs a base, a shadow $1000 on and a wrap
 * span above that; $28788's builder tables are indexed by record
 * id and need room behind them rather than just an address.
 *
 * Heap image: an out-of-range offset meets an ASan redzone and
 * aborts instead of landing in .bss padding. calloc keeps the
 * old zeroed-array start state. */
static uint8_t *mem;
static int failures;

#define V_REC 0x0000u
#define V_NPLAY 0x0300u
#define V_TLO 0x0400u
#define V_THI 0x0500u
#define V_OLO 0x0600u
#define V_OHI 0x0602u

/* $26BEE's pair and $26C78's pair differ only in which tables and
 * cells they name, so one context serves both here; the routines
 * themselves carry the offsets, shifts and bounds. */
static const struct sis_anim actx = {
    V_REC, V_NPLAY, V_TLO, V_THI, V_OLO, V_OHI
};

static void check(int ok, const char *label)
{
    if (ok) {
        printf("ok %s\n", label);
    } else {
        printf("FAIL %s\n", label);
        failures++;
    }
    (void)fflush(stdout);
}

static void wr_w(uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
}

static uint16_t rd_w(uint32_t off)
{
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
}

/* Fill both tables with a value that encodes its own offset, so an
 * assertion names the offset it expects rather than a magic word.
 * The fill starts below V_TLO because a sign-extended index reads
 * backwards from the table base. */
static void base(uint16_t n)
{
    uint32_t o;

    memset(mem, 0, 0x10000u);
    for (o = 0; o < 0x200u; o += 2u) {
        wr_w(V_TLO - 0x100u + o, (uint16_t)(0x1000u + o));
        wr_w(V_THI - 0x100u + o, (uint16_t)(0x2000u + o));
    }
    wr_w(V_NPLAY, n);
}

/* The word the table holds at a byte offset from its base, signed. */
static uint16_t tab_lo_at(int32_t off)
{
    return rd_w((uint32_t)((int32_t)V_TLO + off));
}

static void t_26bee(void)
{
    /* $FF is inactive. */
    base(1);
    mem[V_REC + 112u] = 0xFF;
    sis_26bee(&actx);
    check(mem[V_REC + 112u] == 0xFF, "26bee FF leaves the index");
    check(rd_w(V_OLO) == 0, "26bee FF publishes nothing");

    /* The +216 gate suppresses the arm. */
    base(1);
    mem[V_REC + 112u] = 4;
    mem[V_REC + 216u] = 1;
    sis_26bee(&actx);
    check(mem[V_REC + 112u] == 4, "26bee gate leaves the index");
    check(rd_w(V_OLO) == 0, "26bee gate publishes nothing");

    /* Shift by 2: index 4 lands on offset 2. */
    base(1);
    mem[V_REC + 112u] = 4;
    sis_26bee(&actx);
    check(rd_w(V_OLO) == tab_lo_at(2), "26bee index 4 reads offset 2");
    check(mem[V_REC + 112u] == 5, "26bee advances the index");

    /* Indices 4 to 7 share offset 2. */
    base(1);
    mem[V_REC + 112u] = 7;
    sis_26bee(&actx);
    check(rd_w(V_OLO) == tab_lo_at(2), "26bee index 7 still offset 2");

    /* The flag picks the second table and the second cell. */
    base(1);
    mem[V_REC + 112u] = 4;
    mem[V_REC + 25u] = 1;
    sis_26bee(&actx);
    check(rd_w(V_OHI) == rd_w(V_THI + 2u), "26bee flag picks the high pair");
    check(rd_w(V_OLO) == 0, "26bee flag leaves the low cell");

    /* 63 wraps, 62 does not. */
    base(1);
    mem[V_REC + 112u] = 63;
    sis_26bee(&actx);
    check(mem[V_REC + 112u] == 0, "26bee wraps at 63");

    base(1);
    mem[V_REC + 112u] = 62;
    sis_26bee(&actx);
    check(mem[V_REC + 112u] == 63, "26bee 62 goes to 63");

    /* Two players, 226 bytes apart. */
    base(2);
    mem[V_REC + 112u] = 4;
    mem[V_REC + SIS_ANIM_STRIDE + 112u] = 8;
    sis_26bee(&actx);
    check(mem[V_REC + 112u] == 5, "26bee player 0 advances");
    check(mem[V_REC + SIS_ANIM_STRIDE + 112u] == 9,
          "26bee player 1 advances");

    /* A count of zero does nothing at all. */
    base(0);
    mem[V_REC + 112u] = 4;
    sis_26bee(&actx);
    check(mem[V_REC + 112u] == 4, "26bee a count of 0 runs no arm");
}

static void t_26c78(void)
{
    base(1);
    mem[V_REC + 113u] = 0xFF;
    sis_26c78(&actx);
    check(mem[V_REC + 113u] == 0xFF, "26c78 FF leaves the index");

    /* No +216 gate here: the staging that stopped $26BEE must not
     * stop this one. */
    base(1);
    mem[V_REC + 113u] = 4;
    mem[V_REC + 216u] = 1;
    sis_26c78(&actx);
    check(mem[V_REC + 113u] == 5, "26c78 ignores the +216 gate");

    /* Shift by 1: index 4 lands on offset 4, not 2. */
    base(1);
    mem[V_REC + 113u] = 4;
    sis_26c78(&actx);
    check(rd_w(V_OLO) == tab_lo_at(4), "26c78 index 4 reads offset 4");

    base(1);
    mem[V_REC + 113u] = 5;
    sis_26c78(&actx);
    check(rd_w(V_OLO) == tab_lo_at(4), "26c78 index 5 shares offset 4");

    base(1);
    mem[V_REC + 113u] = 6;
    sis_26c78(&actx);
    check(rd_w(V_OLO) == tab_lo_at(6), "26c78 index 6 moves to offset 6");

    /* Bound 31, not 63. */
    base(1);
    mem[V_REC + 113u] = 31;
    sis_26c78(&actx);
    check(mem[V_REC + 113u] == 0, "26c78 wraps at 31");

    base(1);
    mem[V_REC + 113u] = 30;
    sis_26c78(&actx);
    check(mem[V_REC + 113u] == 31, "26c78 30 goes to 31");

    /* 63 is past this bound where it was the last index above. */
    base(1);
    mem[V_REC + 113u] = 63;
    sis_26c78(&actx);
    check(mem[V_REC + 113u] == 0, "26c78 wraps an index of 63 too");

    /* $80 sign-extends negative: it reads 128 bytes BELOW the table
     * and the signed wrap test never fires. */
    base(1);
    mem[V_REC + 113u] = 0x80;
    sis_26c78(&actx);
    check(rd_w(V_OLO) == tab_lo_at(-128),
          "26c78 index 80 reads below the table");
    check(mem[V_REC + 113u] == 0x81, "26c78 a negative index never wraps");
}

/* ---------------- $288F8, $2893C, $28C38 ---------------- */

#define V_TIMER 0x0700u
#define V_DIS 0x0702u
#define V_LATCH 0x0704u
/* THE REAL CELLS: sis_2893c, sis_1ac18 and sis_28468 lost their
 * contexts, so every one of these is the map's address and the
 * image below is sized to reach the two hardware ports. */
#define V_PORT SIS_IN_PORT
#define V_PREV SIS_IN_PREV
#define V_STATE SIS_IN_STATE
#define V_EDGES SIS_IN_EDGES
#define V_CREC 0x0720u

static const struct sis_sndpick sctx = {V_TIMER, V_DIS, V_LATCH};

/* $158AC drops the sound when its suppression word is non-zero, so
 * every vector here leaves V_DIS clear and reads the latch. */
static uint8_t pick(int16_t timer)
{
    memset(mem, 0, 0x10000u);
    wr_w(V_TIMER, (uint16_t)timer);
    sis_288f8(&sctx);
    return mem[V_LATCH];
}

static void t_288f8(void)
{
    check(pick(24) == 0x67, "288f8 timer 24 picks 67");
    check(pick(100) == 0x67, "288f8 a large timer picks 67");
    check(pick(23) == 0x65, "288f8 timer 23 picks 65");
    check(pick(12) == 0x65, "288f8 timer 12 picks 65");
    check(pick(11) == 0x61, "288f8 timer 11 picks 61");
    check(pick(0) == 0x61, "288f8 timer 0 picks 61");

    /* The comparison is signed, so a negative timer is below both
     * thresholds rather than above them. */
    check(pick(-1) == 0x61, "288f8 a negative timer picks 61");

    /* With the suppression word set, $158AC writes no latch. */
    memset(mem, 0, 0x10000u);
    wr_w(V_TIMER, 100);
    wr_w(V_DIS, 1);
    sis_288f8(&sctx);
    check(mem[V_LATCH] == 0, "288f8 suppressed writes no latch");
}

static void debounce(uint8_t port, uint8_t prev, uint8_t state,
                     uint8_t edges)
{
    memset(mem, 0, 0x10000u);
    mem[V_PORT] = port;
    mem[V_PREV] = prev;
    mem[V_STATE] = state;
    mem[V_EDGES] = edges;
    sis_2893c();
}

static void t_2893c(void)
{
    /* The two collapses that the board differential used to measure
     * the live input: both must answer the port value. */
    debounce(0x7F, 0x00, 0xFF, 0);
    check(mem[V_STATE] == 0x7F, "2893c prev 0 state FF collapses to the port");
    check(mem[V_PREV] == 0x7F, "2893c stores the new sample as prev");

    debounce(0x7F, 0xFF, 0x00, 0);
    check(mem[V_STATE] == 0x7F, "2893c the other collapse agrees");

    /* Agreeing samples hold the state and raise no edge. */
    debounce(0x7F, 0x7F, 0x7F, 0);
    check(mem[V_STATE] == 0x7F, "2893c agreeing samples hold the state");
    check(mem[V_EDGES] == 0, "2893c no edge when nothing changed");

    /* Bits both samples agree are low get cleared, and each is an
     * edge. */
    debounce(0x7F, 0x7F, 0xFF, 0);
    check(mem[V_STATE] == 0x7F, "2893c clears bits both agree are low");
    check(mem[V_EDGES] == 0x80, "2893c records those as edges");

    /* One disagreeing sample moves nothing: this is what makes it a
     * debounce rather than a copy. */
    debounce(0x7F, 0x80, 0x5A, 0);
    check(mem[V_STATE] == 0x5A, "2893c one disagreeing sample holds");
    check(mem[V_EDGES] == 0, "2893c and raises no edge");

    /* Edges accumulate. */
    debounce(0x7F, 0x7F, 0xFF, 0x03);
    check(mem[V_EDGES] == 0x83, "2893c ORs into the edges");

    /* A rising edge is NOT recorded: the mask is the OLD state. */
    debounce(0xFF, 0xFF, 0x00, 0);
    check(mem[V_STATE] == 0xFF, "2893c a rising change does move the state");
    check(mem[V_EDGES] == 0, "2893c but records no edge for a rise");
}

static int32_t clock_tick(uint16_t w, uint8_t b2, uint8_t b4)
{
    memset(mem, 0, 0x10000u);
    wr_w(V_CREC, w);
    mem[V_CREC + 2u] = b2;
    mem[V_CREC + 4u] = b4;
    /* `mem + V_CREC`, not SIS_AT: this file defines its own rd_w and
     * wr_w and so never includes membus.h - which is the same reason
     * vblank.h forward-declares the record instead of including it. */
    return sis_28c38((struct sis_clock *)(mem + V_CREC));
}

static void t_28c38(void)
{
    check(clock_tick(5, 9, 0xFF) == 0, "28c38 disabled answers 0");
    check(mem[V_CREC + 4u] == 0xFF, "28c38 disabled leaves the byte");
    check(rd_w(V_CREC) == 5, "28c38 disabled leaves the word");

    check(clock_tick(5, 9, 3) == 0, "28c38 a plain tick answers 0");
    check(mem[V_CREC + 4u] == 2, "28c38 steps the fast byte");
    check(mem[V_CREC + 2u] == 9, "28c38 leaves the slow byte");

    check(clock_tick(5, 9, 0) == 0, "28c38 a fast rollover answers 0");
    check(mem[V_CREC + 4u] == 5, "28c38 reloads the fast byte at 5");
    check(mem[V_CREC + 2u] == 8, "28c38 steps the slow byte");
    check(rd_w(V_CREC) == 5, "28c38 word unmoved on a fast rollover");

    check(clock_tick(5, 0, 0) == 2, "28c38 a word step answers 2");
    check(mem[V_CREC + 2u] == 9, "28c38 reloads the slow byte at 9");
    check(rd_w(V_CREC) == 4, "28c38 steps the word");

    check(clock_tick(0, 0, 0) == 3, "28c38 the word hitting -1 answers 3");
    check(rd_w(V_CREC) == 0xFFFF, "28c38 leaves the word at -1");

    /* Past -1 the equality no longer holds, so bit 0 drops but bit
     * 1 stays: the fall-through is only for the exact value. */
    check(clock_tick(0xFFFF, 0, 0) == 2, "28c38 past -1 answers 2 only");
    check(rd_w(V_CREC) == 0xFFFE, "28c38 keeps counting past -1");

    /* Six fast steps make one slow step: 5,4,3,2,1,0 then reload. */
    check(clock_tick(5, 9, 5) == 0, "28c38 a full fast byte answers 0");
    check(mem[V_CREC + 4u] == 4, "28c38 5 steps to 4");
}

/* ---------------- $26D4E and $26D8A ---------------- */

#define V_INNER 0x0730u
#define V_OUTER 0x0731u
#define V_QC 0x0732u
#define V_CAP 0x0736u
#define V_QBUF 0x0740u

#define V_SPEED 0x0760u
#define V_DIR 0x0761u
#define V_ACC 0x0762u
#define V_SREG 0x0764u
#define V_SOPT 0x0766u
#define V_PAGE 0x0800u
#define V_LIST 0x0B00u

static const struct sis_tick tctx = {V_INNER, V_OUTER, V_QC, V_CAP};
static const struct sis_scroll scctx = {
    V_SPEED, V_DIR, V_ACC, V_SREG, V_SOPT, V_PAGE, V_LIST
};

/* $26B66 stages at a cursor held in memory; point it at a scratch
 * buffer so a push is visible as a byte written there. */
static void tick_with(uint8_t inner, uint8_t outer)
{
    memset(mem, 0, 0x10000u);
    mem[V_INNER] = inner;
    mem[V_OUTER] = outer;
    mem[V_QC] = 0;
    mem[V_QC + 1u] = 0;
    mem[V_QC + 2u] = (uint8_t)(V_QBUF >> 8);
    mem[V_QC + 3u] = (uint8_t)V_QBUF;
    wr_w(V_CAP, 0x0F00);
    sis_26d4e(&tctx);
}

static void t_26d4e(void)
{
    /* A negative inner byte returns before anything moves. */
    tick_with(0x80, 3);
    check(mem[V_INNER] == 0x80, "26d4e a negative inner returns at once");
    check(mem[V_OUTER] == 3, "26d4e and leaves the outer");
    check(mem[V_QBUF] == 0, "26d4e and pushes nothing");

    tick_with(2, 3);
    check(mem[V_INNER] == 3, "26d4e steps the inner");
    check(mem[V_OUTER] == 3, "26d4e leaves the outer");
    check(mem[V_QBUF] == 0, "26d4e an ordinary step pushes nothing");

    /* 6 is the inner's last value: past it, it wraps and carries. */
    tick_with(6, 3);
    check(mem[V_INNER] == 0, "26d4e wraps the inner past 6");
    check(mem[V_OUTER] == 4, "26d4e carries into the outer");
    check(mem[V_QBUF] == 4 + 12, "26d4e pushes the new outer plus 12");

    tick_with(5, 3);
    check(mem[V_INNER] == 6, "26d4e 5 steps to 6 without carrying");
    check(mem[V_OUTER] == 3, "26d4e no carry from 5");

    /* The outer wraps past 5, and the push uses the wrapped value. */
    tick_with(6, 5);
    check(mem[V_OUTER] == 0, "26d4e wraps the outer past 5");
    check(mem[V_QBUF] == 0 + 12, "26d4e pushes the wrapped outer plus 12");

    tick_with(6, 4);
    check(mem[V_OUTER] == 5, "26d4e outer 4 steps to 5");
}

static void scroll_with(uint8_t speed, uint8_t dir, uint16_t acc,
                        uint16_t opt, int hit)
{
    unsigned int i;

    memset(mem, 0, 0x10000u);
    mem[V_SPEED] = speed;
    mem[V_DIR] = dir;
    wr_w(V_ACC, acc);
    wr_w(V_SOPT, opt);
    for (i = 0; i < 0x100u; i++)
        wr_w(V_LIST + i * 2u, 0xFFFF);
    if (hit >= 0)
        wr_w(V_LIST + (uint32_t)hit * 2u, (uint16_t)hit);
    sis_26d8a(&scctx);
}

static void t_26d8a(void)
{
    /* The halving is arithmetic: 4 and 5 both give 2, -2 gives -1. */
    scroll_with(4, 0, 100, 0, -1);
    check(rd_w(V_ACC) == 102, "26d8a adds half the speed");
    check(rd_w(V_SREG) == 102, "26d8a publishes the accumulator");

    scroll_with(5, 0, 100, 0, -1);
    check(rd_w(V_ACC) == 102, "26d8a 5 halves to 2");

    scroll_with(0xFE, 0, 100, 0, -1);
    check(rd_w(V_ACC) == 99, "26d8a a speed of -2 halves to -1");

    /* Only $FF negates. */
    scroll_with(4, 0xFF, 100, 0, -1);
    check(rd_w(V_ACC) == 98, "26d8a FF negates");
    scroll_with(4, 0xFE, 100, 0, -1);
    check(rd_w(V_ACC) == 102, "26d8a only FF negates");

    /* The fold covers sixty words and no more. */
    scroll_with(4, 0, 0, 0, -1);
    check(rd_w(V_PAGE) == 2 * 32, "26d8a folds speed*32 into word 0");
    check(rd_w(V_PAGE + 118u) == 2 * 32, "26d8a reaches word 59");
    check(rd_w(V_PAGE + 120u) == 0, "26d8a stops after sixty words");

    /* $C01F survives, $3FE0 is replaced by the sum. */
    memset(mem, 0, 0x10000u);
    mem[V_SPEED] = 4;
    wr_w(V_PAGE, 0xC01F);
    {
        unsigned int i;
        for (i = 0; i < 0x100u; i++)
            wr_w(V_LIST + i * 2u, 0xFFFF);
    }
    sis_26d8a(&scctx);
    check(rd_w(V_PAGE) == (0xC01Fu | (2u * 32u)),
          "26d8a leaves the C01F bits alone");

    /* The terminator stops the walk, after folding its own word. */
    scroll_with(4, 0, 0, 0, 3);
    check(rd_w(V_PAGE + 6u) == 2 * 32, "26d8a word 3 is still folded");
    check(rd_w(V_PAGE + 8u) == 0, "26d8a word 4 is not");

    /* Bit 3 of the option word moves both page and list by $200. */
    scroll_with(4, 0, 0, 8, -1);
    check(rd_w(V_PAGE) == 0, "26d8a bit 3 leaves the first page");
    check(rd_w(V_PAGE + 0x200u) == 2 * 32, "26d8a bit 3 selects +200");
}

/* ---------------- $26B88 ---------------- */

/* sis_26b88's four cells, AT THEIR REAL ADDRESSES: it reads them out
 * of the map now rather than off a context. They were 0x780-0x980; all
 * four are past the 0x10000 that patch_base clears, so it clears them
 * by name. The records and the sink they point AT stay low, since
 * those are reached through the tables rather than named. */
#define V_SP SIS_DISPQ_ADDR
#define V_FLOOR (SIS_DISPQ_ADDR + 4u)
#define V_RECTAB SIS_RECTAB_ADDR
#define V_DSTTAB SIS_DSTTAB_ADDR
#define V_RECS 0x0A00u
#define V_SINK 0x0C00u

static void wr_l(uint32_t off, uint32_t v)
{
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1u] = (uint8_t)(v >> 16);
    mem[off + 2u] = (uint8_t)(v >> 8);
    mem[off + 3u] = (uint8_t)v;
}

static uint32_t rd_l(uint32_t off)
{
    return ((uint32_t)mem[off] << 24) | ((uint32_t)mem[off + 1u] << 16) |
           ((uint32_t)mem[off + 2u] << 8) | (uint32_t)mem[off + 3u];
}

/* Two records shaped like the board's: record 0 writes three words
 * through destination list 0, record 1 writes two through list 4. */
static void patch_base(void)
{
    unsigned int i;

    memset(mem, 0, 0x10000u);
    /* The four map cells sit past that region. */
    memset(mem + SIS_DSTTAB_ADDR, 0, 0x40u);
    memset(mem + SIS_RECTAB_ADDR, 0, 0x40u);
    memset(mem + SIS_DISPQ_ADDR, 0, 0x10u);
    wr_l(V_RECTAB + 0u, V_RECS);
    wr_l(V_RECTAB + 4u, V_RECS + 0x20u);

    mem[V_RECS] = 3;
    mem[V_RECS + 1u] = 0;
    wr_w(V_RECS + 2u, 0x1111);
    wr_w(V_RECS + 4u, 0x2222);
    wr_w(V_RECS + 6u, 0x3333);

    mem[V_RECS + 0x20u] = 2;
    mem[V_RECS + 0x21u] = 4;
    wr_w(V_RECS + 0x22u, 0xAAAA);
    wr_w(V_RECS + 0x24u, 0xBBBB);

    for (i = 0; i < 8u; i++)
        wr_l(V_DSTTAB + i * 4u, V_SINK + i * 2u);
}

static void t_26b88(void)
{
    /* A zero pointer and an empty stack both return at once. */
    patch_base();
    wr_l(V_SP, 0);
    sis_26b88();
    check(rd_w(V_SINK) == 0, "26b88 a zero pointer writes nothing");

    patch_base();
    wr_l(V_SP, V_FLOOR);
    sis_26b88();
    check(rd_w(V_SINK) == 0, "26b88 an empty stack writes nothing");
    check(rd_l(V_SP) == V_FLOOR, "26b88 an empty stack moves nothing");

    /* One id: three words through list 0. */
    patch_base();
    mem[V_FLOOR] = 0;
    wr_l(V_SP, V_FLOOR + 1u);
    sis_26b88();
    check(rd_l(V_SP) == V_FLOOR, "26b88 pops the one id");
    check(rd_w(V_SINK + 0u) == 0x1111, "26b88 record 0 word 0");
    check(rd_w(V_SINK + 2u) == 0x2222, "26b88 record 0 word 1");
    check(rd_w(V_SINK + 4u) == 0x3333, "26b88 record 0 word 2");
    check(rd_w(V_SINK + 6u) == 0, "26b88 record 0 writes exactly three");

    /* The list index offsets the destinations by four longs. */
    patch_base();
    mem[V_FLOOR] = 1;
    wr_l(V_SP, V_FLOOR + 1u);
    sis_26b88();
    check(rd_w(V_SINK + 8u) == 0xAAAA, "26b88 record 1 starts at list 4");
    check(rd_w(V_SINK + 10u) == 0xBBBB, "26b88 record 1 word 1");
    check(rd_w(V_SINK + 0u) == 0, "26b88 record 1 leaves list 0 alone");

    /* Both ids drain in one call, top first. */
    patch_base();
    mem[V_FLOOR] = 0;
    mem[V_FLOOR + 1u] = 1;
    wr_l(V_SP, V_FLOOR + 2u);
    sis_26b88();
    check(rd_l(V_SP) == V_FLOOR, "26b88 drains the whole stack");
    check(rd_w(V_SINK + 0u) == 0x1111, "26b88 both: record 0 applied");
    check(rd_w(V_SINK + 8u) == 0xAAAA, "26b88 both: record 1 applied");

    /* A count with bit 7 set is negative and copies nothing: the
     * inner bound is a signed bge. */
    patch_base();
    mem[V_RECS] = 0x80;
    mem[V_FLOOR] = 0;
    wr_l(V_SP, V_FLOOR + 1u);
    sis_26b88();
    check(rd_w(V_SINK) == 0, "26b88 a negative count copies nothing");
    check(rd_l(V_SP) == V_FLOOR, "26b88 but the id is still popped");
}

/* ---------------- $1AC18 ---------------- */

#define V_BREC SIS_BALL_REC
#define V_BPORT SIS_BALL_PORT


/* Stage both players' four cells and the four port bytes, then run.
 * Unlike the board, the host CAN place the port bytes. */
static void ball(uint8_t sx, uint8_t sy, uint8_t px, uint8_t py,
                 uint8_t dx, uint8_t dy)
{
    unsigned int p;

    memset(mem, 0, 0x10000u);
    for (p = 0; p < 3u; p++) {
        uint32_t r = V_BREC + p * SIS_ANIM_STRIDE;

        mem[r + 201u] = px;
        mem[r + 200u] = py;
        mem[r + 199u] = dx;
        mem[r + 198u] = dy;
        mem[V_BPORT + p * 4u + 1u] = sx;
        mem[V_BPORT + p * 4u + 3u] = sy;
    }
    sis_1ac18();
}

static void t_1ac18(void)
{
    /* An in-range delta passes through and the sample is stored. */
    ball(100, 40, 50, 20, 0, 0);
    check(mem[V_BREC + 199u] == 50, "1ac18 an in-range x delta passes");
    check(mem[V_BREC + 198u] == 20, "1ac18 an in-range y delta passes");
    check(mem[V_BREC + 201u] == 100, "1ac18 stores the new x sample");
    check(mem[V_BREC + 200u] == 40, "1ac18 stores the new y sample");

    /* Two players, 226 apart, and no third. */
    check(mem[V_BREC + SIS_ANIM_STRIDE + 199u] == 50,
          "1ac18 player 1 gets its delta");
    check(mem[V_BREC + 2u * SIS_ANIM_STRIDE + 199u] == 0,
          "1ac18 stops after two players");

    /* 96 is inside the window, 97 is outside. */
    ball(96, 96, 0, 0, 1, 1);
    check(mem[V_BREC + 199u] == 96, "1ac18 a delta of 96 is in range");

    /* Out of range but agreeing signs: kept as it stands. */
    ball(97, 97, 0, 0, 1, 1);
    check(mem[V_BREC + 199u] == 97,
          "1ac18 out of range with agreeing signs is kept");

    /* Out of range with differing signs: a POSITIVE delta becomes
     * -128, which is the branch that is easy to invert. */
    ball(97, 97, 0, 0, 0xFF, 0xFF);
    check(mem[V_BREC + 199u] == 0x80,
          "1ac18 a positive delta against a negative one becomes -128");
    check(mem[V_BREC + 198u] == 0x80, "1ac18 the same on the y axis");

    /* And a negative delta becomes 127. A sample of 0 against a
     * previous sample of 97 is a delta of -97. */
    ball(0, 0, 97, 97, 1, 1);
    check(mem[V_BREC + 199u] == 127,
          "1ac18 a negative delta against a positive one becomes 127");

    /* -96 is the inclusive edge. */
    ball(0, 0, 96, 96, 1, 1);
    check(mem[V_BREC + 199u] == 0xA0, "1ac18 a delta of -96 is in range");

    /* -97 with an agreeing negative previous delta is kept. */
    ball(0, 0, 97, 97, 0xFF, 0xFF);
    check(mem[V_BREC + 199u] == 0x9F,
          "1ac18 -97 against a negative previous delta is kept");

    /* The axes are independent. */
    ball(97, 10, 0, 0, 0xFF, 0);
    check(mem[V_BREC + 199u] == 0x80, "1ac18 x clamps");
    check(mem[V_BREC + 198u] == 10, "1ac18 while y passes through");

    /* The subtraction wraps mod 256: sample 10 against previous 250
     * is a delta of 16, not -240. */
    ball(10, 10, 250, 250, 0, 0);
    check(mem[V_BREC + 199u] == 16, "1ac18 the delta wraps mod 256");

    /* The two axes read different port bytes: +1 and +3. */
    memset(mem, 0, 0x10000u);
    mem[V_BPORT + 1u] = 30;
    mem[V_BPORT + 3u] = 60;
    sis_1ac18();
    check(mem[V_BREC + 201u] == 30, "1ac18 x reads port+1");
    check(mem[V_BREC + 200u] == 60, "1ac18 y reads port+3");
}

/* ---------------- $18DCA ---------------- */

/* sis_18dca's two cells, AT THEIR REAL ADDRESSES: it reads them out of
 * the map rather than off a context. BOTH sit past the 0x10000 that
 * bobj() clears - the records at $400A9C and the count at $4003E2 -
 * so both are cleared by name. */
#define V_BOBJ SIS_CELLS_ADDR
#define V_BCNT SIS_BOBJ_COUNT_ADDR

static void bobj(int16_t x, int16_t y, int16_t dx, int16_t dy)
{
    memset(mem, 0, 0x10000u);
    memset(mem + V_BOBJ, 0, 0x100u);
    mem[V_BCNT] = 0;
    wr_w(V_BOBJ + 0u, (uint16_t)x);
    wr_w(V_BOBJ + 2u, (uint16_t)y);
    wr_w(V_BOBJ + 4u, (uint16_t)dx);
    wr_w(V_BOBJ + 6u, (uint16_t)dy);
    mem[V_BCNT] = 1;
    sis_18dca();
}

static void t_18dca(void)
{
    /* Inside: the candidate commits and nothing flips. */
    bobj(100 * 16, 100 * 16, 16, 16);
    check(rd_w(V_BOBJ) == 101 * 16, "18dca commits x inside");
    check(rd_w(V_BOBJ + 2u) == 101 * 16, "18dca commits y inside");
    check(rd_w(V_BOBJ + 4u) == 16, "18dca leaves dx inside");

    /* A bounce flips the velocity and holds the position. */
    bobj(8 * 16, 100 * 16, -16, 16);
    check(rd_w(V_BOBJ + 4u) == 16, "18dca flips dx at the left edge");
    check(rd_w(V_BOBJ) == 8 * 16, "18dca does not move on a bounce");

    /* Pixel 8 and pixel 328 are both inside. */
    bobj(9 * 16, 100 * 16, -16, 0);
    check(rd_w(V_BOBJ) == 8 * 16, "18dca pixel 8 is inside");
    bobj(327 * 16, 100 * 16, 16, 0);
    check(rd_w(V_BOBJ) == 328 * 16, "18dca pixel 328 is inside");

    bobj(328 * 16, 100 * 16, 16, 0);
    check(rd_w(V_BOBJ + 4u) == (uint16_t)-16, "18dca flips dx past 328");

    /* The velocity has to agree with the wall. */
    bobj(329 * 16, 100 * 16, -16, 0);
    check(rd_w(V_BOBJ + 4u) == (uint16_t)-16,
          "18dca no flip when already leaving the right edge");
    bobj(7 * 16, 100 * 16, 0, 0);
    check(rd_w(V_BOBJ + 4u) == 0, "18dca a zero dx does not flip");
    check(rd_w(V_BOBJ) == 7 * 16, "18dca and does not commit");

    /* The top edge is 0, the bottom 224. */
    bobj(100 * 16, 0, 0, -16);
    check(rd_w(V_BOBJ + 6u) == 16, "18dca flips dy above the top");
    bobj(100 * 16, 1 * 16, 0, -16);
    check(rd_w(V_BOBJ + 2u) == 0, "18dca pixel 0 is inside");
    bobj(100 * 16, 224 * 16, 0, 16);
    check(rd_w(V_BOBJ + 6u) == (uint16_t)-16, "18dca flips dy past 224");
    bobj(100 * 16, 223 * 16, 0, 16);
    check(rd_w(V_BOBJ + 2u) == 224 * 16, "18dca pixel 224 is inside");

    /* The axes flip independently, but the commit is one gate over
     * both, so an x bounce holds y too. */
    bobj(8 * 16, 224 * 16, -16, 16);
    check(rd_w(V_BOBJ + 4u) == 16, "18dca x flips");
    check(rd_w(V_BOBJ + 6u) == (uint16_t)-16, "18dca and y flips too");

    bobj(8 * 16, 100 * 16, -16, 16);
    check(rd_w(V_BOBJ + 2u) == 100 * 16, "18dca an x bounce holds y");

    /* The shift is arithmetic, so a negative candidate floors. A
     * candidate of -1 is pixel -1, above the top edge. */
    bobj(100 * 16, 0, 0, -1);
    check(rd_w(V_BOBJ + 6u) == 1, "18dca a candidate of -1 is pixel -1");

    /* The count is a byte naming how many ten-byte records run. */
    memset(mem, 0, 0x10000u);
    {
        unsigned int k;
        for (k = 0; k < 3u; k++) {
            wr_w(V_BOBJ + k * 10u, 100 * 16);
            wr_w(V_BOBJ + k * 10u + 4u, 16);
        }
    }
    mem[V_BCNT] = 2;
    sis_18dca();
    check(rd_w(V_BOBJ) == 101 * 16, "18dca record 0 moves");
    check(rd_w(V_BOBJ + 10u) == 101 * 16, "18dca record 1 on a 10 stride");
    check(rd_w(V_BOBJ + 20u) == 100 * 16, "18dca record 2 does not");

    memset(mem, 0, 0x10000u);
    wr_w(V_BOBJ, 100 * 16);
    wr_w(V_BOBJ + 4u, 16);
    mem[V_BCNT] = 0;
    sis_18dca();
    check(rd_w(V_BOBJ) == 100 * 16, "18dca a count of 0 walks nothing");
}

/* ---------------- $28D02 ---------------- */

/* A 0x400-word window with the base a little way in, so a wrap has
 * somewhere to land, mirroring the board's $A00440 inside
 * $A00000-$A01FFF. */
#define V_SCROLL 0x0EC4u
#define V_WBASE 0x1000u
#define V_WTOP 0x2FFFu
#define V_WSPAN 0x2000u
#define V_SHADOW 0x1000u

static const struct sis_seam smctx = {
    V_SCROLL, V_WBASE + 0x40u, V_SHADOW, V_WTOP, V_WSPAN
};

static void seam(uint16_t scroll, uint8_t mode, uint16_t fillv)
{
    uint32_t j;

    memset(mem, 0, 0x10000u);
    for (j = 0; j < V_WSPAN; j += 2u)
        wr_w(V_WBASE + j, fillv);
    wr_w(V_SCROLL, scroll);
    sis_28d02(&smctx, mode);
}

static void t_28d02(void)
{
    uint32_t a0 = V_WBASE + 0x40u;
    uint32_t a1 = a0 + V_SHADOW;

    /* Save stamps row, row+16, row+32, row+48 and stashes the
     * originals. */
    seam(0, 1, 0x5A5A);
    check(rd_w(a0 + 0u) == 0, "28d02 row 0 word 0 stamped");
    check(rd_w(a0 + 2u) == 16, "28d02 row 0 word 1 stamped");
    check(rd_w(a0 + 4u) == 32, "28d02 row 0 word 2 stamped");
    check(rd_w(a0 + 6u) == 48, "28d02 row 0 word 3 stamped");
    check(rd_w(a1 + 0u) == 0x5A5A, "28d02 row 0 stashed word 0");
    check(rd_w(a1 + 6u) == 0x5A5A, "28d02 row 0 stashed word 3");
    check(rd_w(a0 + 8u) == 0x5A5A, "28d02 takes four words a row");

    /* Rows are 128 bytes apart and there are sixteen. */
    check(rd_w(a0 + 128u) == 1, "28d02 row 1 is 128 bytes on");
    check(rd_w(a0 + 130u) == 17, "28d02 row 1 word 1");
    check(rd_w(a0 + 15u * 128u) == 15, "28d02 row 15 stamped");
    check(rd_w(a0 + 16u * 128u) == 0x5A5A, "28d02 stops after sixteen rows");

    /* Save then restore puts the pattern back. */
    seam(0, 1, 0x1234);
    check(rd_w(a0) == 0, "28d02 save stamped before the restore");
    wr_w(V_SCROLL, 0);
    sis_28d02(&smctx, 0);
    check(rd_w(a0 + 0u) == 0x1234, "28d02 restore puts word 0 back");
    check(rd_w(a0 + 6u) == 0x1234, "28d02 restore puts word 3 back");
    check(rd_w(a0 + 15u * 128u) == 0x1234, "28d02 restore reaches row 15");

    /* The low three bits of the scroll are dropped. */
    seam(7, 1, 0x7777);
    check(rd_w(a0) == 0, "28d02 a scroll of 7 lands where 0 does");
    seam(8, 1, 0x7777);
    check(rd_w(a0 + 128u) == 0, "28d02 a scroll of 8 steps 128 bytes");
    check(rd_w(a0) == 0x7777, "28d02 and leaves the old row alone");

    /* a1 is wrapped as soon as it is built; a0 is NOT, so a scroll
     * that pushes a0 past the limit writes row 0 outside the window
     * and wraps only from row 1. */
    {
        uint32_t hi = (V_WBASE + 0x40u) + (0x200u & 0xFFF8u) * 16u;

        seam(0x200, 1, 0x2222);
        check(hi > V_WTOP, "28d02 the test scroll really is past the top");
        check(rd_w(hi) == 0, "28d02 row 0 is written UNWRAPPED");
        check(rd_w(hi - V_WSPAN) == 0x2222,
              "28d02 and not at the wrapped address");
        check(rd_w(hi + 128u - V_WSPAN) == 1, "28d02 row 1 is wrapped");
    }
}

/* ---------------- $28A96 ---------------- */

#define V_PREC 0x1800u
#define V_PNPLAY 0x2200u
#define V_PSTATE 0x2202u
#define V_PAUX 0x2210u
#define V_POLO 0x2220u
#define V_POHI 0x2222u
#define V_PDESC 0x2300u
#define V_PXTAB 0x2400u

static struct bios_blit p_stage;
static const struct sis_slotword p_sword = {V_PDESC, V_PXTAB, &p_stage};
static const struct sis_pclock clkctx = {
    V_PREC, V_PNPLAY, V_PSTATE, V_PAUX, V_POLO, V_POHI, &p_sword
};

static void pclock_base(uint16_t n)
{
    memset(mem, 0, 0x10000u);
    memset(&p_stage, 0, sizeof p_stage);
    wr_w(V_PNPLAY, n);
    /* park the aux clock so pass 3 is inert unless a vector wants it */
    mem[V_PAUX + 4u] = 0xFF;
}

static void pclock_player(unsigned int i, uint8_t state, uint8_t mode,
                          uint8_t flag, uint16_t clock, uint8_t slow,
                          uint8_t fast)
{
    uint32_t r = V_PREC + i * SIS_ANIM_STRIDE;

    mem[r + 24u] = state;
    mem[r + 26u] = mode;
    mem[r + 25u] = flag;
    wr_w(r + 106u, clock);
    mem[r + 108u] = slow;
    mem[r + 110u] = fast;
}

static void t_28a96(void)
{
    /* Mode 8 skips the tick but still publishes a slot word. */
    pclock_base(1);
    pclock_player(0, 1, 8, 0, 10, 9, 5);
    sis_28a96(&clkctx);
    check(rd_w(V_PREC + 106u) == 10, "28a96 mode 8 leaves the clock word");
    check(mem[V_PREC + 110u] == 5, "28a96 mode 8 leaves the fast byte");
    check(p_stage.n == 1, "28a96 mode 8 still publishes the slot word");

    /* An ordinary tick moves only the fast byte, and publishes
     * NOTHING - the slot word goes out only when the clock moved. */
    pclock_base(1);
    pclock_player(0, 1, 0, 0, 10, 9, 5);
    sis_28a96(&clkctx);
    check(mem[V_PREC + 110u] == 4, "28a96 an ordinary tick steps the fast byte");
    check(rd_w(V_PREC + 106u) == 10, "28a96 and leaves the clock word");
    check(p_stage.n == 0, "28a96 a tick that moves nothing publishes nothing");

    /* A rollover steps the word; above 5 parks the index. */
    pclock_base(1);
    pclock_player(0, 1, 0, 0, 10, 0, 0);
    mem[V_PREC + 113u] = 0x20;
    sis_28a96(&clkctx);
    check(rd_w(V_PREC + 106u) == 9, "28a96 a rollover steps the clock word");
    check(mem[V_PREC + 113u] == 0xFF, "28a96 a clock above 5 parks the index");
    check(rd_w(V_POLO) == SIS_PCLOCK_LO, "28a96 and publishes to the low cell");
    check(p_stage.n == 1, "28a96 and publishes the slot word");

    /* The flag picks the other cell. */
    pclock_base(1);
    pclock_player(0, 1, 0, 1, 10, 0, 0);
    sis_28a96(&clkctx);
    check(rd_w(V_POHI) == SIS_PCLOCK_HI, "28a96 the flag picks the high cell");
    check(rd_w(V_POLO) == 0, "28a96 and leaves the low cell alone");

    /* Exactly 4 clears the index; 5 and below-4 leave it. */
    pclock_base(1);
    pclock_player(0, 1, 0, 0, 5, 0, 0);
    mem[V_PREC + 113u] = 0x20;
    sis_28a96(&clkctx);
    check(mem[V_PREC + 113u] == 0, "28a96 a clock of 4 clears the index");

    pclock_base(1);
    pclock_player(0, 1, 0, 0, 6, 0, 0);
    mem[V_PREC + 113u] = 0x20;
    sis_28a96(&clkctx);
    check(mem[V_PREC + 113u] == 0x20, "28a96 a clock of 5 leaves the index");

    pclock_base(1);
    pclock_player(0, 1, 0, 0, 3, 0, 0);
    mem[V_PREC + 113u] = 0x20;
    sis_28a96(&clkctx);
    check(mem[V_PREC + 113u] == 0x20, "28a96 a clock of 2 leaves the index");

    /* Expiry, and the state word pass 2 sets. */
    pclock_base(1);
    pclock_player(0, 1, 0, 0, 0, 0, 0);
    sis_28a96(&clkctx);
    check(mem[V_PREC + 24u] == 2, "28a96 expiry sets the state to 2");
    check(rd_w(V_PREC + 106u) == 0, "28a96 expiry zeroes the clock word");
    check(mem[V_PREC + 110u] == 0xFF, "28a96 expiry disables the fast byte");
    check(mem[V_PREC + 113u] == 0xFF, "28a96 expiry parks the index");
    check(rd_w(V_PSTATE) == 4, "28a96 an expiry sets the state word to 4");

    pclock_base(1);
    wr_w(V_PSTATE, 7);
    pclock_player(0, 1, 0, 0, 10, 9, 5);
    sis_28a96(&clkctx);
    check(rd_w(V_PSTATE) == 7, "28a96 no expiry leaves the state word");

    /* Pass 2 clamps a survivor's low clock up to 5, and skips a
     * player not in state 1 or in mode 6. */
    pclock_base(2);
    pclock_player(0, 1, 0, 0, 0, 0, 0);
    pclock_player(1, 1, 0, 0, 2, 9, 9);
    sis_28a96(&clkctx);
    check(rd_w(V_PREC + SIS_ANIM_STRIDE + 106u) == 5,
          "28a96 pass 2 clamps a low clock up to 5");

    pclock_base(2);
    pclock_player(0, 1, 0, 0, 0, 0, 0);
    pclock_player(1, 3, 0, 0, 2, 9, 9);
    sis_28a96(&clkctx);
    check(rd_w(V_PREC + SIS_ANIM_STRIDE + 106u) == 2,
          "28a96 pass 2 skips a player not in state 1");

    pclock_base(2);
    pclock_player(0, 1, 0, 0, 0, 0, 0);
    pclock_player(1, 1, 6, 0, 2, 9, 9);
    sis_28a96(&clkctx);
    check(rd_w(V_PREC + SIS_ANIM_STRIDE + 106u) == 2,
          "28a96 pass 2 skips mode 6");

    /* THE STALE POINTER. Player 0 is mode 8, so pass 1 never ticks
     * it and it reaches pass 2 in state 1 with a zero clock. Player
     * 1 expires, which both starts pass 2 and leaves the carried
     * pointer on player 1's clock. Player 0's state changes - that
     * write uses its own record - but the clock zeroed is player
     * 1's, and player 0's own is left standing. */
    pclock_base(2);
    pclock_player(0, 1, 8, 0, 0, 7, 7);
    pclock_player(1, 1, 0, 0, 0, 0, 0);
    sis_28a96(&clkctx);
    check(mem[V_PREC + 24u] == 2, "28a96 stale: player 0 is expired");
    check(mem[V_PREC + 108u] == 7,
          "28a96 stale: player 0's own slow byte is NOT cleared");
    check(mem[V_PREC + 110u] == 7,
          "28a96 stale: player 0's own fast byte is NOT disabled");
    check(mem[V_PREC + SIS_ANIM_STRIDE + 110u] == 0xFF,
          "28a96 stale: player 1's fast byte is disabled instead");

    /* Pass 3's own clock. */
    pclock_base(1);
    pclock_player(0, 1, 0, 0, 10, 9, 5);
    wr_w(V_PAUX, 0);
    mem[V_PAUX + 2u] = 0;
    mem[V_PAUX + 4u] = 0;
    sis_28a96(&clkctx);
    check(mem[V_PAUX + 4u] == 0xFF, "28a96 the aux clock expiring disables it");

    pclock_base(1);
    pclock_player(0, 1, 0, 0, 10, 9, 5);
    wr_w(V_PAUX, 20);
    mem[V_PAUX + 2u] = 9;
    mem[V_PAUX + 4u] = 5;
    sis_28a96(&clkctx);
    check(mem[V_PAUX + 4u] == 4, "28a96 an ordinary aux tick steps it");
    check(rd_w(V_PAUX) == 20, "28a96 and leaves the aux word");
}

/* ---------------- $28972 ---------------- */

#define V_SREC 0x0000u
/* THE SAME FOUR CELLS the tilt path uses, because sis_2893c lost its
 * context and there is only one debounce quad on the board. Staging
 * these apart was possible only while a context could point the
 * routine at a second copy - and leaving them apart hung the suite:
 * $28A1E spins on the port byte, so a fixture staging 0x3400 while
 * the routine reads $F60001 waits forever. */
#define V_SPORT SIS_IN_PORT
#define V_SPREV SIS_IN_PREV
#define V_SSTATE SIS_IN_STATE
#define V_SEDGES SIS_IN_EDGES
#define V_SSTATEW 0x3410u
#define V_SNPLAY 0x3412u
#define V_SFLAGB 0x3414u
#define V_SDOG 0x3416u
#define V_SCTL 0x3420u
#define V_SDESC 0x3440u
#define V_SCRED 0x3480u
#define V_SSPARE 0x3481u
#define V_STICKS 0x3484u
#define V_SSTAMP 0x3490u
#define V_SFLAGS 0x34A0u

static const struct bios_state svc_bios = {
    V_SCTL, V_SCRED, V_SSPARE, V_STICKS, V_SSTAMP, V_SFLAGS
};
/* V_SDOG went with the struct's `watchdog`: sis_watchdog_pet writes
 * SIS_WATCHDOG_ADDR, so the fixture counts sis_watchdog_pets rather
 * than watching a cell of its own. */
static const struct sis_svc svcctx = {
    V_SSTATEW, V_SNPLAY, V_SREC, V_SFLAGB,
    &svc_bios, &smctx
};

/* Release the service switch after a few kicks, so the freeze loop
 * terminates. Without a hook like this the loop would spin for
 * ever on the host: it waits on a bit no test can change from
 * outside the call. */
static unsigned int svc_release_after;

/* No `mem`: sis_watchdog_pet writes the cell absolutely now, so the
 * hook reaches the image the same way every other absolute read does. */
static void svc_hook(void)
{
    if (sis_watchdog_pets >= svc_release_after) {
        uint8_t *m2 = sis_host_image;

        m2[V_SPORT] = (uint8_t)(m2[V_SPORT] | 0x40u);
    }
}

/* port and prev/state staged to the same value, so the debounce
 * moves nothing and a planted edge survives it. Credits staged so
 * bios_startgame can answer yes. */
static void svc_base(uint8_t port, uint8_t edges, uint16_t statew,
                     uint8_t cred)
{
    memset(mem, 0, 0x10000u);
    memset(&p_stage, 0, sizeof p_stage);
    sis_irq_mask_count = 0;
    sis_irq_unmask_count = 0;
    sis_halt_count = 0;
    sis_watchdog_pets = 0;
    sis_watchdog_hook = 0;
    svc_release_after = 0;

    mem[V_SPORT] = port;
    mem[V_SPREV] = port;
    mem[V_SSTATE] = port;
    mem[V_SEDGES] = edges;
    wr_w(V_SSTATEW, statew);
    wr_w(V_SNPLAY, 0);

    /* cost 1 */
    wr_l(V_SCTL, V_SDESC);
    mem[V_SDESC + 0x0Au] = 0;
    mem[V_SDESC + 0x0Bu] = 0xFF;
    mem[V_SCRED] = cred;
    mem[V_SSPARE] = 0;
}

static void t_28972(void)
{
    /* A one-player press in state 1 with a credit. */
    svc_base(0x7F, 0x01, 1, 4);
    sis_28972(&svcctx);
    check((mem[V_SEDGES] & 1u) == 0, "28972 start1 clears its edge bit");
    check(rd_w(V_SNPLAY) == 1, "28972 start1 sets the count to 1");
    check(rd_w(V_SSTATEW) == 5, "28972 start1 moves the state word to 5");

    svc_base(0x7F, 0x02, 1, 4);
    sis_28972(&svcctx);
    check(rd_w(V_SNPLAY) == 2, "28972 start2 sets the count to 2");

    /* A wrong state consumes nothing at all. */
    svc_base(0x7F, 0x01, 2, 4);
    sis_28972(&svcctx);
    check((mem[V_SEDGES] & 1u) == 1, "28972 a wrong state keeps the edge bit");
    check(rd_w(V_SNPLAY) == 0, "28972 and starts nothing");

    /* A refusal still consumes the press. */
    svc_base(0x7F, 0x01, 1, 0);
    sis_28972(&svcctx);
    check((mem[V_SEDGES] & 1u) == 0, "28972 a refusal still clears the edge");
    check(rd_w(V_SNPLAY) == 0, "28972 a refusal starts nothing");

    /* Both edges at once: the first start moves the state word to
     * 5, so the second block finds the wrong state and does
     * nothing. The count stays at 1. */
    svc_base(0x7F, 0x03, 1, 9);
    sis_28972(&svcctx);
    check(rd_w(V_SNPLAY) == 1, "28972 one start blocks the other");
    check((mem[V_SEDGES] & 2u) == 2, "28972 and leaves the second edge");

    /* Service released: nothing of the switch path runs. */
    svc_base(0x7F, 0x00, 1, 4);
    sis_28972(&svcctx);
    check(sis_halt_count == 0, "28972 service released does not halt");
    check(sis_irq_mask_count == 0, "28972 service released does not mask");
    check(mem[V_SFLAGB] == 0, "28972 service released leaves the flag byte");

    /* Service held with both starts released: the watchdog reset,
     * and NOT the freeze - nothing is petted. */
    svc_base(0x3F, 0x00, 1, 4);
    sis_28972(&svcctx);
    check(sis_halt_count == 1, "28972 service alone halts");
    check(sis_watchdog_pets == 0, "28972 the halt pets nothing");
    check(mem[V_SFLAGB] == 0, "28972 the halt runs no tail");

    /* Service held with START1 down: the freeze, which does pet,
     * then the tail. */
    svc_base(0x3E, 0x00, 1, 4);
    mem[V_SREC + 24u] = 1;
    wr_w(V_SREC + 106u, 100);
    mem[V_SREC + SIS_ANIM_STRIDE + 24u] = 1;
    wr_w(V_SREC + SIS_ANIM_STRIDE + 106u, 200);
    svc_release_after = 3;
    sis_watchdog_hook = svc_hook;
    sis_28972(&svcctx);
    check(sis_halt_count == 0, "28972 a held start does not halt");
    check(sis_irq_mask_count == 1, "28972 the freeze masks once");
    check(sis_irq_unmask_count == 1, "28972 and unmasks once");
    check(sis_watchdog_pets >= 3, "28972 the freeze pets the watchdog");
    check(rd_w(V_SREC + 106u) == 160, "28972 tail adds 60 to player 0");
    check(rd_w(V_SREC + SIS_ANIM_STRIDE + 106u) == 260,
          "28972 tail adds 60 to player 1");
    check(mem[V_SFLAGB] == 64, "28972 tail sets the flag byte to 64");
    sis_watchdog_hook = 0;

    /* The clamp is at 360 and leaves 360 standing. */
    svc_base(0x3E, 0x00, 1, 4);
    mem[V_SREC + 24u] = 1;
    wr_w(V_SREC + 106u, 330);
    mem[V_SREC + SIS_ANIM_STRIDE + 24u] = 1;
    wr_w(V_SREC + SIS_ANIM_STRIDE + 106u, 300);
    svc_release_after = 1;
    sis_watchdog_hook = svc_hook;
    sis_28972(&svcctx);
    check(rd_w(V_SREC + 106u) == 360, "28972 tail clamps at 360");
    check(rd_w(V_SREC + SIS_ANIM_STRIDE + 106u) == 360,
          "28972 tail 300 plus 60 is exactly 360");
    sis_watchdog_hook = 0;

    /* A state byte of 0 or 2 is skipped. */
    svc_base(0x3E, 0x00, 1, 4);
    mem[V_SREC + 24u] = 0;
    wr_w(V_SREC + 106u, 100);
    mem[V_SREC + SIS_ANIM_STRIDE + 24u] = 2;
    wr_w(V_SREC + SIS_ANIM_STRIDE + 106u, 200);
    svc_release_after = 1;
    sis_watchdog_hook = svc_hook;
    sis_28972(&svcctx);
    check(rd_w(V_SREC + 106u) == 100, "28972 tail skips a state of 0");
    check(rd_w(V_SREC + SIS_ANIM_STRIDE + 106u) == 200,
          "28972 tail skips a state of 2");
    sis_watchdog_hook = 0;
}

/* ---------------- $28788 ---------------- */

#define V_VLATCH 0x3000u
#define V_FRAMES 0x3002u
#define V_VSCR 0x3006u
#define V_HSCR 0x3008u
#define V_VOPT 0x300Au
#define V_FLIP 0x300Cu
#define V_RH 0x3010u
#define V_RV 0x3012u
#define V_ROPT 0x3014u
#define V_VDOG 0x3016u
#define V_SNDW 0x3018u
#define V_SNDF 0x301Au
#define V_HEART 0x301Bu
#define V_SEEN 0x301Cu
#define V_DEAD 0x301Du
#define V_BUILD 0x301Eu
#define V_VSTATEW 0x3020u
#define V_W392 0x3022u
#define V_W75A 0x3024u
#define V_SCRARM 0x3026u
#define V_SCRDIR 0x3027u
#define V_SCRTICK 0x3028u
/* the boot context $10146 uses */
#define V_BOPT 0x3030u
#define V_BFLAG 0x3032u
#define V_BCOUNT 0x3033u
#define V_BTICK 0x3034u
#define V_BTIMER 0x3036u
#define V_BSLICE 0x3040u
/* the builder's own cells */
#define V_BB0 0x4000u
#define V_BIDMAP 0x5000u
#define V_BEFFE 0x6000u
#define V_BF0BA 0x6800u
#define V_B1658 0x7000u
#define V_BA09C 0x7800u

static struct bios_blit v_stage;
static const struct sis_boot vbootctx = {
    V_BOPT, V_BFLAG, V_BCOUNT, V_BTICK, V_BTIMER, {V_BSLICE}
};

static struct sis_btables vb_t;
static struct sis_ext_tables vb_xt;
static struct sis_bpage vb_pg[2];
static uint8_t vb_list[64];
static uint16_t vb_count;
static uint16_t vb_fa[64];
static uint16_t vb_fe[64];
static uint16_t vb_f6[64];
static int16_t vb_ix[64];
static int16_t vb_ib[64];
/* The ext tables are arrays of POINTERS, not byte arrays. Every
 * entry points at one scratch buffer: the vectors below leave the
 * queue empty, so nothing is read through them, and a valid
 * address is cheaper than reasoning about which paths touch
 * which. */
/* Above the V_ layout, which tops out at $8D04. */
#define V_EXTTAB 0x9000u
#define V_EXTREC 0x9100u

static const struct sis_vblank vbctx = {
    V_VLATCH, V_FRAMES, V_VSCR, V_HSCR, V_VOPT, V_FLIP,
    V_RH, V_RV, V_ROPT,
    V_SNDW, V_SNDF, V_HEART, V_SEEN, V_DEAD, V_BUILD,
    V_VSTATEW, V_W392, V_W75A,
    V_SCRARM, V_SCRDIR, V_SCRTICK, V_DIS, V_LATCH,
    &scctx, &actx, &actx, &tctx, &clkctx, &svcctx,
    &vbootctx, &sctx, &svc_bios, &v_stage,
    &vb_t, &vb_xt, vb_pg, vb_list, &vb_count
};

/* Quiet every callee: no players, no records, the service switch
 * RELEASED - a zeroed port byte would read as held and send the
 * service path into its freeze loop - and a heartbeat that differs
 * so the deadman resets rather than counting. */
static void vb_base(void)
{
    memset(mem, 0, 0x10000u);
    memset(&v_stage, 0, sizeof v_stage);
    memset(&p_stage, 0, sizeof p_stage);
    memset(vb_list, 0xFF, sizeof vb_list);
    vb_count = 0;
    sis_halt_count = 0;
    sis_deadman_count = 0;
    sis_watchdog_pets = 0;
    sis_watchdog_hook = 0;

    mem[V_SPORT] = 0x7F;          /* service released */
    mem[V_SPREV] = 0x7F;
    mem[V_SSTATE] = 0x7F;
    mem[V_PAUX + 4u] = 0xFF;      /* park the aux clock */
    mem[V_CREC + 4u] = 0xFF;      /* and the tick record */
    mem[V_INNER] = 0x80;          /* negative: $26D4E returns at once */
    wr_l(V_SP, 0);                /* an empty patch stack */
    wr_w(V_SNDW, 0xFFFF);         /* skip the sound arm */
    mem[V_HEART] = 1;
    mem[V_SEEN] = 0;              /* differ: the deadman resets */
    mem[V_BUILD] = 0;             /* skip the display build */

    vb_t.b0 = V_BB0;
    /* idmap went with the field: $1F0E2 is past the 0x10000 the
     * per-case clears cover and stays calloc-zero, as V_BIDMAP was. */
    vb_t.f0ba = V_BF0BA;
    vb_t.t1658 = V_B1658;
    vb_t.ta09c = V_BA09C;
    /* THE TABLE IS IN THE IMAGE, since an entry is an address that
     * sis_extents reads through SIS_AT. Staged above everything the
     * V_ layout uses, and restaged here because vb_base clears the
     * whole image. All eight entries name the same quiet record, the
     * way the pointer array did. */
    wr_l(V_EXTTAB + 0x00u, V_EXTREC);
    wr_l(V_EXTTAB + 0x04u, V_EXTREC);
    wr_l(V_EXTTAB + 0x08u, V_EXTREC);
    wr_l(V_EXTTAB + 0x0Cu, V_EXTREC);
    wr_l(V_EXTTAB + 0x10u, V_EXTREC);
    wr_l(V_EXTTAB + 0x14u, V_EXTREC);
    wr_l(V_EXTTAB + 0x18u, V_EXTREC);
    wr_l(V_EXTTAB + 0x1Cu, V_EXTREC);
    /* THE TYPE-1 AND TYPE-2 TABLES AT THEIR OWN ADDRESSES, which
     * is where both their readers look: $1EFF6 and $1EFFE are
     * instruction operands in $26F3E, $1B12A and eleven more.
     * Both named V_EXTTAB before, and the builder's own `effe`
     * named V_BEFFE - a third address, staged with nothing. Two
     * entries each, which is all either table has. */
    wr_l(SIS_EXTAB_T1_ADDR + 0x00u, V_EXTREC);
    wr_l(SIS_EXTAB_T1_ADDR + 0x04u, V_EXTREC);
    wr_l(SIS_EXTAB_T2_ADDR + 0x00u, V_EXTREC);
    wr_l(SIS_EXTAB_T2_ADDR + 0x04u, V_EXTREC);
    vb_xt.f006 = V_EXTTAB;
    vb_xt.f07a = V_EXTTAB;
    vb_xt.f096 = V_EXTTAB;
    vb_xt.f0ba = V_EXTTAB;
    vb_xt.f016 = V_EXTTAB;
    vb_xt.w1658 = V_EXTREC;
    vb_pg[0].fa = vb_fa;
    vb_pg[0].fe = vb_fe;
    vb_pg[0].f6 = vb_f6;
    vb_pg[0].ix = vb_ix;
    vb_pg[0].ib = vb_ib;
    vb_pg[1] = vb_pg[0];
}

/* A descriptor that makes bios_classify answer 1, plus credits.
 * bios_budget then moves every credit across and answers
 * credits * 12. */
static void vb_cost1(uint8_t cred)
{
    wr_l(V_SCTL, V_SDESC);
    mem[V_SDESC + 0x0Au] = 0;
    mem[V_SDESC + 0x0Bu] = 0xFF;
    mem[V_SCRED] = cred;
    mem[V_SSPARE] = 0;
}

static void t_28788(void)
{
    /* The latch, clear and set. */
    vb_base();
    wr_l(V_FRAMES, 7);
    wr_w(V_VSCR, 0x1234);
    wr_w(V_FLIP, 0x0055);
    wr_w(V_VOPT, 0x00AA);
    sis_28788(&vbctx);
    check(rd_l(V_FRAMES) == 7, "28788 a clear latch leaves the frame count");
    check(rd_w(V_HSCR) == 0, "28788 a clear latch leaves the scroll copy");
    check(rd_w(V_VOPT) == 0x00AA, "28788 a clear latch leaves the option");

    vb_base();
    mem[V_VLATCH] = 1;
    wr_l(V_FRAMES, 7);
    wr_w(V_VSCR, 0x1234);
    wr_w(V_FLIP, 0x0055);
    wr_w(V_VOPT, 0x00AA);
    sis_28788(&vbctx);
    check(rd_l(V_FRAMES) == 8, "28788 the latch bumps the frame count");
    check(rd_w(V_HSCR) == 0x1234, "28788 the latch copies the scroll");
    check(rd_w(V_VOPT) == 0x0055, "28788 the latch takes the flipped word");
    check(mem[V_VLATCH] == 0, "28788 the latch clears itself");

    /* The three registers publish every frame. */
    vb_base();
    wr_w(V_HSCR, 0x2222);
    wr_w(V_VOPT, 0x3333);
    wr_w(V_RV, 0xFFFF);
    sis_28788(&vbctx);
    check(rd_w(V_RH) == 0x2222, "28788 publishes the horizontal scroll");
    check(rd_w(V_RV) == 0, "28788 clears the vertical register");
    check(rd_w(V_ROPT) == 0x3333, "28788 publishes the option word");

    /* The two witnessed BIOS calls go out once each, in order. */
    vb_base();
    sis_28788(&vbctx);
    check(v_stage.n == 2, "28788 witnesses two BIOS calls");
    check(v_stage.entry == BIOS_VBL_B, "28788 the second is 4CA0");

    /* The watchdog is petted once a frame. */
    vb_base();
    sis_28788(&vbctx);
    check(sis_watchdog_pets == 1, "28788 pets the watchdog once");

    /* The deadman: a moved heartbeat resets, a still one counts,
     * 20 is safe and past it spins. */
    vb_base();
    mem[V_HEART] = 0x42;
    mem[V_SEEN] = 0x41;
    mem[V_DEAD] = 19;
    sis_28788(&vbctx);
    check(mem[V_SEEN] == 0x42, "28788 a moved heartbeat is caught up");
    check(mem[V_DEAD] == 0, "28788 and the deadman counter resets");

    vb_base();
    mem[V_HEART] = 0x42;
    mem[V_SEEN] = 0x42;
    mem[V_DEAD] = 5;
    sis_28788(&vbctx);
    check(mem[V_DEAD] == 6, "28788 a still heartbeat bumps the counter");
    check(sis_deadman_count == 0, "28788 and does not spin");

    vb_base();
    mem[V_HEART] = 0x42;
    mem[V_SEEN] = 0x42;
    mem[V_DEAD] = 19;
    sis_28788(&vbctx);
    check(mem[V_DEAD] == 20, "28788 a counter of 20 is still safe");
    check(sis_deadman_count == 0, "28788 20 does not spin");

    vb_base();
    mem[V_HEART] = 0x42;
    mem[V_SEEN] = 0x42;
    mem[V_DEAD] = 20;
    sis_28788(&vbctx);
    check(sis_deadman_count == 1, "28788 past 20 reaches the deadman");

    /* The sound arm: -1 skips it entirely. */
    vb_base();
    wr_w(V_SNDW, 0xFFFF);
    mem[V_SNDF] = 0x5A;
    sis_28788(&vbctx);
    check(mem[V_SNDF] == 0x5A, "28788 a word of -1 skips the sound arm");

    /* A cost of 1 with five credits makes bios_budget answer 60.
     * Only a STRICTLY greater answer rings; a strictly lower one
     * just stores; equal does neither. */
    vb_base();
    vb_cost1(5);
    wr_w(V_SNDW, 10);
    sis_28788(&vbctx);
    check(rd_w(V_SNDW) == 60, "28788 a lower cell takes the answer");
    check(mem[V_LATCH] == 0x41, "28788 and a greater answer rings 41");

    vb_base();
    vb_cost1(5);
    wr_w(V_SNDW, 100);
    sis_28788(&vbctx);
    check(rd_w(V_SNDW) == 60, "28788 a higher cell is lowered");
    check(mem[V_LATCH] == 0, "28788 and a lower answer rings nothing");

    vb_base();
    vb_cost1(5);
    wr_w(V_SNDW, 60);
    sis_28788(&vbctx);
    check(rd_w(V_SNDW) == 60, "28788 an equal cell is left alone");
    check(mem[V_LATCH] == 0, "28788 an equal answer rings nothing");

    /* A zero answer clears the flag byte on its way past. */
    vb_base();
    vb_cost1(0);
    mem[V_SNDF] = 0x5A;
    wr_w(V_SNDW, 10);
    sis_28788(&vbctx);
    check(mem[V_SNDF] == 0, "28788 a zero answer clears the flag byte");

    /* The display gate. */
    vb_base();
    mem[V_BUILD] = 0;
    wr_w(V_FLIP, 0x0066);
    wr_w(V_VOPT, 0x00BB);
    sis_28788(&vbctx);
    check(rd_w(V_VOPT) == 0x00BB, "28788 a clear build byte skips the republish");

    vb_base();
    mem[V_BUILD] = 1;
    wr_w(V_FLIP, 0x0066);
    wr_w(V_VOPT, 0x00BB);
    sis_28788(&vbctx);
    check(rd_w(V_VOPT) == 0x0066, "28788 a set build byte republishes");
    check(rd_w(V_ROPT) == 0x0066, "28788 and forwards it to the register");
}

/* ---------------- $10116 ---------------- */

#define V_ACK 0x8D00u
#define V_C16 0x8D02u
#define V_C14 0x8D03u
#define V_SPMARK 0x8D04u

static const struct sis_vbl_entry vectx = {
    V_ACK, V_C16, V_C14, V_SPMARK, &vbctx
};

static void t_10116(void)
{
    /* Both counters bump, and they are bytes. */
    vb_base();
    wr_w(V_ACK, 0x1234);
    wr_l(V_SPMARK, 0xFFFFFFFFu);
    sis_stack_value = 0x401000;
    sis_10116(&vectx);
    check(rd_w(V_ACK) == 0, "10116 acknowledges the interrupt");
    check(mem[V_C16] == 1, "10116 bumps the first counter");
    check(mem[V_C14] == 1, "10116 bumps the second counter");

    vb_base();
    wr_l(V_SPMARK, 0xFFFFFFFFu);
    sis_stack_value = 0x401000;
    mem[V_C16] = 0xFF;
    mem[V_C14] = 0x10;
    sis_10116(&vectx);
    check(mem[V_C16] == 0, "10116 the first counter wraps as a byte");
    check(mem[V_C14] == 0x11, "10116 and the other carries on");

    /* The low-water mark: below stores, above survives, equal does
     * not rewrite. */
    vb_base();
    wr_l(V_SPMARK, 0x7FFFFFFF);
    sis_stack_value = 0x401000;
    sis_10116(&vectx);
    check(rd_l(V_SPMARK) == 0x401000, "10116 a higher mark is replaced");

    vb_base();
    wr_l(V_SPMARK, 0x400800);
    sis_stack_value = 0x401000;
    sis_10116(&vectx);
    check(rd_l(V_SPMARK) == 0x400800, "10116 a lower mark survives");

    vb_base();
    wr_l(V_SPMARK, 0x401000);
    sis_stack_value = 0x401000;
    sis_10116(&vectx);
    check(rd_l(V_SPMARK) == 0x401000, "10116 an equal mark is not rewritten");

    /* $28788 really ran underneath. */
    vb_base();
    wr_l(V_SPMARK, 0xFFFFFFFFu);
    sis_stack_value = 0x401000;
    mem[V_HEART] = 0x42;
    mem[V_SEEN] = 0x41;
    sis_10116(&vectx);
    check(mem[V_SEEN] == 0x42, "10116 ran 28788, which caught the heartbeat up");
    check(sis_watchdog_pets == 1, "10116 and 28788 petted the watchdog");
}

/* The tilt accumulator. Its three callees are the real ones:
 * the fold byte it reads IS the debounce's state cell, so the
 * fixture stages the port and the collapse that lands the byte
 * it wants there, and the two deltas arrive through the effort
 * pick from a staged slot rather than being poked in. */
#define T_W0 SIS_TILT_W0
#define T_W1 SIS_TILT_W1
/* THE REAL EFFORT CELLS AND THE REAL PLAYER PAIR, because sis_180be
 * takes no context: all four are instruction literals inside $180BE
 * and the port reads them from the map. These were a host-local
 * $E04/$E06 and $1000/$1100, and $28468 reads the pick back through
 * its own `db`/`da` fields, so the write and the read have to meet at
 * the same addresses. The image is calloc'd past SIS_CELLS_ADDR, which
 * is above both, so nothing had to grow. */
#define T_DB SIS_EFFORTPAIR_ADDR
#define T_DA (SIS_EFFORTPAIR_ADDR + 2u)
#define T_S0 SIS_SLOTS_ADDR
#define T_S1 (SIS_SLOTS_ADDR + 0xE2u)


static int32_t tilt(int16_t w0, int16_t w1, uint8_t a, uint8_t b,
                    uint8_t fold)
{
    wr_w(T_W0, (uint16_t)w0);
    wr_w(T_W1, (uint16_t)w1);
    /* prev 0 against state $FF is the collapse the debounce's own
     * differential measured: the state comes out as the port. */
    mem[V_PORT] = fold;
    mem[V_PREV] = 0;
    mem[V_STATE] = 0xFF;
    mem[V_EDGES] = 0;
    /* THE DELTAS COME FROM THE TRACKBALL PORT, as they do on the
     * board. Staging +$C6 and +$C7 directly no longer works and never
     * should have: sis_1ac18 runs first and WRITES those two cells,
     * and it reaches them at SIS_SLOTS_ADDR - the same block
     * sis_180be then reads. This fixture used to put the ball records
     * at 0x0000, a second block the machine does not have, so the
     * clobber never happened and the arithmetic was measured against
     * a layout that cannot occur.
     *
     * ball_axis takes sample less prev into the delta cell, so with
     * the prevs clear a port byte lands unchanged: +$3 feeds +$C6 and
     * +$1 feeds +$C7. */
    mem[T_S0 + 0xC8u] = 0;
    mem[T_S0 + 0xC9u] = 0;
    mem[V_BPORT + 1u] = b;
    mem[V_BPORT + 3u] = a;
    mem[T_S1 + 0xC6u] = 0;
    mem[T_S1 + 0xC7u] = 0;
    mem[T_S1 + 0xC8u] = 0;
    mem[T_S1 + 0xC9u] = 0;
    mem[V_BPORT + 5u] = 0;
    mem[V_BPORT + 7u] = 0;
    return sis_28468();
}

static void t_28468(void)
{
    int32_t f;


    /* The clamp and the wrap both fire, in that order: $100 is
     * clamped to $40 and then wrapped down to $28, and -$100 the
     * other way. Each word's wrap clears its own flag bit. */
    f = tilt(0x100, (int16_t)0xFF00, 0, 0, 3);
    check((int16_t)rd_w(T_W0) == 0x28,
          "28468 $100 clamps to $40 and wraps to $28");
    check((int16_t)rd_w(T_W1) == -0x28, "28468 and -$100 the other way");
    check(f == (int32_t)(int16_t)0xA003u,
          "28468 both wraps clear their flag bits");

    /* A fold byte with both low bits clear takes bits 0 and 1 out
     * of the answer, and a still trackball moves nothing. */
    f = tilt(0, 0, 0, 0, 0);
    check(rd_w(T_W0) == 0 && rd_w(T_W1) == 0,
          "28468 a still trackball moves nothing");
    check(f == (int32_t)(int16_t)0xF000u,
          "28468 the fold byte's low bits clear 0 and 1");
    check(mem[V_STATE] == 0, "28468 and the fold byte came from the debounce");

    /* The rotation: the first word takes -(a+b) and the second
     * a-b. With both deltas 10 the second comes out zero, the
     * first dominates, and the snap zeroes the second. */
    f = tilt(0, 0, 10, 10, 3);
    check((int16_t)rd_w(T_W0) == -20, "28468 the first word takes -(a+b)");
    check(rd_w(T_W1) == 0, "28468 and the snap zeroes the second");
    check(f == (int32_t)(int16_t)0xF003u, "28468 with no wrap and no fold");

    /* The mirror: a of 10 against b of -10 zeroes the FIRST
     * delta instead, and the snap goes the other way. */
    (void)tilt(0, 0, 10, 0xF6, 3);
    check(rd_w(T_W0) == 0, "28468 the snap zeroes the first");
    check((int16_t)rd_w(T_W1) == 20, "28468 and the second takes a-b");

    /* Neither side more than twice the other: BOTH move. A port
     * that always snapped would lose one of them. */
    (void)tilt(0, 0, 10, 0, 3);
    check((int16_t)rd_w(T_W0) == -10, "28468 an even pair keeps both deltas");
    check((int16_t)rd_w(T_W1) == 10, "28468 and the second with it");

    /* The wrap follows what the delta ADDS UP TO: $14 plus the
     * a-b of 20 is $28, which wraps to $10 and clears bit 15. */
    f = tilt(0, 0x14, 10, 0xF6, 3);
    check((int16_t)rd_w(T_W1) == 0x10,
          "28468 the wrap follows the delta over $18");
    check(f == 0x7003, "28468 and clears bit 15");
}

int main(void)
{
    /* Past the highest map cell these tests touch: the object records
     * at $400A9C, which sis_18dca reads out of the map, above the
     * display queue at $400408 that sis_26b88 does. Demand-paged, so
     * the untouched middle costs nothing and the per-case clears still
     * cover only the low 0x10000 plus the named cells. */
    /* PAST THE HARDWARE PORTS, not just the records: the debounce
     * and trackball reads are at $F60001 and $F20000 now that
     * their contexts are gone. calloc, so the untouched pages
     * cost address space rather than memory. */
    mem = calloc(SIS_INPORT_ADDR + 0x10u, 1u);
    /* The base SIS_AT adds for a routine that takes no `mem`. */
    sis_host_image = mem;
    if (mem == NULL) {
        printf("no memory for image\n");
        return 1;
    }
    t_10116();
    t_28788();
    t_28972();
    t_28a96();
    t_28d02();
    t_18dca();
    t_1ac18();
    t_26b88();
    t_26bee();
    t_26c78();
    t_288f8();
    t_2893c();
    t_28c38();
    t_26d4e();
    t_26d8a();
    t_28468();
    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        free(mem);
        return 1;
    }
    printf("all vblank tests pass\n");
    free(mem);
    return 0;
}
