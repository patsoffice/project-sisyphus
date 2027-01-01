/* The terrain classifier and its class search: $1AA38 and $1ABD4.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_TSEARCH_H
#define SISYPHUS_TSEARCH_H

#include <stdint.h>

#include "romabi.h"

/* $1ABD4. FIND A WORD IN A SORTED TABLE and answer its index. The
 * table's first and last entry addresses are the two longs of
 * sis_tsearch_bounds, which $1A470 fills from the record's entry
 * count; $1AA38 is the only caller.
 *
 * THE ARGUMENT IS A LONG AND ONLY ITS LOW WORD IS COMPARED, which is
 * what the ROM does at $1ABEE and is kept because a caller leaving
 * rubbish in the high half must still find the same entry.
 *
 * IT DOES NOT RETURN WHEN THE KEY IS ABSENT. There is no miss path:
 * the only `rts` is behind the equality test, and the step halves to
 * zero while the loop keeps comparing the same cell. The contract is
 * that the key is present, and $1AA38 satisfies it by deriving the key
 * from a lookup that has already matched. */
int32_t sis_tsearch(int32_t key);

/* THE FOUR CORNER HEIGHTS $1AA38 CLASSIFIES, and the first word is
 * also where the answer goes: $1ABC4 stores the class back over
 * corner 0, leaving the other three as they were. The ROM reads the
 * four with four `movea.w (A2)+`, which is an array walk and not four
 * fields, and advances by eight to the next group. */
struct sis_tilegroup {
    int16_t corner[4] SIS_BE; /* +$00..$07 */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_tilegroup) == 8);

/* $1AA4C's `move.w #0x16,D2w`. The twenty-second is conditional: see
 * the flag argument below. $1A5A2's caller strides whole rows of them,
 * `mulu.w #0x16` then `asl.l #0x3`, so a row is this many groups. */
#define SIS_TCLASS_GROUPS 22

/* $1AA38. CLASSIFY A ROW OF TERRAIN GROUPS, writing each group's class
 * back over its first corner.
 *
 * flag: its LOW WORD only, and only the twenty-second group reads it.
 *       Clear classifies that group like the other twenty-one; set
 *       zeroes its first word instead and returns. $1A5DA's caller
 *       passes its loop counter's bottom bit, so the last group is
 *       dropped on alternate rows.
 * ref:  its LOW WORD only, the row's reference height. Every corner is
 *       judged against the window [ref - 64, ref + 64) and biased by
 *       $80 - ref before it reaches the key table.
 * g:    the first of SIS_TCLASS_GROUPS groups. */
void sis_tclassify(int32_t flag, int32_t ref, struct sis_tilegroup *g);

/* $1EC28, carried by tools/romdata.py. One word per corner difference:
 * the band, 0 to 30, or -1 where the difference has no band and
 * $1AB4C refuses the pair. Band 31 is not in here, $1AB30 making it
 * from the $1000 sentinel instead. */
extern const int16_t sis_difftab[97];

#endif /* SISYPHUS_TSEARCH_H */
