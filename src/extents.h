/* Sisyphus extent writer.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * UNTAGGED UNTIL NOW, WHICH IS HOW THE DUPLICATE HID. This file
 * carried no subject tag in either half, so `make coverage` credited
 * $1B12A to sis_hitbox alone and the two ports never collided in any
 * count. The tag below is the fix; tools/coverage.py's
 * one-routine-one-port check is only the backstop.
 *
 * Fills a record's six extent shorts from the type-indexed tables
 * (FUN_0001b12a).
 * Multi-byte record fields read big-endian so one source is exact on
 * both targets.
 *
 * ADDRESSES RATHER THAN POINTERS, AND NOT BECAUSE THE ROM SAYS SO.
 * These tables ARE pointer tables: a 68010 pointer is four bytes, so
 * the entries Atari's compiler emitted are pointers and `eff6[index]`
 * was a pointer load in 1985. This file held `const uint8_t *const *`
 * for that reason and it was the more faithful transcription.
 *
 * IT COST THE HOST EVERY CHASED PATH. A chase reads four bytes out of
 * a record and must turn them into something dereferenceable, and no
 * 64-bit host address fits in four bytes. Twelve of the routine's type
 * arms were therefore unreachable from a host test, and the repo
 * carried a SECOND port of the same routine - sis_hitbox, mem-relative
 * and fully testable - to cover them. The two drifted, each ending up
 * right where the other was wrong.
 *
 * So the fields are image addresses and every read goes through
 * SIS_AT: the cartridge's own address on a board, an offset into
 * sis_host_image on a host. On a board that compiles to the same load
 * the pointer spelling did. This is a dual-target device, not a
 * correction of the original.
 */
#ifndef SISYPHUS_EXTENTS_H
#define SISYPHUS_EXTENTS_H

#include <stddef.h>
#include <stdint.h>

struct sis_extent_head {
    uint8_t type;
    uint8_t index;
    int16_t v[6];
};

/* The seven pointer tables $1B12A indexes by record type, and the two
 * record bases it reads directly. Each is the address of the table,
 * not the table. */
struct sis_ext_tables {
    uint32_t eff6;
    uint32_t effe;
    uint32_t f006;
    uint32_t f07a;
    uint32_t f096;
    uint32_t f0ba;
    uint32_t f016;
    uint32_t w1658;
    uint32_t w098c;
};

void sis_extents(struct sis_extent_head *rec,
                 const struct sis_ext_tables *t);

#endif
