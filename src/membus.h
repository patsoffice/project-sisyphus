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
 * and the usual escape - __builtin_memcpy - does NOT fold here:
 * GCC cannot assume mem + off is aligned, so it emits a byte-wise
 * copy through the stack and the saving disappears. Measured on
 * m68k -Os: the builtin is seven instructions, a may_alias load is
 * one. So the native path uses may_alias typedefs, which is GCC's
 * own sanctioned way to say this pointer may alias anything.
 *
 * Alignment is still assumed rather than proven by the type. That
 * assumption is exactly what `make check-membus` exists to justify:
 * it runs the whole host suite with an audit that aborts on any odd
 * word or long access.
 */
#ifndef SISYPHUS_MEMBUS_H
#define SISYPHUS_MEMBUS_H

#include <stdint.h>

#ifdef SIS_NATIVE_MEMBUS
typedef uint16_t sis_u16_alias __attribute__((may_alias));
typedef uint32_t sis_u32_alias __attribute__((may_alias));
#endif

/* SIS_MEMBUS_AUDIT answers the question the native path raises:
 * does any word or long access in this port ever land on an odd
 * address? On the host both paths are correct either way, so the
 * question cannot be answered by the tests failing - it has to be
 * asked explicitly.
 *
 * Built into the host tests, this aborts on the first odd access.
 * A clean `make check-membus` is the evidence that the native path
 * is safe on hardware, gathered from the suite that already drives
 * these routines with realistic staging, rather than from reading
 * several hundred call sites.
 *
 * It is never part of a cartridge build: the check costs a branch
 * per access, and on the target an odd access faults anyway. */
#ifdef SIS_MEMBUS_AUDIT
#include <stdio.h>
#include <stdlib.h>

static inline void sis_membus_even(uint32_t off, unsigned int width,
                                   const char *what)
{
    if ((off & 1u) != 0) {
        (void)fprintf(stderr,
                      "membus: %s of %u bytes at odd address 0x%lX - "
                      "the 68010 takes an address error here\n",
                      what, width, (unsigned long)off);
        abort();
    }
}
#define SIS_EVEN(off, width, what) sis_membus_even((off), (width), (what))
#else
#define SIS_EVEN(off, width, what) ((void)0)
#endif

/* Base-plus-offset form, used by the routines that take a memory
 * image and absolute ROM addresses.
 *
 * The image parameter is `img`, not the `mem` every caller spells
 * at the call site. These are the only accessors a HEADER exports,
 * so they are the only ones visible in a translation unit that
 * declares its own file-scope `mem` - which every test in
 * tests/ does - and a parameter named `mem` there is a shadow
 * cppcheck reports. Renaming the parameter costs nothing: C has
 * no named arguments, so no call site mentions it. */

static inline uint16_t rd_w(const uint8_t *img, uint32_t off)
{
    SIS_EVEN(off, 2, "read");
#ifdef SIS_NATIVE_MEMBUS
    return *(const sis_u16_alias *)(const void *)(img + off);
#else
    return (uint16_t)((uint16_t)((uint16_t)img[off] << 8) | img[off + 1u]);
#endif
}

/* A word read performed for its EFFECT, not its value.
 *
 * rd_w is a plain read, so a caller that discards the result has
 * written nothing the compiler must keep, and at -Os it does not
 * keep it: $2FFB8's `(void)rd_w(t->mem, t->window)` compiled to no
 * instruction at all, where the ROM opens with MOVE.W $080000,D0.
 * A read whose whole purpose is the access needs to say so.
 *
 * On a host image the access changes nothing either way; the
 * volatile qualifier costs one unelidable load and keeps the two
 * paths spelling the same thing. */
static inline void rd_w_io(const uint8_t *img, uint32_t off)
{
    SIS_EVEN(off, 2, "read");
#ifdef SIS_NATIVE_MEMBUS
    (void)*(const volatile sis_u16_alias *)(const void *)(img + off);
#else
    (void)*(const volatile uint8_t *)(img + off);
    (void)*(const volatile uint8_t *)(img + off + 1u);
#endif
}

static inline void wr_w(uint8_t *img, uint32_t off, uint16_t v)
{
    SIS_EVEN(off, 2, "write");
#ifdef SIS_NATIVE_MEMBUS
    *(sis_u16_alias *)(void *)(img + off) = v;
#else
    img[off] = (uint8_t)(v >> 8);
    img[off + 1u] = (uint8_t)v;
#endif
}

static inline uint32_t rd_l(const uint8_t *img, uint32_t off)
{
    SIS_EVEN(off, 4, "read");
#ifdef SIS_NATIVE_MEMBUS
    return *(const sis_u32_alias *)(const void *)(img + off);
#else
    return ((uint32_t)img[off] << 24) | ((uint32_t)img[off + 1u] << 16) |
           ((uint32_t)img[off + 2u] << 8) | (uint32_t)img[off + 3u];
#endif
}

static inline void wr_l(uint8_t *img, uint32_t off, uint32_t v)
{
    SIS_EVEN(off, 4, "write");
#ifdef SIS_NATIVE_MEMBUS
    *(sis_u32_alias *)(void *)(img + off) = v;
#else
    img[off] = (uint8_t)(v >> 24);
    img[off + 1u] = (uint8_t)(v >> 16);
    img[off + 2u] = (uint8_t)(v >> 8);
    img[off + 3u] = (uint8_t)v;
#endif
}

/* Pointer form, used by the routines that already hold a pointer
 * into the image. Same accesses, spelled the way those call sites
 * read.
 *
 * These pass an offset of zero, which is always even, so the audit
 * above would never see them. The parity that matters is the
 * POINTER's, and the audit checks that instead: on the host the
 * image is a static array, so its base is even and the pointer's
 * low bit tracks the emulated address's. */
#ifdef SIS_MEMBUS_AUDIT
#define SIS_EVEN_P(p, width, what) \
    sis_membus_even((uint32_t)(uintptr_t)(p), (width), (what))
#else
#define SIS_EVEN_P(p, width, what) ((void)0)
#endif

/* AN ADDRESS, WITHOUT A PARAMETER TO CARRY IT.
 *
 * A routine that takes `mem` cannot be called by the genuine ROM: the
 * ROM passes one argument and ours would want two, so every
 * substitution needs a shim to push a NULL - which measured at about
 * 106 cycles of the 289 $1ABD4 costs. The parameter buys host
 * testability and nothing else, and it is not the only way to buy it.
 *
 * SO THE BASE IS COMPILE-TIME, and on the board it is zero. An address
 * becomes a pointer with no arithmetic, which is what lets GCC emit
 * `moveal 40065a,%a0` - the ROM's own instruction. On a host the base
 * is a runtime pointer to the test's image, which costs a load the
 * host can easily afford, and keeps the image on the HEAP where ASan's
 * redzones still catch an offset that runs off the end.
 *
 * __m68k__ rather than a flag of our own: it is exactly the question
 * being asked, and build/memmap.c already splits on it. */
#ifdef __m68k__
#define SIS_AT(a) ((uint8_t *)(uintptr_t)(a))
#else
extern uint8_t *sis_host_image;
#define SIS_AT(a) (sis_host_image + (a))
#endif

/* SIS_AT BACKWARDS, for the routines that POST a record's address
 * rather than only reading through it - $13334 stores the slot it was
 * handed into sis_draw_rec, and a port taking a typed pointer has to
 * get the board's long back to do that.
 *
 * On the board it is the same non-arithmetic a pointer parameter
 * already is, so the store compiles to the ROM's own `move.l A0,(abs)`.
 * On a host it is the subtraction that SIS_AT's addition inverts, which
 * is what makes a fixture's record publish the address the fixture
 * staged it at. Only for pointers INTO the image: a pointer to a local
 * struct answers nonsense on a host and a plain address on the board,
 * which is the asymmetry the typed records exist to avoid. */
#ifdef __m68k__
#define SIS_OFF(p) ((uint32_t)(uintptr_t)(const void *)(p))
#else
#define SIS_OFF(p) ((uint32_t)((const uint8_t *)(p) - sis_host_image))
#endif

/* SIS_AT INTO A TYPED RECORD, which is the shape every port that takes
 * a struct pointer needs on the way in.
 *
 * THE `void *` HOP IS NOT DECORATION. SIS_AT answers a uint8_t *, and
 * casting that straight to a record pointer raises -Wcast-align, which
 * is a warning this build treats as an error: the compiler cannot see
 * that work-RAM records are word-aligned. Going through void * is how
 * you tell it you have checked, and it was written out longhand at
 * every site that needed it, which is three now and climbing. A macro
 * so the next one does not have to rediscover which cast silences what.
 *
 * It does NOT suppress a real alignment fault - an odd address still
 * traps on the 68010 exactly as before. It only stops the compiler
 * guessing. Pass the full type including `struct`:
 *
 *     struct sis_player_rec *p = SIS_AS(struct sis_player_rec, addr);
 */
#define SIS_AS(type, a) ((type *)(void *)SIS_AT(a))
#define SIS_AS_CONST(type, a) ((const type *)(const void *)SIS_AT(a))

/* A POINTER, AS A RECORD STORES ONE. Atari's C declared these members
 * as real pointers: on the 68010 a pointer IS four big-endian bytes,
 * so `struct sis_frame **cursor` and `uint16_t *pc` compiled to
 * exactly the longs these records hold. This port cannot write them
 * that way, and the reason is host-side only.
 *
 * - a host pointer is 8 bytes, so one real pointer member would slide
 *   every field under it and the overlay would stop describing the
 *   machine. `sizeof(struct sis_drive_rec) == 0x56` is asserted.
 * - the stored number is an absolute address on the cartridge and an
 *   OFFSET into sis_host_image on a host, which no single native
 *   pointer can be.
 *
 * So the representation is a long and the TYPE says what it means.
 * `sis_ptr` is this project's pointer: it is the thing SIS_AT and
 * SIS_AS turn into something followable, and a field declared with it
 * is a pointer that happens to need a hop, not a number that happens
 * to look like an address. What it points AT goes in the member's own
 * comment, since one typedef cannot carry the pointee.
 *
 * It is a typedef and not a struct wrapper deliberately: a wrapper
 * would need an accessor at every one of the hundreds of sites that
 * read these, for no checking C would actually enforce. */
typedef uint32_t sis_ptr;

/* WHERE A ROUTINE LANDS IN THE CARTRIDGE, and nothing at all to the
 * ROM3 build.
 *
 * sys1.ld places these named groups by object and section to fill the
 * cartridge's 128K around the data runs and the checksum passes, so
 * the attribute is a placement decision and has to stay for that
 * build. It is actively harmful to the other one: a NAMED section
 * cannot be split by -ffunction-sections, so --gc-sections has to keep
 * the whole group and everything it references. $12D6E could not be
 * substituted at all for that reason - reaching one routine in
 * .text.setup dragged in the entire group and fifteen symbols with it,
 * including the BIOS model the genuine machine has in silicon.
 *
 * So ROM3 objects, which are the same sources compiled a second time at
 * a different origin, define the placement away and let
 * -ffunction-sections give every routine its own section. Nothing in
 * rom3.ld cares where a routine sits: it collects .text and .text.*
 * wholesale.
 *
 * The macro takes the section name rather than there being one macro
 * per group, so adding a group needs nothing here. */
#ifdef SIS_ROM3
#define SIS_PLACE(sec)
#else
#define SIS_PLACE(sec) __attribute__((section(sec)))
#endif

static inline uint16_t rd_be16(const uint8_t *p)
{
    SIS_EVEN_P(p, 2, "read");
    return rd_w(p, 0);
}

static inline uint32_t rd_be32(const uint8_t *p)
{
    SIS_EVEN_P(p, 4, "read");
    return rd_l(p, 0);
}

static inline void wr_be16(uint8_t *p, uint16_t v)
{
    SIS_EVEN_P(p, 2, "write");
    wr_w(p, 0, v);
}

static inline void wr_be32(uint8_t *p, uint32_t v)
{
    SIS_EVEN_P(p, 4, "write");
    wr_l(p, 0, v);
}

/* THE SAME FOUR BY ADDRESS, for the routines that take no `mem`.
 *
 * A routine in ROM3 reaches every cell absolutely, as the ROM does, so
 * its reads spell out as rd_be16(SIS_AT(a)) - which says the same
 * thing twice and reads badly where a routine does it thirty times.
 * These are that pair, named once. SIS_AT is nothing on a board and
 * the image base on a host, so neither is an instruction there.
 *
 * They are NOT a replacement for the pointer forms. Walk a record or a
 * table with a cursor and use rd_be16 on it: an address recomputed per
 * access is the indexed-mode cost $18FD0 and $1ABD4 both measured. */
/* An ACCESS at an absolute address whose value is thrown away, for
 * the Slapstic window: the chip has no data pins, so the address is
 * the event. Volatile because -Os deletes a plain read whose result
 * is unused, which is how $2FFB8 lost its first instruction and how
 * a substituted $2BC5C stopped performing its sequence at all. */
static inline void at_rd16_io(uint32_t a)
{
#ifdef SIS_NATIVE_MEMBUS
    (void)*(const volatile sis_u16_alias *)(const void *)SIS_AT(a);
#else
    (void)*(const volatile uint8_t *)SIS_AT(a);
    (void)*(const volatile uint8_t *)(SIS_AT(a) + 1);
#endif
}

static inline uint16_t at_u16(uint32_t a)
{
    return rd_be16(SIS_AT(a));
}

static inline int16_t at_s16(uint32_t a)
{
    return (int16_t)rd_be16(SIS_AT(a));
}

static inline uint32_t at_u32(uint32_t a)
{
    return rd_be32(SIS_AT(a));
}

static inline uint8_t at_b(uint32_t a)
{
    return *SIS_AT(a);
}

/* at_b FOR A CELL AN INTERRUPT WRITES, and the only reason it is a
 * second entry is that `volatile` is the whole point: $28DEA clears
 * sis_tick and spins until the vblank handler puts it back, so the
 * read inside that loop is the one load a compiler must not lift out.
 * With at_b the loop is `tst` once and `bra` for ever.
 *
 * NOT at_rd16_io, which discards what it read: this is a value the
 * caller tests. */
static inline uint8_t at_b_live(uint32_t a)
{
    return *(const volatile uint8_t *)SIS_AT(a);
}

/* at_b_live FOR A LONG, and the read side of at_put32_live. The same
 * argument as at_b_live's, one width up: $1A286's palette-test screen
 * samples sis_bios_ticks and spins until the VBLANK handler changes it,
 * so that load is the one a compiler must not lift out of the loop.
 * With at_u32 the wait is a single `move.l` and then `bra` for ever.
 *
 * FOUR BYTE READS OFF THE BOARD for the same reason at_put32_live
 * stores four: a host has no interrupt racing this, and byte order is
 * what the host tests read. On m68k the first arm is the single
 * `move.l` the spin wants. */
static inline uint32_t at_u32_live(uint32_t a)
{
    SIS_EVEN(a, 4, "read");
#ifdef SIS_NATIVE_MEMBUS
    return *(const volatile sis_u32_alias *)(const void *)SIS_AT(a);
#else
    const volatile uint8_t *p = SIS_AT(a);

    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
           | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
#endif
}

static inline void at_put16(uint32_t a, uint16_t v)
{
    wr_be16(SIS_AT(a), v);
}

static inline void at_put32(uint32_t a, uint32_t v)
{
    wr_be32(SIS_AT(a), v);
}

/* at_put32's other half, and at_b_live's mirror: a store a compiler must
 * MAKE rather than fold into the next one.
 *
 * $26B66 is why it exists. The push blanks the queue cursor, writes its
 * byte, and puts the cursor back, because $26B88 bails on a zero cursor:
 * the blank is a lock against a drain arriving from an interrupt in that
 * window. With at_put32 the first store is dead by any reading the
 * compiler can make of one function, and GCC duly dropped it, leaving
 * the port storing an UNCLAMPED cursor where the ROM stores zero. That
 * is not a smaller hazard than the ROM's, it is a different one.
 *
 * NO GATE CAN SEE THE DIFFERENCE, which is the reason to be careful
 * here rather than the reason not to bother: nothing in this tree runs
 * an interrupt inside a substituted routine, so the elision is silent in
 * every direction. */
static inline void at_put32_live(uint32_t a, uint32_t v)
{
    SIS_EVEN(a, 4, "write");
#ifdef SIS_NATIVE_MEMBUS
    *(volatile sis_u32_alias *)(void *)SIS_AT(a) = v;
#else
    /* FOUR BYTE STORES OFF THE BOARD, which is not what the ROM does and
     * does not need to be: a host has no interrupt racing this and the
     * byte order is what the host tests read. On m68k the arm above is
     * the single move.l the hazard wants. */
    volatile uint8_t *p = SIS_AT(a);

    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
#endif
}

/* at_b's other half, which was missing: the read side had all four
 * widths and the write side had only two, so a routine writing a BYTE
 * absolutely had no way to say so. $28232's banner buffer is the first
 * to need it. */
static inline void at_putb(uint32_t a, uint8_t v)
{
    *SIS_AT(a) = v;
}

#endif /* SISYPHUS_MEMBUS_H */
