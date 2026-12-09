/* Host tests for src/delay.c. Same feeder trick as the frame test:
 * the waiter needs a tick source. One run shows the full count,
 * one shows the master-mismatch abort after a single wait. */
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
    volatile uint8_t master = 3;
    int failures = 0;

    tick = 0;
    counter = 0;
    stop_feeder = 0;
    if (pthread_create(&th, 0, feeder, 0) != 0) {
        printf("FAIL thread spawn\n");
        return 1;
    }

    sis_delay(4, &tick, &counter, &master, 3);
    if (counter != 4u) {
        printf("FAIL full run: counter=%u want 4\n", counter);
        failures++;
    } else {
        printf("ok full delay ran 4 frames\n");
    }

    master = 7;
    sis_delay(4, &tick, &counter, &master, 3);
    if (counter != 5u) {
        printf("FAIL abort: counter=%u want 5\n", counter);
        failures++;
    } else {
        printf("ok mismatch aborts after one wait\n");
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
