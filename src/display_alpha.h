/* The alpha layer: $28C7E, which clears it a cell at a time through the
 * BIOS, and $16E8E, which clears a 36-word band of each row.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THE ALPHA LAYER IS 64 BY 32 CELLS at $A03000, one word each, and the
 * bottom two rows are not part of what anything clears: both the BIOS at
 * $31D0 and the routine here stop at index $780, which is row 30.
 */
#ifndef SISYPHUS_DISPLAY_ALPHA_H
#define SISYPHUS_DISPLAY_ALPHA_H

#include <stdint.h>

/* $28C7E. Clear the alpha layer from the given row to row 30, one BIOS
 * call per cell. Five call sites, every one of them passing zero. */
void sis_alpha_clear(int32_t row);

/* $16E8E. The SAME ROWS, from the argument up to 30, but 36 words of
 * each starting at column 3 rather than the whole 64 - the message
 * band, not the layer. Three call sites: $10E9C passes 4, and $16C8A
 * and $16DD0 are still Atari's. */
void sis_alpha_clear_rows(int32_t from);

#endif /* SISYPHUS_DISPLAY_ALPHA_H */
