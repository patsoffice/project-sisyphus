/* $13EE6: the frame's scroll, decided and then painted.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ITS OWN FILE BECAUSE IT IS THE DRIVER AND NOT THE EVENT. scroll.c's
 * subject is the crossing this routine's callee announces, one of five
 * things it tells; this routine's subject is the camera. Putting the
 * driver there would make that file a bucket and recompile a unit
 * whose codegen is already measured.
 */
#ifndef SIS_FRAMESCROLL_H
#define SIS_FRAMESCROLL_H

/* Run one frame of the scroll. Two halves that share sis_tilerow: the
 * paint half decodes and blits the row a previous step exposed, gated
 * on sis_row_request, and the scroll half decides this frame's step
 * from where the players are and moves the camera by it.
 *
 * THE ORDER IS THE POINT. The move sets sis_row_request and the paint
 * follows a frame behind, so the row is in the tilemap before the
 * camera reaches it. */
void sis_frame_scroll(void);

#endif /* SIS_FRAMESCROLL_H */
