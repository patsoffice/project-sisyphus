/* Skip-aware record compare: diff golden against actual,
 * ignoring the record indices listed in the skip file (one
 * leading integer per line, '#' comments and blanks
 * allowed). Prints the first mismatch or a match summary. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_SKIP 64
#define MAX_REC 16384

int main(int argc, char **argv)
{
    static long skip[MAX_SKIP];
    static uint8_t want[MAX_REC];
    static uint8_t got[MAX_REC];
    long recsize;
    long nskip = 0;
    long i = 0;
    long kept = 0;
    FILE *fs;
    FILE *fg;
    FILE *fa;
    char line[256];

    if (argc != 5) {
        printf("usage: vcmp <recsize> <skipfile> <golden> <actual>\n");
        return 1;
    }
    recsize = strtol(argv[1], NULL, 10);
    if (recsize <= 0 || recsize > (long)sizeof want) {
        printf("bad recsize\n");
        return 1;
    }
    fs = fopen(argv[2], "r");
    if (!fs) {
        printf("no skipfile\n");
        return 1;
    }
    while (fgets(line, sizeof line, fs) && nskip < MAX_SKIP) {
        if (line[0] == '#' || line[0] == '\n')
            continue;
        skip[nskip++] = strtol(line, NULL, 10);
    }
    (void)fclose(fs);
    fg = fopen(argv[3], "rb");
    fa = fopen(argv[4], "rb");
    if (!fg || !fa) {
        if (fg)
            (void)fclose(fg);
        if (fa)
            (void)fclose(fa);
        printf("no records\n");
        return 1;
    }
    for (;; i++) {
        size_t k;
        size_t ng;
        size_t na;

        ng = fread(want, 1, (size_t)recsize, fg);
        na = fread(got, 1, (size_t)recsize, fa);
        if (ng != (size_t)recsize || na != (size_t)recsize)
            break;
        for (k = 0; k < (size_t)nskip; k++) {
            if (i == skip[k])
                goto skipped;
        }
        if (memcmp(want, got, (size_t)recsize) != 0) {
            for (k = 0; k < (size_t)recsize; k++) {
                if (want[k] != got[k]) {
                    printf("record %ld offset %lu: golden %02x actual %02x\n",
                           i, (unsigned long)k, want[k], got[k]);
                    (void)fclose(fg);
                    (void)fclose(fa);
                    return 1;
                }
            }
        }
        kept++;
skipped:;
    }
    (void)fclose(fg);
    (void)fclose(fa);
    printf("identical %ld records\n", kept);
    return 0;
}
