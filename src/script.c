/* $12896: the drive records' script interpreter.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See script.h for the arity.
 */

#include <stdint.h>

#include "script.h"

#include "display_mob.h"
#include "drive.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "recmap.h"
#include "romcall.h"
#include "romdata.h"
#include "sndcue.h"

/* HOW CLOSE A SLOT HAS TO BE FOR OPCODE 8, in cells, and it is a BOX and
 * not a radius: $12B1C and $12B26 bound each axis against 3
 * independently, after $12B06 has taken the difference down by 19. */
#define SIS_SCRIPT_NEAR 3

/* The cursor reads. Each advances by what it took, which is what makes
 * the script a byte stream rather than a table: $128A4 and the twenty
 * other `addq.l #0x2,(0x36,A2)` sites are the only thing that moves it
 * besides the jumps. */
static uint16_t sis_script_word(struct sis_drive_rec *rec)
{
    uint16_t w = rd_be16(SIS_AT(rec->script_pc));

    rec->script_pc += 2;
    return w;
}

/* A BYTE OPERAND STILL COSTS A WORD. $12940 reads `(0x1,A0)`, the low
 * half of the word the cursor is on, and the cursor still advances two:
 * the script's operands are word-aligned and the narrow ones waste the
 * high byte. */
static uint8_t sis_script_byte(struct sis_drive_rec *rec)
{
    uint8_t b = *SIS_AT(rec->script_pc + 1u);

    rec->script_pc += 2;
    return b;
}

/* A FRAMES OPERAND IS A POINTER IN THE STREAM, not a long. scriptgen
 * emits those members as `const struct sis_frame *const *` and the
 * linker relocates them, so the stream holds OUR list's address rather
 * than four bytes to call an address. On the board that is the same
 * four bytes $1293C loaded.
 *
 * AND THE STREAM IS ALIGNED TO A WORD, which is why the operand is read
 * through a packed member: a script is a run of words with pointers cut
 * into it, so a pointer in one sits wherever the words before it leave
 * it. SIS_BE says exactly that, and on the 68010, where a long needs
 * only an even address, it is still one move.l. */
struct sis_script_frames_at {
    const struct sis_frame *const *v SIS_BE;
};

static const struct sis_frame *const *sis_script_frames(
    struct sis_drive_rec *rec)
{
    const struct sis_script_frames_at *const at =
        SIS_AS_CONST(struct sis_script_frames_at, rec->script_pc);

    rec->script_pc += (sis_ptr)sizeof at->v;
    return at->v;
}

/* THE SCRIPT'S UNIT FOR A POSITION IS A CELL. $1290A shifts the word
 * left by 19, which is sixteen for the fraction and three more for the
 * eight pixels in a cell, so a script places a record on the grid and
 * never between. The ground word at $12932 shifts by 16 instead: that
 * one is in pixels. */
static uint32_t sis_script_cell(uint16_t w)
{
    return (uint32_t)(int32_t)(int16_t)w << 19;
}

/* COUNT DOWN AND GO BACK WHILE IT IS NOT ZERO, which $12B86 and $12BC4
 * spell the same way twice. A COUNT THAT ARRIVES AT ZERO LOOPS FOREVER:
 * the test comes before the decrement, so zero jumps back without ever
 * being touched, and the only way out of that arm is a script that never
 * sets a zero. */
static uint8_t sis_script_loop(struct sis_drive_rec *rec, uint8_t n,
                               uint32_t top)
{
    if (n == 0u) {
        rec->script_pc = top;
        return n;
    }

    n = (uint8_t)(n - 1u);
    if (n != 0u) {
        rec->script_pc = top;
    }
    return n;
}

/* $12896, tagged for tools/audit.py (FUN_00012896).
 *
 * RUN ONE DRIVE RECORD'S SCRIPT UNTIL IT YIELDS. The cursor at +$36
 * walks a word at a time and nineteen opcodes dispatch off it; six of
 * them hand the record to a mode and stop, the rest run on. An opcode
 * outside 0 to $12 stops too, $128B4 and $128C0 bounding the index
 * before the jump, so a script walking off its end stops rather than
 * jumping into whatever follows the table.
 *
 * THE SIX THAT STOP ARE THE SIX THAT SET A MODE: 1, 2, 3, $0F and $11
 * write +$1A, and 1 through 3 are the three $13068 then paces. That is
 * what the loop means: the interpreter runs the setup opcodes of a
 * sequence in one go and hands back when the record has something to do
 * for a while.
 *
 * TWO WALKS OVER THE SLOTS AND ONLY ONE OF THEM ADVANCES. Opcode 8's at
 * $12AF2 steps the pointer INSIDE its live test, so a dead slot is
 * examined again on the next pass while the counter moves on; opcode
 * $12's at $12CB4 steps it outside. The port carries that, which is why
 * the two loops are written out rather than sharing a walker. See the
 * comment on opcode 8 for what it costs.
 */
void sis_script_run(struct sis_drive_rec *rec)
{
    uint8_t again;

    do {
        int16_t op = (int16_t)sis_script_word(rec);

        again = 0;

        if (op < 0 || op > 0x12) {
            break;
        }

        switch (op) {
        case 0:
            /* $128FC: PLACE AND REGISTER. Three words put the record on
             * the grid, two bytes say what it is, and which of the two
             * arms below runs is the first of them. */
            rec->pos_x.all = sis_script_cell(sis_script_word(rec));
            rec->pos_y.all = sis_script_cell(sis_script_word(rec));
            rec->ground.all = (uint32_t)(int32_t)(int16_t)
                sis_script_word(rec) << 16;
            rec->draw_as = sis_script_byte(rec);
            rec->flavor = sis_script_byte(rec);
            rec->anim_shown = sis_animempty;

            if (rec->draw_as == 1u) {
                /* $12964: A SINGLE-RECORD DRAW TAKES THREE MORE
                 * OPERANDS and publishes at once. It does NOT go into
                 * the motion list, which is the whole of what draw_as
                 * selects. */
                rec->draw_col = (int16_t)sis_script_word(rec);
                rec->draw_rowoff = (int16_t)sis_script_word(rec);
                rec->anim_a = sis_script_frames(rec);
                rec->anim = rec->anim_a;
                sis_drive_project(rec);
            } else {
                rec->anim = sis_animempty;
                /* $129A2 PUSHES +$19 AND $129AC +$1F, and the last push
                 * lands first, so $18E6C is handed (flavor, index): the
                 * pair sis_mob_add takes. Both are sign-extended twice
                 * on the way out. */
                sis_mob_add((int32_t)(int16_t)(int8_t)rec->flavor,
                            (int32_t)(int16_t)(int8_t)rec->index);

                if (rec->flavor == 6u) {
                    /* $129C6: FLAVOR 6 ARRIVES WITH A CENSUS. The count
                     * it raises is the one $12F44's kill lowers, and
                     * only for this flavor on both sides. */
                    rec->unk_52 = 0;
                    rec->unk_54 = 0x500;
                    sis_ram_75e[0] = 0;
                    sis_reccount[0]++;
                    rec->loop2_n = 0;
                }
            }

            if (rec->flavor == 3u) {
                /* $129E8: FLAVOR 3 ARMS THE THREE CURSORS $13068 STEPS,
                 * and the seed is off screen in both halves so nothing
                 * is drawn before the first projection. The counts are
                 * one byte every two addresses, which is why these are
                 * indices 0, 2 and 4. */
                rec->screen.all = 0xFFFFFE00u;
                sis_drive_cursors[0] = sis_driveanim1;
                sis_drive_counts[0] = 2;
                sis_drive_cursors[1] = sis_driveanim2;
                sis_drive_counts[2] = 3;
                sis_drive_cursors[2] = sis_driveanim3;
                sis_drive_counts[4] = 3;
            }
            again = 1;
            break;

        case 1:
            /* $12A2C: MOVE. The record steps its velocity every
             * move_rate calls from here on, out of sequence B. */
            rec->delay = (int16_t)sis_script_word(rec);
            rec->move_rate = sis_script_byte(rec);
            rec->anim = rec->anim_b;
            rec->move_tick = 0;
            rec->mode = 1;
            break;

        case 2:
            /* $12A70: ANIMATE IN PLACE, out of sequence A. FLAVOR $0A
             * ANNOUNCES ITSELF, and the cue goes out before the operands
             * are even read. */
            if (rec->flavor == 0x0Au) {
                sis_sound_request(0x60);
            }
            rec->delay = (int16_t)sis_script_word(rec);
            rec->anim_rate = sis_script_byte(rec);
            rec->anim = rec->anim_a;
            rec->anim_tick = 0;
            rec->mode = 2;
            break;

        case 3:
            /* $12AB6: WAIT. Mode 0 is the one arm that reads `delay`. */
            rec->delay = (int16_t)sis_script_word(rec);
            rec->mode = 0;
            break;

        case 4:
            rec->loop_n = sis_script_byte(rec);
            rec->loop_at = rec->script_pc;
            again = 1;
            break;

        case 5:
            /* THE COUNT COMES BACK BY VALUE because the record's storage
             * order is reversed and GCC will not hand out the address of
             * a member of one. The zero arm then writes the byte it did
             * not change, which the board compares as state rather than
             * as a write log. */
            rec->loop_n = sis_script_loop(rec, rec->loop_n, rec->loop_at);
            again = 1;
            break;

        case 6:
            rec->loop2_n = sis_script_byte(rec);
            rec->loop2_at = rec->script_pc;
            again = 1;
            break;

        case 7:
            rec->loop2_n =
                sis_script_loop(rec, rec->loop2_n, rec->loop2_at);
            again = 1;
            break;

        case 8: {
            /* $12ACC: BRANCH IF A MARBLE IS ON TOP OF THIS RECORD, and
             * the word operand is a mode: anything but zero skips the
             * test and falls straight through.
             *
             * EVERY HIT PLAYS THE CUE. The walk does not stop on the
             * first one, so with both marbles inside the box the sound
             * goes out twice.
             *
             * AND A DEAD SLOT IS EXAMINED TWICE. $12B3C's pointer step
             * sits under the live test while $12B46's counter step does
             * not, so a dead slot 0 costs the walk both its passes and
             * slot 1 is never looked at. That is Atari's, and a port
             * walking the array by index would quietly fix it.
             *
             * THE SKIP IS TWO BYTES AND THE TARGET IS FOUR. $12B62 is
             * `addq.l #0x2` where $12D32's is `#0x4`, so a script whose
             * test fails here resumes inside the high half of its own
             * branch target. Carried as written. */
            uint16_t mode = sis_script_word(rec);
            uint8_t hit = 0;

            if (mode == 0u) {
                const struct sis_player_rec *p = sis_slots;
                uint8_t i = 0;

                /* THE COUNTER IS SIGN-EXTENDED FROM A BYTE, $12B48's
                 * `ext.w` on it, and compared against the cell as a
                 * word. Equality, so the two widths only have to agree
                 * on the values a live board holds. */
                while ((int16_t)(int8_t)i != (int16_t)sis_nslots) {
                    if (p->status == 1u) {
                        int16_t dx = (int16_t)
                            (((int32_t)p->pos_x.all
                              - (int32_t)rec->pos_x.all) >> 19);
                        int16_t dy = (int16_t)
                            (((int32_t)p->pos_y.all
                              - (int32_t)rec->pos_y.all) >> 19);

                        if (dx >= 0 && dx < SIS_SCRIPT_NEAR
                            && dy >= 0 && dy < SIS_SCRIPT_NEAR) {
                            hit = 1;
                            sis_sound_request(0x31);
                        }
                        p++;
                    }
                    i = (uint8_t)(i + 1u);
                }
            }

            if (hit != 0u) {
                rec->script_pc = rd_be32(SIS_AT(rec->script_pc));
            } else {
                rec->script_pc += 2;
            }
            again = 1;
            break;
        }

        case 9:
            rec->script_pc = rd_be32(SIS_AT(rec->script_pc));
            again = 1;
            break;

        case 10: {
            /* $12BF6: CALL. The return is the cursor PAST the target,
             * so a script returns to the opcode after the call. */
            uint32_t to = rd_be32(SIS_AT(rec->script_pc));

            rec->script_ret = rec->script_pc + 4u;
            rec->script_pc = to;
            again = 1;
            break;
        }

        case 11:
            rec->script_pc = rec->script_ret;
            again = 1;
            break;

        case 12:
            /* $12C14 and $12C2C: LOAD A SEQUENCE. Each points `anim` at
             * what it loaded as well, so the switch shows on the frame
             * it is read rather than the next time a mode starts. */
            rec->anim_a = sis_script_frames(rec);
            rec->anim = rec->anim_a;
            again = 1;
            break;

        case 13:
            rec->anim_b = sis_script_frames(rec);
            rec->anim = rec->anim_b;
            again = 1;
            break;

        case 14:
            /* $12C44: SET THE VELOCITY, a 256th of a pixel per unit. */
            rec->vel_x.all = (uint32_t)(int32_t)(int16_t)
                sis_script_word(rec) << 8;
            rec->vel_y.all = (uint32_t)(int32_t)(int16_t)
                sis_script_word(rec) << 8;
            again = 1;
            break;

        case 15:
            /* $12C6C: DIE. $12F44's sub-op 1, with a zero the kill arm
             * never looks at. */
            sis_drive_op(rec, 1, 0);
            break;

        case 16:
            /* $12A5C: STEP ONCE, outside any mode's pacing. */
            rec->pos_x.all += rec->vel_x.all;
            rec->pos_y.all += rec->vel_y.all;
            again = 1;
            break;

        case 17:
            /* $12C84: WAIT FOR A REGION. The record parks in mode 4 with
             * its return pointing at THIS opcode rather than the next,
             * so when $13966 finds it and runs the script again the
             * region test below runs from the top. */
            rec->script_ret = rec->script_pc - 2u;
            rec->mode = 4;
            rec->region = sis_script_byte(rec);
            break;

        default: {
            /* $12CA8: BRANCH IF NO MARBLE IS IN THIS REGION OR THE ONE
             * ABOVE IT. The second test is the asymmetric one: a slot
             * one region further on counts only from region $1E up, so
             * the look-ahead applies to the late regions and not the
             * early ones.
             *
             * AND THE CUE COMES FROM sis_regioncue, whose base is six
             * longs past the table $13966 reads. The two hold the odd
             * and even halves of one $47-$52 run, which is why a single
             * array with an interleaved reading once looked right. */
            uint8_t clear = 1;
            const struct sis_player_rec *p = sis_slots;
            uint8_t i = 0;

            while ((int16_t)(int8_t)i != (int16_t)sis_nslots) {
                /* TWO TESTS, ONE OUTCOME. $12CC4's `beq` and the pair at
                 * $12CDC and $12CE4 all reach the same `clr.b D2`, which
                 * is why they are one condition here: the equal case
                 * short-circuits exactly as the branch does, and keeping
                 * them as two arms with the same body is what
                 * clang-tidy's branch-clone objected to. The second
                 * half's `ext.l` on both bytes is the signed read. */
                if (p->status == 1u
                    && (p->region == rec->region
                        || ((int32_t)(int8_t)p->region
                                == (int32_t)(int8_t)rec->region + 1
                            && (int8_t)p->region >= 0x1E))) {
                    clear = 0;
                }
                p++;
                i = (uint8_t)(i + 1u);
            }

            if (clear != 0u) {
                const int32_t ix =
                    (int32_t)(int8_t)rec->region - SIS_CUE_ORIGIN;

                rec->script_pc = rd_be32(SIS_AT(rec->script_pc));
                if (ix >= 0 && ix < (int32_t)SIS_REGIONCUE_COUNT) {
                    sis_sound_request((int32_t)sis_regioncue[ix]);
                }
            } else {
                rec->script_pc += 4;
            }
            again = 1;
            break;
        }
        }
    } while (again != 0u);
}
