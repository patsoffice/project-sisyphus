/* Host parity test for src/rand.c. Vectors come from an independent
 * Python model written straight from the disassembly, plus two
 * hand-traced cases (bound 1 and 2 from a zero state). */
#include <stdint.h>
#include <stdio.h>

#include "rand.h"

static int failures = 0;

static void check(uint16_t n, uint16_t seed, uint16_t want_r,
                  uint16_t want_s, const char *label)
{
    uint16_t state = seed;
    uint16_t got = sis_rand(&state, n);

    if (got != want_r || state != want_s) {
        printf("FAIL %s: n=%u seed=%u: got r=%u s=%u, want r=%u s=%u\n",
               label, n, seed, got, state, want_r, want_s);
        failures++;
    } else {
        printf("ok %s: n=%u -> r=%u s=%u\n", label, n, got, state);
    }
}

int main(void)
{
    /* Hand-traced: a zero state still advances through 0x40. */
    check(1, 0, 0, 1, "bound-1-zero-seed");
    check(2, 0, 0, 2, "bound-2-zero-seed");

    /* Model chain from seed 0x1234. */
    check(0x64, 0x1234, 0x26, 0x1A26, "chain-100-a");
    check(0x64, 0x1A26, 0x3C, 0x133C, "chain-100-b");
    check(0x06, 0x133C, 0x02, 0x99E2, "chain-6");
    check(0x100, 0x99E2, 0xEC, 0xC5EC, "chain-256");
    check(0x07, 0xC5EC, 0x02, 0x2F62, "chain-7");
    check(0x01, 0x2F62, 0x00, 0x5EC5, "chain-1");
    /* A ZERO BOUND RETURNS THE STEPPED STATE, which is what the ROM
     * does and what this vector used to deny: it wanted 0, matching a
     * divergence rand.h called unreachable while src/t6g.c carried a
     * second, faithful port that modelled it. The ports are merged and
     * the expectation follows the machine. The state half of the
     * vector is unchanged, which says the step itself did not move. */
    check(0x00, 0x5EC5, 0xBD8A, 0xBD8A, "chain-0");
    check(0x7FFF, 0xBD8A, 0x37E5, 0x37E5, "chain-32767");

    /* Bound 1 always yields 0 while still stepping the state. */
    {
        const uint16_t seeds[] = {1, 0x1234, 0xFFFF, 0x8000};
        unsigned int i;

        for (i = 0; i < 4; i++) {
            uint16_t state = seeds[i];
            uint16_t got = sis_rand(&state, 1);

            /* 0xFFFF is a fixed point for bound 1, so only the
             * result is asserted here; stepping is covered by
             * the KAT chain above. */
            if (got != 0) {
                printf("FAIL bound-1-always-0: seed=%u got=%u\n",
                       seeds[i], got);
                failures++;
            }
        }
        printf("ok bound-1-always-0\n");
    }

    /* Results stay under the bound across a sweep. */
    {
        uint16_t state = 0xACE1;
        uint16_t n;

        for (n = 1; n < 200; n++) {
            uint16_t got = sis_rand(&state, n);

            if (got >= n) {
                printf("FAIL under-bound: n=%u got=%u\n", n, got);
                failures++;
                break;
            }
        }
        printf("ok under-bound sweep\n");
    }

    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all rand tests pass\n");
    return 0;
}
