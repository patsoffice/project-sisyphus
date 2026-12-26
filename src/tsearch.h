/* The terrain class search: $1ABD4.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SISYPHUS_TSEARCH_H
#define SISYPHUS_TSEARCH_H

#include <stdint.h>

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

#endif /* SISYPHUS_TSEARCH_H */
