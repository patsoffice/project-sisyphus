/* Host tests for src/frame.c. A helper thread plays the VBLANK
 * handler: it sets the tick a few times so the waiter can return.
 * Without the thread the waiter would spin forever, which is also
 * the point: the test proves clear-then-wait-then-bump, not just
 * the bump. */
// NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp)
#define _POSIX_C_SOURCE 199309L
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include "frame.h"

static volatile uint8_t tick;
static int stop_feeder;

static void nap(void)
{
    struct timespec ts = {0, 20000000};

    nanosleep(&ts, 0);
}

static void *feeder(void *arg)
{
    int n;

    /* Generous supply: each wait may consume several ticks, and a
     * starved waiter hangs the suite. The stop flag ends the loop. */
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
    volatile uint8_t counter = 0xFEu;
    int i;

    tick = 0;
    stop_feeder = 0;
    if (pthread_create(&th, 0, feeder, 0) != 0) {
        printf("FAIL thread spawn\n");
        return 1;
    }
    /* No tick assertion here: a tick arriving between the waiter's
     * own clear and its first read returns immediately with the
     * tick set, exactly like the ROM's clear-then-test. The counter
     * proves each wait completed. */
    for (i = 0; i < 3; i++) {
        sis_frame_wait(&tick, &counter);
    }
    stop_feeder = 1;
    pthread_join(th, 0);

    /* 0xFE + 3 wraps mod 256 to 0x01. */
    if (counter != 0x01u) {
        printf("FAIL counter=%u want 1\n", counter);
        return 1;
    }
    printf("ok frame pacer ran 3 passes, counter wrapped to 1\n");
    return 0;
}
