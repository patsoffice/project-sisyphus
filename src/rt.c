/* Freestanding runtime support.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GCC is allowed to emit calls to memcpy, memmove, memset and
 * memcmp even with -ffreestanding, and at -Os it does: struct
 * assignments that -O2 expanded inline become calls instead.
 * There is no libc on the cartridge, so they live here.
 *
 * These are correctness-only implementations, a byte at a time.
 * Nothing on the per-frame path uses them - the ported routines
 * move bytes through their own loops, because that is what the
 * ROM does - so the cost is confined to struct copies in the
 * setup leaves.
 */
#include <stddef.h>

void *memcpy(void *dest, const void *src, size_t n);
void *memmove(void *dest, const void *src, size_t n);
void *memset(void *dest, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);

void *memcpy(void *dest, const void *src, size_t n)
{
    unsigned char *d = dest;
    const unsigned char *s = src;

    while (n-- != 0)
        *d++ = *s++;
    return dest;
}

void *memmove(void *dest, const void *src, size_t n)
{
    unsigned char *d = dest;
    const unsigned char *s = src;

    if (d < s) {
        while (n-- != 0)
            *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n-- != 0)
            *--d = *--s;
    }
    return dest;
}

void *memset(void *dest, int c, size_t n)
{
    unsigned char *d = dest;

    while (n-- != 0)
        *d++ = (unsigned char)c;
    return dest;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *p = a;
    const unsigned char *q = b;

    while (n-- != 0) {
        if (*p != *q)
            return *p < *q ? -1 : 1;
        ++p;
        ++q;
    }
    return 0;
}
