/* $12F44 and $13334: the drive records' start, stop and projection.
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
#include "palette.h"
#include "rlink.h"
#include "romcall.h"
#include "romdata.h"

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
        rec->script_park = (uint32_t)arg;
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
    if (rec->draw_as == 1)
        return;
    sis_mob_remove(rec->flavor, rec->res_19);
}


/* $13334, tagged for tools/audit.py (FUN_00013334).
 *
 * WHERE A DRIVE RECORD LANDS ON SCREEN. It turns the world position into
 * the packed column and row at +$4E, and four of $13068's five arms plus
 * $12896's opcode 0 call it, so almost every live drive record passes
 * through here once a frame.
 *
 * IT PUBLISHES THE POSITION THROUGH TWO MAP CELLS, not through locals.
 * $1339C and $133A2 write sis_pub_x and sis_pub_y and then read them
 * BACK for the arithmetic, which is why they are written first here even
 * though nothing below needs them in memory. They are the pair every
 * projection in the ROM shares, and leaving them out would be a port
 * that computed the same screen position and told the rest of the frame
 * nothing.
 *
 * THE COLUMN AND ROW ARE AN ISOMETRIC PAIR: the column is y minus x and
 * the row is the height less their average, each with its own bias.
 * $133C8's `asr.l #1` is where the average is taken, and it is taken on
 * the SIGN-EXTENDED LONGS rather than on the words, so a sum that would
 * overflow a word still halves correctly.
 *
 * TWO FLAVORS DO SOMETHING MORE, and both are at the tail where the
 * position is already written: a 6 hands its progress count to $1D06A
 * and a 3 turns its frame cursor into a cue for $26B66. Neither is this
 * routine's work and romcall.h says why they stay Atari's.
 *
 * THE DRAW PAIR AND THE EARLY RETURN are the half worth reading twice.
 * A draw_as of 1 or 2 means the record is drawn through sis_draw_frame
 * and sis_draw_rec rather than as a motion object, and $13362 gives up
 * entirely when the frame table's first long is -1, the end marker. A 1
 * then returns after registering; only a 2 goes on to the projection as
 * well, which is what the record's own note means by "both". */
void sis_drive_project(struct sis_drive_rec *rec)
{
    int16_t px;
    int16_t py;
    int16_t col;
    int16_t row;

    if (rec->draw_as == 1u || rec->draw_as == 2u) {
        /* $13360: the frame table's first long, not the record's. */
        if (rd_be32(SIS_AT(rec->anim)) == 0xFFFFFFFFu) {
            return;
        }

        /* $13366: a 1 always registers; a 2 registers only in mode 1 or
         * mode 2. $1337C falls past the registration entirely for a 2 in
         * any other mode and projects anyway. */
        if (rec->draw_as != 2u || rec->mode == 2u || rec->mode == 1u) {
            wr_be32(sis_draw_frame, rec->anim);
            wr_be32(sis_draw_rec, SIS_OFF(rec));
            if (rec->draw_as != 2u) {
                return;
            }
        }
    }

    sis_pub_x = rec->pos_x.w.whole;
    sis_pub_y = rec->pos_y.w.whole;
    px = sis_pub_x;
    py = sis_pub_y;

    col = (int16_t)((int16_t)(py - px) + 0x88);
    row = (int16_t)((int16_t)((int16_t)(rec->ground.w.whole + sis_h97e)
                              + 0x54)
                    - (int16_t)(((int32_t)py + (int32_t)px) >> 1));

    rec->screen.w.col = col;
    rec->screen.w.row = row;

    /* $133E8: flavor 6's progress count, read signed. */
    if (rec->flavor == 6u) {
        sis_rlink_fill((int16_t)(int8_t)rec->loop2_n);
    }

    /* $13402: flavor 3's frame cursor, as a cue. */
    if (rec->flavor == 3u) {
        int16_t at = (int16_t)((rec->anim - rec->anim_a) >> 3);

        if (rec->anim_a == SIS_IDENTITY_ADDR) {
            at = (int16_t)(at + 7);
        }
        sis_palette_push((int16_t)(int8_t)sis_projcue[at]);
    }

    /* $13440: and the frame is now the one shown. */
    rec->anim_shown = rec->anim;
}

/* $12D46, tagged for tools/audit.py (FUN_00012d46).
 *
 * FOURTEEN INSTRUCTIONS, and the whole of it is the sentinel. $12D6E
 * answers a record ADDRESS or -1, both in D0, and $12D56 compares the
 * FULL LONG against -1 rather than testing its sign.
 *
 * WHICH MAKES NO DIFFERENCE ON ANY REACHABLE INPUT, and saying so is
 * worth more than implying a hazard. sis_drivetab holds 25 fixed
 * addresses, $400A9C to $4012AC on a $56 stride, every one of them
 * positive, so `>= 0` and `!= -1` agree on all 26 values D0 can carry
 * here. The long compare is kept because it is what the ROM does, not
 * because a sign test would be wrong; a teeth run found the two
 * indistinguishable and the mutation was dropped as unreachable
 * rather than left looking uncaught.
 *
 * THE RECORD IS NOT RE-READ. $12D48 saves the caller's long in D2
 * across the search and $12D5A pushes it back, so the script that
 * lands at +$3A is the one the caller passed and not anything $12D6E
 * leaves behind. */
void sis_drive_plant(int32_t script)
{
    const int32_t rec = sis_rom_12d6e();

    if (rec != -1) {
        sis_drive_op(SIS_AS(struct sis_drive_rec, (uint32_t)rec), 0, script);
    }
}

/* $12DAE, tagged for tools/audit.py (FUN_00012dae).
 *
 * IS THIS SPAWN RECORD ALREADY REPRESENTED? $12DFA asks before planting
 * one, so a band crossed twice does not stack two copies of the same
 * script onto two drive records.
 *
 * IT WALKS THE CONTIGUOUS ARRAY, NOT THE POINTER TABLE, and the pair of
 * routines either side of it do the opposite: $12DB6 is
 * `movea.l #$400A9C,A1` with `adda.l #$56` per step, where $12D6E reads
 * the 25 longs at $1F016. Both reach the same records, because that ROM
 * table holds $400A9C through $4012AC on exactly that stride. Two
 * spellings of one walk, and this is the one that needs no ROM.
 *
 * STATUS MUST BE 1 EXACTLY. $12DBE is a `cmpi.b #1`, not a test for
 * nonzero, so a record in any other live state is passed over as though
 * it were free. Nothing here corrects that, and the differential stages
 * a 2 to hold the reading.
 *
 * A NULL SCRIPT MATCHES BY FLAVOR INSTEAD. $12DD2 re-reads the same
 * long $12DC6 already loaded and takes the flavor arm only when it is
 * zero: a record asking to roll for its script collides with any live
 * flavor $0C rather than with a pointer. The port reads the field once,
 * because nothing between the two reads writes it. */
int32_t sis_drive_holds(const struct sis_spawn_rec *spawn)
{
    const sis_ptr script = spawn->script;
    int k;

    for (k = 0; k != SIS_DRIVEREC_COUNT; k++) {
        const struct sis_drive_rec *const rec = &sis_driverec[k];

        if (rec->status != 1) {
            continue;
        }
        if (script == rec->script_park) {
            return 1;
        }
        if (script == 0 && rec->flavor == 0x0C) {
            return 1;
        }
    }
    return 0;
}
