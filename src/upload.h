/* $1344C, the pending-draw commit.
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

#endif /* SISYPHUS_UPLOAD_H */
