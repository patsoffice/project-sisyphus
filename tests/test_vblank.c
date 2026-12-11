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
#include <string.h>

#include "vblank.h"

static uint8_t mem[0x1000];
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

    memset(mem, 0, sizeof mem);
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
    sis_26bee(mem, &actx);
    check(mem[V_REC + 112u] == 0xFF, "26bee FF leaves the index");
    check(rd_w(V_OLO) == 0, "26bee FF publishes nothing");

    /* The +216 gate suppresses the arm. */
    base(1);
    mem[V_REC + 112u] = 4;
    mem[V_REC + 216u] = 1;
    sis_26bee(mem, &actx);
    check(mem[V_REC + 112u] == 4, "26bee gate leaves the index");
    check(rd_w(V_OLO) == 0, "26bee gate publishes nothing");

    /* Shift by 2: index 4 lands on offset 2. */
    base(1);
    mem[V_REC + 112u] = 4;
    sis_26bee(mem, &actx);
    check(rd_w(V_OLO) == tab_lo_at(2), "26bee index 4 reads offset 2");
    check(mem[V_REC + 112u] == 5, "26bee advances the index");

    /* Indices 4 to 7 share offset 2. */
    base(1);
    mem[V_REC + 112u] = 7;
    sis_26bee(mem, &actx);
    check(rd_w(V_OLO) == tab_lo_at(2), "26bee index 7 still offset 2");

    /* The flag picks the second table and the second cell. */
    base(1);
    mem[V_REC + 112u] = 4;
    mem[V_REC + 25u] = 1;
    sis_26bee(mem, &actx);
    check(rd_w(V_OHI) == rd_w(V_THI + 2u), "26bee flag picks the high pair");
    check(rd_w(V_OLO) == 0, "26bee flag leaves the low cell");

    /* 63 wraps, 62 does not. */
    base(1);
    mem[V_REC + 112u] = 63;
    sis_26bee(mem, &actx);
    check(mem[V_REC + 112u] == 0, "26bee wraps at 63");

    base(1);
    mem[V_REC + 112u] = 62;
    sis_26bee(mem, &actx);
    check(mem[V_REC + 112u] == 63, "26bee 62 goes to 63");

    /* Two players, 226 bytes apart. */
    base(2);
    mem[V_REC + 112u] = 4;
    mem[V_REC + SIS_ANIM_STRIDE + 112u] = 8;
    sis_26bee(mem, &actx);
    check(mem[V_REC + 112u] == 5, "26bee player 0 advances");
    check(mem[V_REC + SIS_ANIM_STRIDE + 112u] == 9,
          "26bee player 1 advances");

    /* A count of zero does nothing at all. */
    base(0);
    mem[V_REC + 112u] = 4;
    sis_26bee(mem, &actx);
    check(mem[V_REC + 112u] == 4, "26bee a count of 0 runs no arm");
}

static void t_26c78(void)
{
    base(1);
    mem[V_REC + 113u] = 0xFF;
    sis_26c78(mem, &actx);
    check(mem[V_REC + 113u] == 0xFF, "26c78 FF leaves the index");

    /* No +216 gate here: the staging that stopped $26BEE must not
     * stop this one. */
    base(1);
    mem[V_REC + 113u] = 4;
    mem[V_REC + 216u] = 1;
    sis_26c78(mem, &actx);
    check(mem[V_REC + 113u] == 5, "26c78 ignores the +216 gate");

    /* Shift by 1: index 4 lands on offset 4, not 2. */
    base(1);
    mem[V_REC + 113u] = 4;
    sis_26c78(mem, &actx);
    check(rd_w(V_OLO) == tab_lo_at(4), "26c78 index 4 reads offset 4");

    base(1);
    mem[V_REC + 113u] = 5;
    sis_26c78(mem, &actx);
    check(rd_w(V_OLO) == tab_lo_at(4), "26c78 index 5 shares offset 4");

    base(1);
    mem[V_REC + 113u] = 6;
    sis_26c78(mem, &actx);
    check(rd_w(V_OLO) == tab_lo_at(6), "26c78 index 6 moves to offset 6");

    /* Bound 31, not 63. */
    base(1);
    mem[V_REC + 113u] = 31;
    sis_26c78(mem, &actx);
    check(mem[V_REC + 113u] == 0, "26c78 wraps at 31");

    base(1);
    mem[V_REC + 113u] = 30;
    sis_26c78(mem, &actx);
    check(mem[V_REC + 113u] == 31, "26c78 30 goes to 31");

    /* 63 is past this bound where it was the last index above. */
    base(1);
    mem[V_REC + 113u] = 63;
    sis_26c78(mem, &actx);
    check(mem[V_REC + 113u] == 0, "26c78 wraps an index of 63 too");

    /* $80 sign-extends negative: it reads 128 bytes BELOW the table
     * and the signed wrap test never fires. */
    base(1);
    mem[V_REC + 113u] = 0x80;
    sis_26c78(mem, &actx);
    check(rd_w(V_OLO) == tab_lo_at(-128),
          "26c78 index 80 reads below the table");
    check(mem[V_REC + 113u] == 0x81, "26c78 a negative index never wraps");
}

int main(void)
{
    t_26bee();
    t_26c78();
    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all vblank tests pass\n");
    return 0;
}
