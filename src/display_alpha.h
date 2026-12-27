/* The alpha layer: $28C7E, which clears it a row at a time through the
 * BIOS.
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

#endif /* SISYPHUS_DISPLAY_ALPHA_H */
