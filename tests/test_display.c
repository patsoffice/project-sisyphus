/* Host parity tests for the src/display.c sprite emitter.
 * Expected triplets come from the independent Python model in
 * /tmp/emit_model.py, which implements the same two script
 * formats from the decompile: plain, counted (0xFF), and
 * flipped-plain rows. */
#include <stdint.h>
#include <stdio.h>

#include "display.h"

/* The base SIS_AT adds on a host: sis_emit_sprite reads its record
 * absolutely now, so the fixture's image has to BE that base rather
 * than be handed over as an argument. */
extern uint8_t *sis_host_image;

static int failures = 0;

static void check_row(const char *label, int row,
                      const uint16_t got[3],
                      const uint16_t want[3])
{
    if (got[0] == want[0] && got[1] == want[1] && got[2] == want[2]) {
        printf("ok %s row %d -> %04x %04x %04x\n", label, row,
               got[0], got[1], got[2]);
    } else {
        printf("FAIL %s row %d: got %04x %04x %04x want %04x %04x %04x\n",
               label, row, got[0], got[1], got[2],
               want[0], want[1], want[2]);
        failures++;
    }
}

/* No `mem`: sis_emit_sprite reads the record absolutely now, and this
 * fixture's image is the SIS_AT base. */
static void run_case(const char *label, uint32_t spr,
                     int16_t dx, int16_t dy, uint16_t flags,
                     const uint16_t want[][3], int nrows)
{
    static uint16_t fa[16];
    static uint16_t fe[16];
    static uint16_t f6[16];
    static int16_t ib[16];
    uint16_t count = 0;
    struct sis_emit e = { fa, fe, f6, ib, &count };
    int i;

    sis_emit_sprite(spr, dx, dy, flags, &e);
    if (count != (uint16_t)nrows) {
        printf("FAIL %s: count got %u want %d\n", label, count, nrows);
        failures++;
        return;
    }
    printf("ok %s count %u\n", label, count);
    for (i = 0; i < nrows; ++i) {
        uint16_t got[3] = { fa[i], fe[i], f6[i] };
        uint16_t w[3] = { want[i][0], want[i][1], want[i][2] };

        check_row(label, i, got, w);
        if (ib[i] != i) {
            printf("FAIL %s row %d: index got %d want %d\n",
                   label, i, ib[i], i);
            failures++;
        }
    }
}

int main(void)
{
    static uint8_t mem[256] = { 0 };
    static const uint16_t plain[][3] = {
        { 0x2A01, 0x01A0, 0x0363 },
        { 0x2A02, 0x02A0, 0x0363 }
    };
    static const uint16_t counted[][3] = {
        { 0x1301, 0x0260, 0x0429 },
        { 0x1405, 0x0360, 0x0420 }
    };
    static const uint16_t flipped[][3] = {
        { 0x2A01, 0x01A0, 0x8363 },
        { 0x2A02, 0x00A0, 0x8363 }
    };
    struct sis_emit e;
    static uint16_t fa[16];
    static uint16_t fe[16];
    static uint16_t f6[16];
    static int16_t ib[16];
    uint16_t count = 9;

    sis_host_image = mem;
    /* Sprite at 0x20: sx=4, sy=6, script long at +8. */
    mem[0x20] = 4;
    mem[0x21] = 6;
    /* Plain script at 0x80: count 2, pens 0x201, 0x202. */
    mem[0x80] = 2;
    mem[0x81] = 1;
    mem[0x82] = 3;
    mem[0x83] = 5;
    mem[0x84] = 0x02;
    mem[0x85] = 0x01;
    mem[0x86] = 0x02;
    mem[0x87] = 0x02;
    /* Counted script at 0x90. */
    mem[0x90] = 0xFF;
    mem[0x91] = 0;
    mem[0x92] = 2;
    mem[0x93] = 7;
    mem[0x94] = 9;
    mem[0x95] = 11;
    mem[0x96] = 0x03;
    mem[0x97] = 0x01;
    mem[0x98] = 0x00;
    mem[0x99] = 0x00;
    mem[0x9A] = 0x04;
    mem[0x9B] = 0x05;
    mem[0x9C] = 0x06;

    mem[0x28] = 0;
    mem[0x29] = 0;
    mem[0x2A] = 0;
    mem[0x2B] = 0x80;
    run_case("plain", 0x20, 8, 16, 0x2800, plain, 2);

    mem[0x28] = 0;
    mem[0x29] = 0;
    mem[0x2A] = 0;
    mem[0x2B] = 0x90;
    run_case("counted", 0x20, 8, 16, 0x1000, counted, 2);

    mem[0x2B] = 0x81;
    run_case("flipped", 0x20, 8, 16, 0x2800, flipped, 2);

    /* Skip pointer leaves cursors and count untouched. */
    e.fa = fa;
    e.fe = fe;
    e.f6 = f6;
    e.ib = ib;
    e.count = &count;
    sis_emit_sprite(SIS_EMIT_SKIP, 8, 16, 0x2800, &e);
    /* count is writable through e.count inside the callee, so
     * this check is live; cppcheck only sees this function. */
    // cppcheck-suppress knownConditionTrueFalse
    if (count != 9) {
        printf("FAIL skip: count moved to %u\n", count);
        failures++;
    } else {
        printf("ok skip leaves count\n");
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all display tests pass\n");
    return 0;
}
