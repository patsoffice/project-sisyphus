/* Sisyphus memory accessors.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Every ported routine reads and writes the 68010's address space
 * through these. Nine translation units used to carry their own
 * identical copies; this is the one definition.
 *
 * TWO IMPLEMENTATIONS, ONE SWITCH.
 *
 * Portable (the default) assembles each word and long out of bytes.
 * That is correct on any host endianness, which is what the host
 * tests need - they run on little-endian x86 - and it is what the
 * port has always done.
 *
 * Native (SIS_NATIVE_MEMBUS) is a single big-endian load or store.
 * On the 68010 that is one move.w or move.l where the portable form
 * is five instructions: GCC cannot collapse the byte assembly,
 * because it cannot prove alignment through a uint8_t * carrying a
 * runtime offset.
 *
 * The difference is not marginal and it is not an optimisation to
 * schedule later. src/vblank.c measures 1810 bytes portable against
 * 1290 native, and the eleven ROM routines it ports occupy 1293 -
 * so that file goes from 1.40x the ROM to 1.00x on this change
 * alone. The cartridge budget needs about 1.0x overall once the
 * ROM's data extents are reserved, so this is the budget rather
 * than a saving. See project-sisyphus-d5wu.
 *
 * TWO CONSTRAINTS ON THE NATIVE PATH.
 *
 * The 68010 takes an ADDRESS ERROR on an odd-address word or long
 * access, where the portable form would merely read two bytes.
 * Every place the ROM itself uses move.w or move.l the address is
 * even by construction, so the accesses being modelled are safe -
 * but a computed odd offset would fault. That is why the native
 * path is opt-in per build rather than the default.
 *
 * Casting uint8_t * to uint16_t * is a strict-aliasing violation,
 * so the native path goes through memcpy, which GCC turns into the
 * single load at -Os without promising anything it should not.
 */
#ifndef SISYPHUS_MEMBUS_H
#define SISYPHUS_MEMBUS_H

#include <stdint.h>

#ifdef SIS_NATIVE_MEMBUS
#include <string.h>
#endif

/* Base-plus-offset form, used by the routines that take a memory
 * image and absolute ROM addresses. */

static inline uint16_t rd_w(const uint8_t *mem, uint32_t off)
{
#ifdef SIS_NATIVE_MEMBUS
    uint16_t v;

    memcpy(&v, mem + off, sizeof v);
    return v;
#else
    return (uint16_t)((uint16_t)((uint16_t)mem[off] << 8) | mem[off + 1u]);
#endif
}

static inline void wr_w(uint8_t *mem, uint32_t off, uint16_t v)
{
#ifdef SIS_NATIVE_MEMBUS
    memcpy(mem + off, &v, sizeof v);
#else
    mem[off] = (uint8_t)(v >> 8);
    mem[off + 1u] = (uint8_t)v;
#endif
}

static inline uint32_t rd_l(const uint8_t *mem, uint32_t off)
{
#ifdef SIS_NATIVE_MEMBUS
    uint32_t v;

    memcpy(&v, mem + off, sizeof v);
    return v;
#else
    return ((uint32_t)mem[off] << 24) | ((uint32_t)mem[off + 1u] << 16) |
           ((uint32_t)mem[off + 2u] << 8) | (uint32_t)mem[off + 3u];
#endif
}

static inline void wr_l(uint8_t *mem, uint32_t off, uint32_t v)
{
#ifdef SIS_NATIVE_MEMBUS
    memcpy(mem + off, &v, sizeof v);
#else
    mem[off] = (uint8_t)(v >> 24);
    mem[off + 1u] = (uint8_t)(v >> 16);
    mem[off + 2u] = (uint8_t)(v >> 8);
    mem[off + 3u] = (uint8_t)v;
#endif
}

/* Pointer form, used by the routines that already hold a pointer
 * into the image. Same accesses, spelled the way those call sites
 * read. */

static inline uint16_t rd_be16(const uint8_t *p)
{
    return rd_w(p, 0);
}

static inline uint32_t rd_be32(const uint8_t *p)
{
    return rd_l(p, 0);
}

static inline void wr_be16(uint8_t *p, uint16_t v)
{
    wr_w(p, 0, v);
}

static inline void wr_be32(uint8_t *p, uint32_t v)
{
    wr_l(p, 0, v);
}

#endif /* SISYPHUS_MEMBUS_H */
