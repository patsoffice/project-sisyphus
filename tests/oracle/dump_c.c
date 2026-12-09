/* Oracle replayer: run sis_orient over pinned inputs on a
 * full-address-space image (ROM blob at 0, slot at workRam
 * offset) and dump 73 output bytes per record. Usage:
 * dump_c <rom> <inputs> <outputs>. */
// NOLINTNEXTLINE(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp)
#define _POSIX_C_SOURCE 200809L

#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "phys.h"

#define IMG_SIZE 0x402000u
#define SLOT_OFF 0x1200u
#define GM_OFF 0x394u
#define REC_IN 214
#define REC_OUT 73

/* Trap landing pad: trap-input records (see the skip file)
 * raise SIGFPE instead of returning. The harness logs the
 * record and emits a canary so the sweep completes; the
 * port itself stays trap-faithful and those records are
 * never compared. */
static sigjmp_buf trapbuf;

static void on_trap(int sig)
{
    (void)sig;
    siglongjmp(trapbuf, 1);
}

int main(int argc, char **argv)
{
    static uint8_t *image;
    FILE *fin;
    FILE *fout;
    FILE *from;
    long n;
    long i;

    if (argc != 4) {
        printf("usage: dump_c <rom> <inputs> <outputs>\n");
        return 1;
    }
    image = calloc(IMG_SIZE, 1);
    if (!image) {
        printf("oom\n");
        return 1;
    }
    from = fopen(argv[1], "rb");
    if (!from) {
        printf("no rom: %s\n", argv[1]);
        return 1;
    }
    n = (long)fread(image, 1, IMG_SIZE, from);
    (void)fclose(from);
    if (n <= 0x24ADE) {
        printf("rom too small: %ld\n", n);
        return 1;
    }
    fin = fopen(argv[2], "rb");
    fout = fopen(argv[3], "wb");
    if (!fin || !fout) {
        if (fin)
            (void)fclose(fin);
        if (fout)
            (void)fclose(fout);
        printf("no records\n");
        return 1;
    }
    {
        struct sigaction sa;

        memset(&sa, 0, sizeof sa);
        sa.sa_handler = on_trap;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        sigaction(SIGFPE, &sa, NULL);
    }
    for (i = 0;; i++) {
        static uint8_t rec[REC_IN];
        static uint8_t out[REC_OUT];
        struct sis_orient t;
        uint8_t *slot;
        size_t k;

        if (fread(rec, 1, REC_IN, fin) != REC_IN)
            break;
        if (sigsetjmp(trapbuf, 1)) {
            (void)fprintf(stderr, "trap at record %ld (excluded)\n", i);
            memset(out, 0xFF, REC_OUT);
            (void)fwrite(out, 1, REC_OUT, fout);
            continue;
        }
        memcpy(image + SLOT_OFF, rec, 0xD4);
        image[GM_OFF] = rec[212];
        image[GM_OFF + 1] = rec[213];
        memset(&t, 0, sizeof t);
        t.mem = image;
        t.eda2 = 0x1EDA2u;
        t.etable = image + 0x1EE6Eu;
        t.ade = 0x24ADEu;
        t.b2c = 0x24B2Cu;
        t.state = (int)(((uint16_t)rec[212] << 8) | rec[213]);
        slot = image + SLOT_OFF;
        sis_orient(slot, &t);
        for (k = 0; k < 48; k++)
            out[k] = slot[0x74 + k];
        for (k = 0; k < 24; k++)
            out[48 + k] = slot[0xA4 + k];
        out[72] = slot[0xCA];
        (void)fwrite(out, 1, REC_OUT, fout);
    }
    (void)fclose(fin);
    (void)fclose(fout);
    printf("cases: %ld\n", i);
    return 0;
}
