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

/* THE sis_olist RECORD, which is worth saying here because it was
 * nearly declared a second time under another name. The 31 records at
 * $4001DC that sis_idmap's pointer table indexes are these: 1 + 1 + 12
 * is exactly the $0E stride the live table shows ($4001DC, $4001EA,
 * $4001F8, ...), and sis_display resolves a queue byte through the map
 * and casts the result to this type. $18F46 compares the first two
 * bytes as a (type, index) handle and nothing else. */
struct sis_extent_head {
    uint8_t type;
    uint8_t index;
    int16_t v[6];
};

/* THE STRIDE IS THE POINT, so assert it: a wrong size here would put
 * every sis_olist walk on the wrong record and nothing else checks the
 * number. Spelled out rather than through records.h's SIS_CT_ASSERT,
 * because this header does not include that one and the type belongs
 * here - the same negative-array trick, named for what it checks. */
typedef char
    sis_ct_extent_head_stride[(sizeof(struct sis_extent_head) == 0x0E) ? 1 : -1];

#define SIS_OLIST_STRIDE ((uint32_t)sizeof(struct sis_extent_head))

/* The seven pointer tables $1B12A indexes by record type, and the two
 * record bases it reads directly. Each is the address of the table,
 * not the table. */
struct sis_ext_tables {
    /* No `eff6` or `effe`: $1EFF6 and $1EFFE are sis_extab_t1 and
     * sis_extab_t2, and all seventeen references to the pair are
     * instruction operands - no caller ever passes either. */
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
