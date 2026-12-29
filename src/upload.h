/* The two playfield painters, $1344C and $16F6C.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef SISYPHUS_UPLOAD_H
#define SISYPHUS_UPLOAD_H

/* $1344C: commit the pending draw request. Paints the strip into the
 * tile layer, copies the word run behind it into sis_rlinks, publishes
 * sis_drawn_frame and clears the head. Returns at once on a null head,
 * before selecting the bank. */
void sis_upload(void);

/* $16F6C: paint the level build's column of playfield rows, $20 of
 * them or $21 on level 4, each decoded through $1A668 into video
 * RAM. */
void sis_paint_rows(void);

#endif /* SISYPHUS_UPLOAD_H */
