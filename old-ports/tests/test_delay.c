/* Host tests for src/delay.c. Same feeder trick as the frame test:
 * the waiter needs a tick source. One run shows the full count, one
 * the master-mismatch abort after a single wait, one that the
 * comparison is against the whole master WORD and not just the byte
 * the snapshot came from, and one that a negative count waits zero
 * times. */
// NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp)
#define _POSIX_C_SOURCE 199309L
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "delay.h"

static volatile uint8_t tick;
static volatile uint8_t counter;
static int stop_feeder;

static void nap(void)
{
    struct timespec ts = {0, 5000000};

    nanosleep(&ts, 0);
}

static void *feeder(void *arg)
{
    int n;

    (void)arg;
    for (n = 0; n < 200 && !stop_feeder; n++) {
        nap();
        tick = 1;
    }
    return 0;
}

int main(void)
{
    pthread_t th;
    /* The two bytes of the master-state word, big endian - $400390
     * and $400391 on the cartridge. */
    static volatile uint8_t master[2];
    int failures = 0;

    master[0] = 0;
    master[1] = 3;

    tick = 0;
    counter = 0;
    stop_feeder = 0;
    if (pthread_create(&th, 0, feeder, 0) != 0) {
        printf("FAIL thread spawn\n");
        return 1;
    }

    sis_delay(4, &tick, &counter, master);
    if (counter != 4u) {
        printf("FAIL full run: counter=%u want 4\n", counter);
        failures++;
    } else {
        printf("ok full delay ran 4 frames\n");
    }

    /* $28DC0 snapshots the LOW byte but $28DD4 compares the whole
     * WORD, so a non-zero high byte aborts after a single wait even
     * though the low byte is what the snapshot came from and never
     * changed. A port comparing byte against byte runs all four. */
    master[0] = 1;
    master[1] = 3;
    sis_delay(4, &tick, &counter, master);
    if (counter != 5u) {
        printf("FAIL word compare: counter=%u want 5\n", counter);
        failures++;
    } else {
        printf("ok the compare is against the whole master word\n");
    }

    /* $28DD2 sign extends the snapshot, so a low byte of $80 or
     * over becomes $FF80 and no zero-high-byte word can equal it.
     * An unsigned snapshot would match and run all four. */
    master[0] = 0;
    master[1] = 0x80;
    sis_delay(4, &tick, &counter, master);
    if (counter != 6u) {
        printf("FAIL sign extend: counter=%u want 6\n", counter);
        failures++;
    } else {
        printf("ok a negative low byte never matches\n");
    }

    /* $28DBC reads the count with move.w and $28DE2 loops on bgt,
     * so a negative count waits zero times rather than the 65535
     * an unsigned one would. */
    master[0] = 0;
    master[1] = 3;
    sis_delay(-1, &tick, &counter, master);
    if (counter != 6u) {
        printf("FAIL negative count: counter=%u want 6\n", counter);
        failures++;
    } else {
        printf("ok a negative count waits zero times\n");
    }

    stop_feeder = 1;
    pthread_join(th, 0);
    if (failures != 0) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all delay tests pass\n");
    return 0;
}
