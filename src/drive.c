/* $12F44 and $13334: the drive records' start, stop and projection.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See drive.h for the arity and what each sub-op reads.
 */

#include <stdint.h>

#include "drive.h"

#include "drivetab.h"  /* sis_freescan, $12D46's own first call */

#include "cpuops.h"
#include "display_mob.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"
#include "rng.h"
#include "palette.h"
#include "rlink.h"
#include "romcall.h"
#include "romdata.h"
#include "script.h"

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
    sis_mob_remove(rec->flavor, rec->index);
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
        if (*rec->anim == SIS_FRAME_END) {
            return;
        }

        /* $13366: a 1 always registers; a 2 registers only in mode 1 or
         * mode 2. $1337C falls past the registration entirely for a 2 in
         * any other mode and projects anyway. */
        if (rec->draw_as != 2u || rec->mode == 2u || rec->mode == 1u) {
            /* The cell holds a cursor; writing one needs no byte
             * order, only the pointer. */
            wr_be32(sis_draw_frame, SIS_OFF(rec->anim));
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
    row = (int16_t)((int16_t)((int16_t)(rec->ground.w.whole + (int16_t)sis_camtotal)
                              + 0x54)
                    - (int16_t)(((int32_t)py + (int32_t)px) >> 1));

    rec->screen.w.col = col;
    rec->screen.w.row = row;

    /* $133E8: flavor 6's progress count, read signed. */
    if (rec->flavor == 6u) {
        sis_rlink_fill((int16_t)(int8_t)rec->loop2_n);
    }

    /* $13402: flavor 3's frame cursor, as a cue. $13424 adds the row
     * stride rather than a bias, so this picks the arm: indexing
     * sis_projcue[arm][at] would cost a multiply by seven, where the
     * two arms as pointers are a compare and a lea. */
    if (rec->flavor == 3u) {
        /* A DRAWREQ ROW IS TWO LONGS, which is why the ROM shifted a
         * byte difference by three: anim_a names a drawreq table, so one
         * row is two of this cursor's entries. The cast compares the two
         * tables as addresses because their element types differ, a
         * drawreq entry being a part pointer and not a frame. */
        const int16_t at = (int16_t)((rec->anim - rec->anim_a) / 2);
        const uint8_t *arm = ((const void *)rec->anim_a
                              == (const void *)sis_drawreq_21192)
                                 ? sis_projcue[1]
                                 : sis_projcue[0];

        sis_palette_push((int16_t)(int8_t)arm[at]);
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
    struct sis_drive_rec *const rec = sis_freescan();

    if (rec != NULL) {
        sis_drive_op(rec, 0, script);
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
int32_t sis_drive_holds(const struct sis_script_entry *spawn)
{
    const sis_ptr script = SIS_OFF(spawn->script);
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

/* THE FOUR SCRIPTS A NULL SPAWN RECORD ROLLS FOR. $12E5A and $12E5C
 * scale $13A98's answer twice, `asl.l #2` then `asl.w #2` on the low
 * word, so a roll of 0 through 3 selects one of four 16-byte groups.
 * The second shift is on the WORD, which costs nothing here because the
 * first leaves at most 12. */
#define SIS_SPAWNROLL_GROUP 4

/* The work both spawn arms share: stamp the band onto the record and
 * arm it with a script.
 *
 * THE BAND IS SIGN-EXTENDED FROM A BYTE TO A WORD. $12E7E does
 * `move.b (A2),D0b; ext.w D0w; move.w D0w,(0x52,A0)` and $12E86 the
 * same for the second, so a band byte of $F0 would reach the record as
 * -16 and not as 240.
 *
 * WHICH NO DATA IN THIS ROM EXERCISES. All six spawn lists were read
 * end to end, $1DF26 through the $FF at $1E0D0, and every band byte in
 * them is between $00 and $40; a teeth run found zero-extending the
 * stamp indistinguishable, and the mutation was dropped as unreachable
 * rather than left looking uncaught. The extension is kept because it
 * is the instruction Atari wrote, and because the OTHER two bytes in
 * these comparisons, the positions the caller passes, genuinely do go
 * negative: $14500's `asr.l #4` on a position below the camera's +$10
 * is what makes `blt` and `ble` the right branches to transcribe.
 *
 * THE RECORD ARRIVES AS A LONG because that is what the free-record
 * scan answers with: an address or -1 in the same register. The
 * caller has already ruled out the -1. */
static void scroll_plant_one(struct sis_drive_rec *r,
                             const struct sis_script_entry *spawn,
                             sis_ptr script)
{
    r->unk_52 = (int16_t)(int8_t)spawn->lo;
    r->unk_54 = (int16_t)(int8_t)spawn->hi;
    sis_drive_op(r, 0, (int32_t)script);
}

/* Phase one of $12DFA: walk the level's spawn list and plant what the
 * new position has brought into range.
 *
 * IT RETURNS EARLY WHEN THE TABLE IS FULL rather than skipping that
 * record. $12E7A and $12EB8 both branch to $12EE6, which is the sweep,
 * so a -1 from the free-record scan abandons the rest of the list and
 * goes straight on to retiring. Splitting the two phases into two
 * functions is how that branch is spelled without a goto.
 *
 * AND NOTHING CAN SEE THE DIFFERENCE, which is worth saying rather than
 * implying. A `continue` here would walk the rest of the list asking
 * for a free record that is not coming, plant nothing, and reach the
 * same sweep: the scan has no side effect, so the two spellings differ
 * only in how many times it is called. A teeth run confirmed it and the
 * mutation was dropped as equivalent. The ROM's branch is kept because
 * it is the ROM's and costs nothing. */
static void scroll_plant(int8_t was, int8_t now)
{
    const struct sis_script_entry *spawn = sis_script_levels[sis_level];

    for (; spawn->lo != SIS_SCRIPT_END; spawn++) {
        if (sis_drive_holds(spawn) != 0) {
            continue;
        }

        /* THE NEW POSITION MUST BE ON A BOUNDARY, not merely inside.
         * $12E30 and $12E34 compare it against each end and nothing
         * between, so a band entered by a jump of more than one lands
         * on neither and plants nothing. */
        if (now != (int8_t)spawn->lo && now != (int8_t)spawn->hi) {
            continue;
        }

        /* AND THE OLD POSITION MUST BE OUTSIDE IT. $12E3E is a `blt` on
         * the low end and $12E46 a `ble` on the high one, so the band is
         * closed: a record already in range is left alone. */
        if (was >= (int8_t)spawn->lo && was <= (int8_t)spawn->hi) {
            continue;
        }

        if (spawn->script != NULL) {
            struct sis_drive_rec *const rec = sis_freescan();

            if (rec == NULL) {
                return;
            }
            scroll_plant_one(rec, spawn, SIS_OFF(spawn->script));
            continue;
        }

        /* THE ROLL PLANTS FOUR, AND THE GROUP IS CHOSEN ONCE. $12E5E
         * computes A3 before the loop and $12E90 reads through it with
         * a post-increment, so the four records take four consecutive
         * scripts out of one group rather than four rolls. */
        {
            const uint32_t group =
                (uint32_t)(uint16_t)sis_rand(SIS_SPAWNROLL_GROUP);
            const uint16_t *const *const base = sis_script_subtabs[group];
            int k;

            for (k = 0; k != 4; k++) {
                struct sis_drive_rec *const rec = sis_freescan();

                if (rec == NULL) {
                    return;
                }
                scroll_plant_one(rec, spawn, SIS_OFF(base[k]));
            }
        }
    }
}

/* Phase two of $12DFA: retire the live records the scroll has left.
 *
 * IT WALKS THE CONTIGUOUS ARRAY, like $12DAE and unlike $12D6E, and it
 * reads +$52 and +$54 of EVERY live record without asking its flavor.
 * See the note on those two fields in mobrec.h for what that means for
 * a flavor-6 record. */
static void scroll_retire(int8_t was, int8_t now)
{
    int k;

    for (k = 0; k != SIS_DRIVEREC_COUNT; k++) {
        struct sis_drive_rec *const rec = &sis_driverec[k];

        if (rec->status == 0) {
            continue;
        }

        /* THE TWO TESTS ARE AN OR, AND THE FIRST FALLS INTO THE SECOND.
         * $12EFE branches to the high-end test when the old position is
         * not the low end, and $12F08 falls through to it as well when
         * the old position IS the low end but the new one has not gone
         * below it. So a record is retired when the scroll left either
         * end outward, and a band whose two ends are equal is tested
         * twice rather than once. */
        if ((was == rec->unk_52 && now < rec->unk_52) ||
            (was == rec->unk_54 && now > rec->unk_54)) {
            sis_drive_op(rec, 1, 0);
        }
    }
}

/* $12DFA, tagged for tools/audit.py (FUN_00012dfa).
 *
 * THE SCROLL CROSSED A BAND. Plant the records whose band the course
 * has just come into, then retire the live ones whose band it has just
 * left. $144E4 calls it with the position before and after the move,
 * each already reduced to a signed byte.
 *
 * BOTH ARGUMENTS ARRIVE AS LONGS AND ONLY THEIR LOW BYTES ARE READ.
 * $12DFE and $12E02 are `move.b` at $1B(SP) and $1F(SP), the fourth
 * byte of each pushed long, and every later use sign-extends from
 * there: phase one compares them with `cmp.b` against the spawn
 * record's two bytes, phase two with `ext.w` then `cmp.w` against the
 * drive record's two words. A port reading words would agree on every
 * call the game makes, because $14502 and $14518 narrow to a byte
 * before pushing.
 *
 * THE LEVEL IS READ ONCE, at the top, where the ROM reads it once at
 * $12E06. Nothing in either phase writes it. */
void sis_drive_scroll(int32_t from, int32_t to)
{
    const int8_t was = (int8_t)from;
    const int8_t now = (int8_t)to;

    scroll_plant(was, now);
    scroll_retire(was, now);
}

/* THE FORWARD LIST'S LAST ENTRY, and $130B2 reads it as a value: the
 * fourth frame of sis_driveframes is what tells the ping-pong's two
 * halves apart, so the address is spelled as that frame rather than as
 * a literal. */
#define SIS_DRIVE_SWEEP_FAR (&sis_driveframes[3])

/* STEP ONE CURSOR OF THE FLAVOR-3 TRIPLE, the shape $130D6 and $1310C
 * share: count down, and on reaching zero reload the count, advance the
 * cursor by a long, and restart the list if the new entry is the
 * terminator. The two flat lists restart unconditionally; the first one
 * does not, which is why it is written out above instead. */
static void sis_drive_cursor_step(uint8_t *count,
                                  const struct sis_frame *const **cursor,
                                  uint8_t reload,
                                  const struct sis_frame *const *restart)
{
    count[0]--;
    if (count[0] != 0u) {
        return;
    }
    count[0] = reload;
    ++*cursor;
    if (**cursor == SIS_FRAME_END) {
        *cursor = restart;
    }
}

/* $13068, tagged for tools/audit.py (FUN_00013068).
 *
 * ONE DRIVE RECORD'S FRAME. Five modes dispatch off +$1A through a jump
 * table at $13176, and each either steps the record on or marks it for
 * publication. A status of zero returns at once, which is what makes
 * $12FD0's walk over all 25 records cheap.
 *
 * THE DISPATCH IS BOUNDED BOTH WAYS. $13154 and $13160 give up on a
 * mode below 0 or above 4, falling through to the tail, so a sixth mode
 * is a no-op rather than a jump through the table's end. The byte is
 * read SIGNED, `move.b` then `ext.w`/`ext.l`, so a mode of $FF is
 * negative and takes that exit.
 *
 * THE LOOP AT THE TAIL IS THE PART WORTH READING TWICE. $132A8 compares
 * the mode against the one the arm started from and runs the dispatch
 * AGAIN when it changed to 1 and the new mode's rate is zero. A move
 * with no rate never matures on its own, so the record would sit there
 * for a frame; this hands it straight back to the dispatch, where mode
 * 1's arm matures immediately because tick and rate are both zero. Any
 * other change, or a rate that is set, leaves the loop.
 *
 * FLAVOR 3 STEPS THREE CURSORS THAT ARE NOT IN THE RECORD. They live in
 * sis_drive_counts and sis_drive_cursors, one byte and one long each,
 * and $129E8 seeds all three when the script starts. The counters run
 * whether or not the record's own mode does anything with them, so they
 * are stepped before the dispatch and not inside an arm.
 *
 * THE PUBLISH AT THE END IS NOT THE ONLY ONE. Modes 1 and 2 call
 * sis_drive_project themselves when their pacing pair matures, and the
 * tail publishes only when an arm asked for it and draw_as is not 1.
 * That is the field's own note: a 1 is drawn through the single-record
 * pair, so publishing it here would be the second write of the frame. */
void sis_drive_step(struct sis_drive_rec *rec)
{
    uint8_t was;
    int32_t publish;

    if (rec->status == 0u) {
        return;
    }

    was = rec->mode;
    publish = 0;

    if (rec->flavor == 3u) {
        /* The first cursor, the ping-pong. $130A4 advances before it
         * looks, so the entry tested is the new one and the entry the
         * restart is chosen from is the one just left behind. */
        sis_drive_counts[0]--;
        if (sis_drive_counts[0] == 0u) {
            sis_drive_counts[0] = 2;
            /* One entry on, and then read it: the ROM's +4 and its
             * reload through the address are both the cursor itself. */
            sis_drive_cursors[0]++;
            if (*sis_drive_cursors[0] == SIS_FRAME_END) {
                if (*(sis_drive_cursors[0] - 1) == SIS_DRIVE_SWEEP_FAR) {
                    /* EIGHT ENTRIES ON IS THE REVERSE WALK, the second
                     * list sis_driveanim1 holds, at $2121E. */
                    sis_drive_cursors[0] = sis_driveanim1 + 8;
                    sis_drive_counts[0] = (uint8_t)(sis_drive_counts[0] + 0x0Fu);
                } else {
                    sis_drive_cursors[0] = sis_driveanim1;
                    sis_drive_counts[0] = (uint8_t)(sis_drive_counts[0] + 0x1Eu);
                }
            }
        }
        sis_drive_cursor_step(&sis_drive_counts[2], &sis_drive_cursors[1], 3,
                              sis_driveanim2);
        sis_drive_cursor_step(&sis_drive_counts[4], &sis_drive_cursors[2], 3,
                              sis_driveanim3);
    }

    for (;;) {
        switch ((int8_t)rec->mode) {
        case 0:
            /* $131A4: WAIT. The script's own delay, and it runs the
             * script on only for a status of exactly 1. */
            if (rec->delay != 0) {
                rec->delay--;
                if (rec->delay == 0 && rec->status == 1u) {
                    sis_script_run(rec);
                }
            }
            publish = 1;
            break;

        case 1:
            /* $131D6: MOVE, paced by +$20 against +$21. On maturing it
             * adds the velocity pair to the position, projects, and
             * runs the script on if the sequence is spent. */
            if (rec->move_rate != 0u) {
                rec->move_tick++;
            }
            if (rec->move_rate == rec->move_tick) {
                rec->move_tick = 0;
                rec->pos_x.all = rec->pos_x.all + rec->vel_x.all;
                rec->pos_y.all = rec->pos_y.all + rec->vel_y.all;
                sis_drive_project(rec);
                if (sis_drive_advance(rec) != 0) {
                    sis_script_run(rec);
                }
            } else {
                publish = 1;
            }
            break;

        case 2:
            /* $13224: ANIMATE, paced by +$22 against +$23. The position
             * is not touched; two flavors do something extra first. */
            if (rec->anim_rate != 0u) {
                rec->anim_tick++;
            }
            if (rec->anim_rate == rec->anim_tick) {
                rec->anim_tick = 0;
                if (rec->flavor == 6u) {
                    /* $1323E: THE THIRTIETH STEP RAISES sis_ram_75e,
                     * which is what $12FD0 reads before it plants. */
                    rec->loop2_n++;
                    if (rec->loop2_n == 0x1Eu) {
                        sis_ram_75e[0] = 1;
                    }
                }
                if (rec->flavor == 0x19u) {
                    /* $13262: HOW FAR INTO SEQUENCE A THE CURSOR IS,
                     * scaled by $90. The ROM shifted a BYTE difference
                     * right by three, which is a drawreq row: two of
                     * this cursor's entries to the row, so subtracting
                     * the pointers and halving is the same index. The
                     * ROM stores it as a WORD at $13272 before $1327E
                     * multiplies, so the product is of a truncated
                     * index and not of the long. */
                    uint32_t step =
                        (uint32_t)(rec->anim - rec->anim_a) / 2u;

                    sis_ram_45c = (int16_t)muls_w((int16_t)step, 0x90);
                }
                sis_drive_project(rec);
                if (sis_drive_advance(rec) != 0) {
                    sis_script_run(rec);
                }
            } else {
                publish = 1;
            }
            break;

        case 3:
            /* $13180: RESUME A PARKED SCRIPT. The park address becomes
             * the cursor and all three sequence fields are pointed at
             * the rest frame, so nothing is drawn until the script
             * loads a sequence of its own. */
            rec->script_pc = rec->script_park;
            rec->anim_b = sis_animempty;
            rec->anim_a = sis_animempty;
            rec->anim = sis_animempty;
            sis_script_run(rec);
            break;

        case 4:
            /* $131C8: REST. The sequence alone goes to the rest frame,
             * and the record keeps waiting in this mode. */
            rec->anim = sis_animempty;
            publish = 1;
            break;

        default:
            /* Outside 0 to 4: $13154 and $13160's exit. */
            break;
        }

        if (was == rec->mode || rec->mode != 1u || rec->move_rate != 0u) {
            break;
        }
        was = rec->mode;
    }

    if (rec->draw_as != 1u && publish != 0) {
        sis_drive_project(rec);
    }
}

/* $12FD0, tagged for tools/audit.py (FUN_00012FD0).
 *
 * THE DRIVE TICK: three unrelated pieces of per-frame work in one
 * routine, which is how Atari wrote it.
 *
 * FIRST, ON LEVEL 2 ONLY, a scan of the live player slots for one whose
 * region is 9 or 10 ($12FFA and $13004), with sis_ram_75e set. The
 * first that matches gets sis_script_plant through $12D46 and the scan
 * STOPS: $1301A branches past the rest of the loop, so a second
 * qualifying slot in the same frame is not planted. Level 2 is the
 * level word at $400394, zero based, so this is the third course.
 *
 * SECOND, if sis_reccount is nonzero, $11AC2, which this port does not
 * own: it is a reverse entry.
 *
 * THIRD AND UNCONDITIONALLY, $13068 over all 25 drive records. The
 * count is a literal byte in the ROM ($1305C compares 25) and not the
 * array's length, which is why it is written as a comparison against
 * the array's count here: they agree, and the map is the authority.
 *
 * THE TWO COUNTERS ARE BYTES and the slot one is compared as a WORD
 * against sis_nslots ($13028's `ext.w` before $1302C's `cmp.w`). With
 * two slots that is academic; with the count a byte it would not be. */
void sis_drive_tick(void)
{
    int8_t i;

    if ((int16_t)sis_level == 2) {
        struct sis_player_rec *rec = &sis_slots[0];

        for (i = 0; (int16_t)i != (int16_t)sis_nslots; i++, rec++) {
            if (rec->status == 1u && sis_ram_75e[0] != 0u
                && (rec->region == 10u || rec->region == 9u)) {
                /* OUR STREAM'S POINTER, like every other planter.
                 * This stored Atari's $1D854 for a while because
                 * diff_12fd0.rhai asserted it, which had the test
                 * deciding the port: the record holds a pointer the
                 * interpreter reads opcodes through, and ours is the
                 * stream this program carries. Same bytes either way,
                 * so nothing shows but a pointer comparison. */
                sis_drive_plant((int32_t)SIS_OFF(sis_script_plant));
                break;
            }
        }
    }

    if (sis_reccount[0] != 0u) {
        sis_rlink_seed();
    }

    for (i = 0; i != (int8_t)SIS_DRIVEREC_COUNT; i++) {
        sis_drive_step(&sis_driverec[i]);
    }
}

/* $132E0, tagged for tools/audit.py (FUN_000132e0).
 *
 * ADVANCE THE FRAME CURSOR AND SAY WHETHER THE SEQUENCE IS SPENT.
 * anim points into a table of frame pointers, so a step is four bytes,
 * and a record with draw_as set takes two: that is how a record drawn
 * through the single-record pair walks its list at twice the rate.
 *
 * $FFFFFFFF ENDS THE TABLE and the reload is chosen on mode: 2 takes
 * anim_a and everything else anim_b. The reload happens before the
 * delay is touched, so a spent sequence restarts whatever the delay
 * then decides.
 *
 * THE ANSWER IS 1 ON ONE PATH ONLY: the table ended AND the delay was
 * already counting AND this call took its last count. A delay of zero
 * answers 0, which is the $1332A arm and is easy to get backwards,
 * romcall.h having described it as answering 1. The differential has a
 * case for it.
 *
 * D1 IS A BYTE WIDENED TWICE. $1332C moves it into D0 and sign-extends
 * through word to long, so both callers' `tst.l D0` reads a value this
 * routine wrote rather than a leftover high half.
 */
int32_t sis_drive_advance(struct sis_drive_rec *rec)
{
    int32_t spent = 0;

    rec->anim++;
    if (rec->draw_as != 0u) {
        rec->anim++;
    }

    if (*rec->anim == SIS_FRAME_END) {
        spent = 1;
        rec->anim = (rec->mode == 2u) ? rec->anim_a : rec->anim_b;

        if (rec->delay == 0) {
            spent = 0;
        } else {
            rec->delay--;
            if (rec->delay != 0) {
                spent = 0;
            }
        }
    }

    return spent;
}
