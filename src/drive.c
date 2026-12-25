/* $12F44: the drive records' start and stop.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See drive.h for the arity and what each sub-op reads.
 */

#include <stdint.h>

#include "drive.h"

#include "display_mob.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"

/* $12F44, tagged for tools/audit.py (FUN_00012f44).
 *
 * START AND STOP FOR ONE DRIVE RECORD. Sub-op 0 arms it: the long goes
 * to +$3A, the mode to 3 and the status to 1, which is all $12DFA does
 * to bring a record to life once $12D6E has found it a free one.
 * Sub-op 1 retires it, and that half is four separate pieces of
 * bookkeeping: the pending draw request, the record's own two bytes,
 * the live count, and the motion object list.
 *
 * THE DRAW REQUEST IS RETRACTED ONLY ON A MATCH. $12F7E compares the
 * record against sis_draw_rec and clears sis_drawn_frame and
 * sis_draw_rec only when they are the same: a record being retired has
 * no business canceling another record's pending blit. The map's note
 * for sis_draw_rec says the same thing from the cell's side, and the
 * order of the two clears is the ROM's, $400978 before $400974.
 *
 * THE COUNT FALLS ONLY FOR FLAVOR 6. $12F9C tests +$1F against 6 and
 * $12FA4 does `subq.b #1` on sis_reccount, so a record of any other
 * flavor leaves the count alone. The counter is a byte and the ROM
 * never guards the subtract, so a stop at zero wraps to $FF; nothing
 * here corrects that, because a port that corrected it would answer
 * differently from the board.
 *
 * +$1E OF 1 KEEPS IT IN THE MOTION LIST. $12FAA tests it and returns
 * early, so the record stops being drawn and stops being counted while
 * its list entry stays. One of the two flags in the +$1C..$1E run, and
 * the only reader of it this port can name.
 *
 * THE SUB-OP IS READ UNSIGNED AND THE ROM'S SIGN COSTS NOTHING HERE.
 * $12F50 and $12F52 widen the byte through `ext.w` and `ext.l`, and
 * $12F5A branches away when it is negative; but a byte of $80 through
 * $FF read unsigned is neither 0 nor 1 and falls out of the same two
 * tests, so the arms agree on all 256 inputs. Group I4 stages $FF and
 * cannot tell the readings apart, which is the point: there is no
 * behavior to pin, and writing the cast would only look like fidelity.
 *
 * THE REMOVE CALL'S PAIR CONFIRMS TWO FIELDS. $12FB2 pushes the byte at
 * +$19 and $12FBC the byte at +$1F, both sign-extended twice, and the
 * last push lands first: $18F46 is handed (+$1F, +$19), which is exactly
 * the (type, index) pair sis_mob_remove takes. A second routine reading
 * those two offsets as that pair is what makes mobrec.h's `flavor` and
 * the list's index more than one routine's guess. */
void sis_drive_op(struct sis_drive_rec *rec, int32_t op, int32_t arg)
{
    uint8_t sub = (uint8_t)op;

    if (sub == 0) {
        wr_be32(rec->res_3A, (uint32_t)arg);
        rec->mode = 3;
        rec->status = 1;
        return;
    }
    if (sub != 1)
        return;

    if (SIS_OFF(rec) == rd_be32(sis_draw_rec)) {
        wr_be32(sis_drawn_frame, 0);
        wr_be32(sis_draw_rec, 0);
    }
    rec->status = 0;
    rec->mode = 0;
    if (rec->flavor == 6)
        sis_reccount[0]--;
    if (rec->res_1C[2] == 1)
        return;
    sis_mob_remove(rec->flavor, rec->res_19);
}
