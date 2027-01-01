/* $12896, on the host: all nineteen opcodes and the two slot walks.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHY EVERY OPCODE IS HERE AND NOT ON THE BOARD. The effects oracle
 * plants the calls the game makes, and what a window reaches is whatever
 * the scripts in it happen to run: a window cannot be asked for opcode 5
 * with a count of zero, or for a region branch whose slot sits one region
 * ahead. The scripts are data, so the arms are reachable from a host by
 * writing one, and that is the only place the odd corners of this
 * interpreter can be pinned.
 *
 * THE SCRIPTS LIVE IN THE IMAGE, as the record does. The cursor is an
 * absolute ROM pointer the interpreter dereferences through SIS_AT, so a
 * script in an ordinary global would be at an offset no image holds; each
 * group writes its words into the image and points the cursor at them.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "script.h"

#include "display_mob.h"
#include "drive.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "pace.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "romdata.h"
#include "sndcue.h"

/* THE FOUR CALLS THE ARMS REACH, counted rather than performed. They are
 * ports whose own files have their own groups; what this file is about
 * is WHICH arm reaches WHICH, with what.
 *
 * $13334 IS sis_drive_project NOW AND IS STILL STUBBED HERE, which is a
 * choice worth the sentence. drive.c cannot be linked into this file:
 * the other half of it is sis_drive_op, which this file stands in for,
 * and two definitions do not link. The projection's own behavior has its
 * own group in tests/test_drive.c, beside the routine. What these rows
 * check is the dispatch, and for that a count is the witness. */
static int n_13334;
static uint32_t seen_13334;

/* cppcheck-suppress constParameterPointer */
void sis_drive_project(struct sis_drive_rec *rec)
{
    seen_13334 = SIS_OFF(rec);
    n_13334++;
}

static int n_cue;
static int32_t cue[4];

/* $158AC ANSWERS NOW, for $117B2's coin path. Nothing here
 * reads it, so the stub gives the suppressed path's 0. */
int32_t sis_sound_request(int32_t id)
{
    if (n_cue < (int)(sizeof cue / sizeof cue[0])) {
        cue[n_cue] = id;
    }
    n_cue++;
    return 0;
}

static int n_add;
static int32_t add_type;
static int32_t add_index;

void sis_mob_add(int32_t type, int32_t index)
{
    add_type = type;
    add_index = index;
    n_add++;
}

static int n_op;
static int32_t op_sub;
static uint32_t op_rec;

/* cppcheck-suppress constParameterPointer */
void sis_drive_op(struct sis_drive_rec *rec, int32_t op, int32_t arg)
{
    op_rec = SIS_OFF(rec);
    op_sub = op;
    (void)arg;
    n_op++;
}

/* ROOM FOR A WIDER STREAM. A frames operand is a pointer, so a program
 * that spells several of them is longer here than the four bytes each
 * takes on the board. */
#define IMAGE_LEN 0x1000
#define REC_AT 0x40
#define SCRIPT_AT 0x200
#define SCRIPT2_AT 0x300
/* THREE LISTS THAT CAN BE TOLD APART, which is all $12345, $11111 and
 * $22222 ever were. */
static const struct sis_frame *list1[1] = { &sis_driveframes[0] };
static const struct sis_frame *list2[1] = { &sis_driveframes[1] };
static const struct sis_frame *list3[1] = { &sis_driveframes[2] };

#define ANIM_A list2
#define ANIM_B list3

static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

static struct sis_drive_rec *rec_at(uint32_t off)
{
    return (struct sis_drive_rec *)(void *)&image[off];
}

/* A record with an empty script at SCRIPT_AT and no live slots. */
static struct sis_drive_rec *stage(void)
{
    struct sis_drive_rec *r;

    memset(image, 0, sizeof image);
    sis_host_image = image;
    memset(sis_slots, 0, sizeof(sis_slots));
    memset((void *)sis_drive_cursors, 0, sizeof(sis_drive_cursors));
    memset(sis_drive_counts, 0, sizeof(sis_drive_counts));
    sis_nslots = 0;
    sis_reccount[0] = 5;
    sis_ram_75e[0] = 9;
    n_13334 = 0;
    seen_13334 = 0;
    n_cue = 0;
    n_add = 0;
    n_op = 0;

    /* A TERMINATOR WAITING AT THE SECOND SCRIPT, which every group that
     * branches needs: a zeroed image reads as opcode 0 over and over,
     * and opcode 0 runs on, so a branch into clear image walks the
     * cursor off the end of the image rather than stopping. ASan is what
     * said so, on the first group that jumped without one. */
    wr_be16(&image[SCRIPT2_AT], 0x13);

    r = rec_at(REC_AT);
    r->status = 1;
    r->script_pc = SCRIPT_AT;
    r->anim_a = ANIM_A;
    r->anim_b = ANIM_B;
    return r;
}

/* Write the script words, then the terminator that stops the walk: an
 * opcode of $13 is outside the table, which is the cheapest way to end a
 * run without entering an arm. */
static void program(uint32_t at, const uint16_t *words, unsigned n)
{
    unsigned i;

    for (i = 0; i != n; i++) {
        wr_be16(&image[at + 2u * i], words[i]);
    }
    wr_be16(&image[at + 2u * n], 0x13);
}

/* A STREAM ITEM IS A WORD OR A FRAMES OPERAND, because $0C and $0D
 * carry a POINTER and every other opcode carries words. scriptgen emits
 * those operands as pointer members and sis_script_frames reads one at
 * its own width, so a test that stages one plants a pointer where it
 * used to spell two words: on the board they are the same four bytes.
 */

struct sitem {
    int is_list;
    uint16_t w;
    const struct sis_frame *const *list;
};

#define W(x) { 0, (uint16_t)(x), NULL }
#define L(p) { 1, 0, (p) }

static void program_items(uint32_t at, const struct sitem *it, unsigned n)
{
    uint32_t off = 0;
    unsigned i;

    for (i = 0; i != n; i++) {
        if (it[i].is_list) {
            const struct sis_frame *const *v = it[i].list;

            memcpy(&image[at + off], (const void *)&v, sizeof v);
            off += (uint32_t)sizeof v;
        } else {
            wr_be16(&image[at + off], it[i].w);
            off += 2u;
        }
    }
    wr_be16(&image[at + off], 0x13);
}

#define RUN_I(r, ...)                                                     \
    do {                                                                  \
        static const struct sitem it__[] = { __VA_ARGS__ };                \
                                                                          \
        program_items(SCRIPT_AT, it__, sizeof it__ / sizeof it__[0]);      \
        sis_script_run(r);                                                 \
    } while (0)

#define RUN(r, ...)                                                       \
    do {                                                                  \
        static const uint16_t w__[] = { __VA_ARGS__ };                    \
                                                                          \
        program(SCRIPT_AT, w__, sizeof w__ / sizeof w__[0]);              \
        sis_script_run(r);                                                \
    } while (0)

static struct sis_player_rec *slot(unsigned i)
{
    return &sis_slots[i];
}

int main(void)
{
    struct sis_drive_rec *r;

    /* ---- A: the dispatch's own bounds -------------------------------- */
    {
        /* A1: AN OPCODE PAST THE TABLE STOPS THE RUN, and the cursor is
         * left past it: $128A4 advances before the range test, so a
         * stopped script resumes after the word that stopped it. The
         * edit this fails: a bound of $13 rather than $12. */
        static const int16_t out[] = { 0x13, 0x14, 0x7FFF };
        unsigned k;

        for (k = 0; k != sizeof out / sizeof out[0]; k++) {
            r = stage();
            wr_be16(&image[SCRIPT_AT], (uint16_t)out[k]);
            sis_script_run(r);
            assert(r->script_pc == SCRIPT_AT + 2u);
            assert(r->mode == 0);
            assert(n_13334 == 0 && n_cue == 0 && n_add == 0 && n_op == 0);
        }

        /* A2: AND SO DOES A NEGATIVE ONE, which is what the first of the
         * two tests is for. $FFFF read as unsigned would be far past the
         * bound and stop anyway; $8000 read as unsigned is $8000, still
         * past it. A WORD OF $0012 IS THE LAST ONE INSIDE, so the pair
         * is what pins the bound rather than either alone. */
        r = stage();
        wr_be16(&image[SCRIPT_AT], 0xFFFFu);
        sis_script_run(r);
        assert(r->script_pc == SCRIPT_AT + 2u);
        assert(n_cue == 0);

        /* $12 with no slots at all takes the clear branch, which is the
         * one arm reaching a cue, so this says the opcode ran. */
        r = stage();
        r->region = 0x1E;
        RUN(r, 0x12, 0, SCRIPT2_AT);
        assert(n_cue == 1);
    }

    /* ---- B: opcode 3, the wait -------------------------------------- */
    {
        /* B1: A WORD INTO `delay` AND MODE 0, and the run STOPS: the
         * record has something to do for a while. */
        r = stage();
        RUN(r, 3, 0x0064);
        assert(r->delay == 0x64);
        assert(r->mode == 0);
        assert(r->script_pc == SCRIPT_AT + 4u);

        /* B2: AND IT IS SIGNED. A port reading the operand as a word
         * into an unsigned field would make this $FF9C. */
        r = stage();
        RUN(r, 3, 0xFF9Cu);
        assert(r->delay == -100);
    }

    /* ---- C: opcodes 1 and 2, the two paced modes --------------------- */
    {
        /* C1: MOVE TAKES SEQUENCE B and clears its own tick. The two
         * sequences differ here, which is what separates the arms. */
        r = stage();
        r->move_tick = 7;
        RUN(r, 1, 0x0032, 0x0004);
        assert(r->delay == 0x32);
        assert(r->move_rate == 4);
        assert(r->anim == ANIM_B);
        assert(r->move_tick == 0);
        assert(r->mode == 1);
        assert(r->script_pc == SCRIPT_AT + 6u);
        assert(n_cue == 0);

        /* C2: THE RATE IS THE LOW BYTE OF ITS WORD. $12A40 reads
         * `(0x1,A0)`, so a high byte of $FF is thrown away; a port
         * reading the whole word would store 4 anyway and a port reading
         * the HIGH byte would store $FF. */
        r = stage();
        RUN(r, 1, 0x0032, 0xFF04u);
        assert(r->move_rate == 4);

        /* C3: ANIMATE TAKES SEQUENCE A and its own tick. */
        r = stage();
        r->anim_tick = 7;
        RUN(r, 2, 0x0032, 0x0005);
        assert(r->anim_rate == 5);
        assert(r->anim == ANIM_A);
        assert(r->anim_tick == 0);
        assert(r->mode == 2);
        assert(n_cue == 0);

        /* C4: AND FLAVOR $0A ANNOUNCES ITSELF, before the operands are
         * read. Only that flavor: 9 and $0B are silent. */
        r = stage();
        r->flavor = 0x0A;
        RUN(r, 2, 0x0032, 0x0005);
        assert(n_cue == 1 && cue[0] == 0x60);
        assert(r->anim_rate == 5);

        r = stage();
        r->flavor = 0x0B;
        RUN(r, 2, 0x0032, 0x0005);
        assert(n_cue == 0);
    }

    /* ---- D: opcodes 4 and 5, the first loop -------------------------- */
    {
        /* D1: THE TOP IS THE CURSOR AFTER THE COUNT, so the body starts
         * at the opcode following the open. Three passes of a two-word
         * body: the count is 3, so 5 jumps back twice and falls through
         * on the third. Each pass sets the delay, and the run ends when
         * the terminator is reached after the loop. */
        r = stage();
        RUN(r, 4, 0x0003, 0x000E, 0x0010, 0x0020, 5);
        assert(r->loop_at == SCRIPT_AT + 4u);
        assert(r->loop_n == 0);
        assert(r->vel_x.all == 0x10 << 8);
        assert(r->vel_y.all == 0x20 << 8);
        assert(r->script_pc == SCRIPT_AT + 14u);

        /* D2: AND THE BODY RAN THREE TIMES, not once and not four. The
         * velocity above cannot count, so this counts a cue instead. */
        r = stage();
        r->flavor = 0x0A;
        RUN(r, 4, 0x0003, 2, 0x0001, 0x0001, 5);
        /* Opcode 2 STOPS, so only the first pass runs: this is the
         * group that says the loop does not run a stopping body twice.
         */
        assert(n_cue == 1);
        assert(r->mode == 2);

        /* D3: A COUNT OF ZERO LOOPS FOREVER, which cannot be run here,
         * so this pins the one observable step of it: 5 with a zero
         * count jumps back WITHOUT decrementing. A port testing after
         * the decrement would leave $FF. */
        r = stage();
        r->loop_n = 0;
        r->loop_at = SCRIPT2_AT;
        wr_be16(&image[SCRIPT2_AT], 0x13);
        RUN(r, 5);
        assert(r->loop_n == 0);
        assert(r->script_pc == SCRIPT2_AT + 2u);

        /* D4: AND A COUNT OF ONE FALLS THROUGH, having been spent. */
        r = stage();
        r->loop_n = 1;
        r->loop_at = SCRIPT2_AT;
        RUN(r, 5);
        assert(r->loop_n == 0);
        assert(r->script_pc == SCRIPT_AT + 4u);
    }

    /* ---- E: opcodes 6 and 7, the second loop ------------------------- */
    {
        /* E1: THE SAME SHAPE ON THE OTHER PAIR, and it has to be the
         * other pair: a port that wrote +$24 here would pass D's groups
         * and fail this one. */
        r = stage();
        r->loop_n = 0x5A;
        r->loop_at = 0x5A5A;
        RUN(r, 6, 0x0002, 0x000E, 0x0010, 0x0020, 7);
        assert(r->loop2_at == SCRIPT_AT + 4u);
        assert(r->loop2_n == 0);
        assert(r->vel_x.all == 0x10 << 8);
        assert(r->loop_n == 0x5A);
        assert(r->loop_at == 0x5A5A);
        assert(r->script_pc == SCRIPT_AT + 14u);

        /* E2: AND AN EMPTY BODY SPINS ON THE CLOSE ITSELF. The top is
         * the cursor after the count, so a close placed right there runs
         * until the count is spent rather than once: two is two passes
         * through the same word. That is what makes the top's position
         * observable at all. */
        r = stage();
        RUN(r, 6, 0x0002, 7);
        assert(r->loop2_n == 0);
        assert(r->script_pc == SCRIPT_AT + 8u);
    }

    /* ---- F: opcodes 9, 10, 11 and $11, the control flow -------------- */
    {
        /* F1: A JUMP TAKES THE LONG WHERE IT STANDS. */
        r = stage();
        wr_be16(&image[SCRIPT2_AT], 0x13);
        RUN(r, 9, (uint16_t)(SCRIPT2_AT >> 16), (uint16_t)SCRIPT2_AT);
        assert(r->script_pc == SCRIPT2_AT + 2u);

        /* F2: A CALL PARKS THE CURSOR PAST THE TARGET, so the return
         * lands on the opcode after the call and not on its operand. */
        r = stage();
        RUN(r, 10, (uint16_t)(SCRIPT2_AT >> 16), (uint16_t)SCRIPT2_AT);
        assert(r->script_pc == SCRIPT2_AT + 2u);
        assert(r->script_ret == SCRIPT_AT + 6u);

        /* F3: AND A RETURN GOES BACK TO IT. */
        r = stage();
        r->script_ret = SCRIPT2_AT;
        RUN(r, 11);
        assert(r->script_pc == SCRIPT2_AT + 2u);

        /* F4: OPCODE $11 PARKS A RETRY, which is the cursor LESS TWO and
         * so the address of the opcode WORD ITSELF: resuming through a
         * return runs the region wait again rather than whatever
         * follows it. A port storing the cursor as it stands would be
         * two bytes along, on the region byte. */
        r = stage();
        RUN(r, 0x11, 0x0021);
        assert(r->script_ret == SCRIPT_AT);
        assert(r->mode == 4);
        assert(r->region == 0x21);
        assert(r->script_pc == SCRIPT_AT + 4u);
    }

    /* ---- G: opcodes $0C, $0D, $0E, $0F and $10 ----------------------- */
    {
        /* G1: LOADING A SEQUENCE POINTS `anim` AT IT TOO, and only one
         * of the two fields moves. */
        r = stage();
        RUN_I(r, W(0x0C), L(list1));
        assert(r->anim_a == list1);
        assert(r->anim == list1);
        assert(r->anim_b == ANIM_B);
        /* A POINTER FOR THE OPERAND AND TWO BYTES FOR THE TERMINATOR
         * that ended the run: an opcode that runs on is read past, so
         * its cursor is always two beyond the word this file put last.
         * The operand is four bytes on the board and a pointer's width
         * wherever this runs, which is the same fact src/scriptdata.h
         * states about the stream's offsets. */
        assert(r->script_pc
               == SCRIPT_AT + 2u + (uint32_t)sizeof(list1) + 2u);

        r = stage();
        RUN_I(r, W(0x0D), L(list1));
        assert(r->anim_b == list1);
        assert(r->anim == list1);
        assert(r->anim_a == ANIM_A);

        /* G2: THE VELOCITY IS A 256TH OF A PIXEL and both halves are
         * signed. A port shifting by 16 would be 256 times too fast. */
        r = stage();
        RUN(r, 0x0E, 0xFFFFu, 0x0002);
        assert(r->vel_x.all == 0xFFFFFF00u);
        assert(r->vel_y.all == 0x200u);

        /* G3: AND OPCODE $10 ADDS THEM, once, without pacing. */
        r = stage();
        r->pos_x.all = 0x1000;
        r->pos_y.all = 0x2000;
        r->vel_x.all = 0x100;
        r->vel_y.all = 0xFFFFFF00u;
        RUN(r, 0x10);
        assert(r->pos_x.all == 0x1100u);
        assert(r->pos_y.all == 0x1F00u);
        assert(r->script_pc == SCRIPT_AT + 4u);

        /* G4: OPCODE $0F IS THE KILL, $12F44's sub-op 1. It stops. */
        r = stage();
        RUN(r, 0x0F, 3);
        assert(n_op == 1);
        assert(op_sub == 1);
        assert(op_rec == REC_AT);
        assert(r->script_pc == SCRIPT_AT + 2u);
    }

    /* ---- H: opcode 0, the placement --------------------------------- */
    {
        /* H1: THREE WORDS ON THE GRID. A cell is $80000 of fixed point,
         * which is the shift by 19; the ground word shifts by 16, so a
         * port using one shift for all three would put the ground eight
         * times too high. */
        r = stage();
        RUN(r, 0, 0x0003, 0x0005, 0x0007, 0x0000, 0x0000);
        assert(r->pos_x.all == 0x180000u);
        assert(r->pos_y.all == 0x280000u);
        assert(r->ground.all == 0x70000u);
        /* THE EMPTY LIST IS OURS NOW, so the expected value is the
         * array's address and not $20C14: the port reads the C array,
         * and a literal here would pass only while nothing moved. */
        assert(r->anim_shown == sis_animempty);
        assert(r->anim == sis_animempty);

        /* H2: AND THE TWO BYTES ARE THE LOW HALVES of their words. */
        r = stage();
        RUN(r, 0, 0, 0, 0, 0xFF02u, 0xFF09u);
        assert(r->draw_as == 2);
        assert(r->flavor == 9);

        /* H3: A draw_as OF ANYTHING BUT 1 REGISTERS A MOTION OBJECT,
         * with (flavor, index) in that order. The index comes off the
         * record and not the script. */
        r = stage();
        r->index = 4;
        RUN(r, 0, 0, 0, 0, 0x0000, 0x0009);
        assert(n_add == 1);
        assert(add_type == 9);
        assert(add_index == 4);
        assert(n_13334 == 0);
        assert(r->script_pc == SCRIPT_AT + 14u);

        /* AND BOTH ARE SIGN-EXTENDED, which $129A6 and $129B0 do twice
         * each: a flavor of $FF reaches the list as -1 and not 255. */
        r = stage();
        r->index = 0xFF;
        RUN(r, 0, 0, 0, 0, 0x0000, 0x00FF);
        assert(add_type == -1);
        assert(add_index == -1);

        /* H4: A draw_as OF 1 TAKES THREE MORE OPERANDS and publishes
         * instead, which is six more bytes of script: a port reading the
         * same operands for both arms would walk off into the words
         * after it. */
        r = stage();
        RUN_I(r, W(0), W(0), W(0), W(0), W(0x0001), W(0x0000),
              W(0x1234), W(0x5678), L(list1));
        assert(r->draw_col == 0x1234);
        assert(r->draw_rowoff == 0x5678);
        assert(r->anim_a == list1);
        assert(r->anim == list1);
        assert(n_13334 == 1);
        assert(seen_13334 == REC_AT);
        assert(n_add == 0);
        /* EIGHT WORDS, THEN THE POINTER, THEN THE TERMINATOR. */
        assert(r->script_pc
               == SCRIPT_AT + 16u + (uint32_t)sizeof(list1) + 2u);

        /* H5: FLAVOR 6 ARRIVES WITH A CENSUS, and only flavor 6. */
        r = stage();
        r->loop2_n = 9;
        RUN(r, 0, 0, 0, 0, 0x0000, 0x0006);
        assert(r->unk_52 == 0);
        assert(r->unk_54 == 0x500);
        assert(sis_ram_75e[0] == 0);
        assert(sis_reccount[0] == 6);
        assert(r->loop2_n == 0);

        r = stage();
        r->loop2_n = 9;
        RUN(r, 0, 0, 0, 0, 0x0000, 0x0005);
        assert(sis_reccount[0] == 5);
        assert(sis_ram_75e[0] == 9);
        assert(r->loop2_n == 9);

        /* AND THE CENSUS IS ON THE REGISTERED ARM ONLY. A draw_as of 1
         * with flavor 6 reaches neither, which is what says the arms are
         * nested the way $12962's branch puts them. */
        r = stage();
        /* THE LAST TWO ZERO WORDS WERE THE FRAMES OPERAND, which a
         * draw_as of 1 reads: it is a pointer now, so the stream names
         * a list rather than spelling an address in words. */
        RUN_I(r, W(0), W(0), W(0), W(0), W(0x0001), W(0x0006),
              W(0), W(0), L(list1));
        assert(sis_reccount[0] == 5);
        assert(r->unk_54 == 0);

        /* H6: FLAVOR 3 ARMS THE THREE CURSORS, outside both arms, with
         * its own seed off screen in both halves. */
        r = stage();
        RUN(r, 0, 0, 0, 0, 0x0000, 0x0003);
        assert(r->screen.all == 0xFFFFFE00u);
        assert(sis_drive_cursors[0] == sis_driveanim1);
        assert(sis_drive_cursors[1] == sis_driveanim2);
        assert(sis_drive_cursors[2] == sis_driveanim3);
        assert(sis_drive_counts[0] == 2);
        assert(sis_drive_counts[2] == 3);
        assert(sis_drive_counts[4] == 3);
        /* THE ODD HALVES ARE NOT PART OF IT, which is what a port
         * writing three words rather than three bytes would break. */
        assert(sis_drive_counts[1] == 0);
        assert(sis_drive_counts[3] == 0);
        assert(sis_drive_counts[5] == 0);

        /* AND IT REACHES THAT BLOCK FROM THE draw_as 1 ARM TOO. */
        r = stage();
        RUN_I(r, W(0), W(0), W(0), W(0), W(0x0001), W(0x0003),
              W(0), W(0), L(list1));
        assert(sis_drive_cursors[0] == sis_driveanim1);
        assert(n_13334 == 1);
    }

    /* ---- J: opcode 8, the proximity branch --------------------------- */
    {
        /* J1: A NONZERO OPERAND SKIPS THE WALK ENTIRELY, and the skip is
         * TWO BYTES where the target is four: carried from $12B62, which
         * is `addq.l #0x2` against opcode $12's `#0x4`. A port that
         * tidied this to four would pass every other group here.
         *
         * THE TARGET'S LOW WORD IS A TERMINATOR IN EVERY MISSING CASE
         * HERE, which is the cheapest way to see the two-byte skip at
         * all: the cursor lands ON that word, so a port skipping four
         * would run whatever follows instead and these groups would be
         * reading a cursor that had walked on. */
        r = stage();
        sis_nslots = 1;
        slot(0)->status = 1;
        RUN(r, 8, 0x0001, 0x0000, 0x0013);
        assert(n_cue == 0);
        assert(r->script_pc == SCRIPT_AT + 8u);

        /* J2: A SLOT INSIDE THE BOX BRANCHES AND PLAYS $31. The box is
         * three cells on each axis, measured from the RECORD toward the
         * slot, so a slot one cell along in both is inside. */
        r = stage();
        sis_nslots = 1;
        slot(0)->status = 1;
        slot(0)->pos_x.all = 0x80000;
        slot(0)->pos_y.all = 0x80000;
        wr_be16(&image[SCRIPT2_AT], 0x13);
        RUN(r, 8, 0x0000, (uint16_t)(SCRIPT2_AT >> 16),
            (uint16_t)SCRIPT2_AT);
        assert(n_cue == 1 && cue[0] == 0x31);
        assert(r->script_pc == SCRIPT2_AT + 2u);

        /* J3: AND THE BOX IS ONE-SIDED. A slot BEHIND the record on
         * either axis is outside, which is what the two `blt`s at $12B1A
         * and $12B24 are for: a port taking the absolute difference
         * would catch this one. */
        {
            static const int32_t away[][2] = {
                { -0x80000, 0 },        /* one cell behind in x */
                { 0, -0x80000 },        /* and in y */
                { 0x180000, 0 },        /* three cells ahead in x */
                { 0, 0x180000 },        /* and in y */
            };
            unsigned k;

            for (k = 0; k != sizeof away / sizeof away[0]; k++) {
                r = stage();
                sis_nslots = 1;
                slot(0)->status = 1;
                slot(0)->pos_x.all = (uint32_t)away[k][0];
                slot(0)->pos_y.all = (uint32_t)away[k][1];
                RUN(r, 8, 0x0000, 0x0000, 0x0013);
                assert(n_cue == 0);
                assert(r->script_pc == SCRIPT_AT + 8u);
            }

            /* AND TWO CELLS AHEAD ON BOTH IS THE LAST ONE INSIDE, which
             * is the pair that pins the bound at 3 rather than 2 or 4.
             */
            r = stage();
            sis_nslots = 1;
            slot(0)->status = 1;
            slot(0)->pos_x.all = 0x100000;
            slot(0)->pos_y.all = 0x100000;
            RUN(r, 8, 0x0000, (uint16_t)(SCRIPT2_AT >> 16),
                (uint16_t)SCRIPT2_AT);
            assert(n_cue == 1);
            assert(r->script_pc == SCRIPT2_AT + 2u);
        }

        /* J4: A DEAD SLOT IS EXAMINED AGAIN, which is Atari's and the
         * reason this loop is written out rather than indexed. With slot
         * 0 dead and slot 1 right on top of the record, the walk spends
         * both its passes on slot 0 and never reaches slot 1: no cue and
         * no branch. A port walking by index would fire here. */
        r = stage();
        sis_nslots = 2;
        slot(0)->status = 0;
        slot(1)->status = 1;
        slot(1)->pos_x.all = 0;
        slot(1)->pos_y.all = 0;
        RUN(r, 8, 0x0000, 0x0000, 0x0013);
        assert(n_cue == 0);
        assert(r->script_pc == SCRIPT_AT + 8u);

        /* AND WITH SLOT 0 ALIVE THE SAME ARRANGEMENT FIRES TWICE, both
         * slots being on top of the record: the walk does not stop on
         * the first hit. */
        r = stage();
        sis_nslots = 2;
        slot(0)->status = 1;
        slot(1)->status = 1;
        RUN(r, 8, 0x0000, (uint16_t)(SCRIPT2_AT >> 16),
            (uint16_t)SCRIPT2_AT);
        assert(n_cue == 2);

        /* J5: AND A COUNT OF ZERO WALKS NOTHING, the test coming before
         * the body at $12AEE. */
        r = stage();
        sis_nslots = 0;
        slot(0)->status = 1;
        RUN(r, 8, 0x0000, 0x0000, 0x0013);
        assert(n_cue == 0);
    }

    /* ---- K: opcode $12, the region branch ---------------------------- */
    {
        /* K1: NO SLOT IN THE REGION BRANCHES, and the cue comes out of
         * the second half of $13966's own table: region $1E reads the
         * entry six longs past that routine's base. */
        r = stage();
        r->region = 0x1E;
        sis_nslots = 1;
        slot(0)->status = 1;
        slot(0)->region = 0x10;
        wr_be16(&image[SCRIPT2_AT], 0x13);
        RUN(r, 0x12, (uint16_t)(SCRIPT2_AT >> 16), (uint16_t)SCRIPT2_AT);
        assert(r->script_pc == SCRIPT2_AT + 2u);
        assert(n_cue == 1);
        assert(cue[0] == (int32_t)sis_regioncue[0x1E - SIS_CUE_ORIGIN]);

        /* AND THAT IS NOT THE ENTRY $13966 WOULD HAVE READ, which is
         * what the two tables are about: a port reaching for
         * sis_classcue here would play the other routine's cue. The two
         * hold the odd and even halves of one $47-$52 run, so every
         * index disagrees. */
        assert(sis_regioncue[0] != sis_classcue[0]);

        /* K2: A SLOT IN THE SAME REGION DOES NOT BRANCH, and the skip
         * here IS four bytes. */
        r = stage();
        r->region = 0x1E;
        sis_nslots = 1;
        slot(0)->status = 1;
        slot(0)->region = 0x1E;
        RUN(r, 0x12, 0x0000, 0x0000);
        assert(n_cue == 0);
        /* FOUR FOR THE TARGET AND TWO FOR THE TERMINATOR it then read,
         * where opcode 8's miss leaves the cursor two bytes earlier on
         * the same layout. The two groups together are the asymmetry. */
        assert(r->script_pc == SCRIPT_AT + 8u);

        /* K3: AND SO DOES ONE REGION AHEAD, from $1E up. A slot at $1F
         * stops a record at $1E; the same pair one region lower does
         * not, the look-ahead being gated on the SLOT's byte reaching
         * $1E. That pair is the group: either row alone agrees with a
         * port that dropped the gate.
         *
         * THE SCRIPT CURSOR IS THE DISCRIMINATOR HERE, NOT THE CUE. Only
         * the first of these three records carries a region inside
         * sis_regioncue, so for the other two "no cue was asked for" is
         * true whatever the gate decided and would pass a port with no
         * gate at all. The cursor says it instead: a blocked record
         * skips four bytes and reads the terminator two further on,
         * where a cleared one takes the operand as a target. */
        r = stage();
        r->region = 0x1E;
        sis_nslots = 1;
        slot(0)->status = 1;
        slot(0)->region = 0x1F;
        RUN(r, 0x12, 0x0000, 0x0000);
        assert(n_cue == 0);   /* $1E is in the table, so this one still
                               * distinguishes on the cue */
        assert(r->script_pc == SCRIPT_AT + 8u);

        r = stage();
        r->region = 0x1D;
        sis_nslots = 1;
        slot(0)->status = 1;
        slot(0)->region = 0x1E;
        RUN(r, 0x12, 0x0000, 0x0000);
        assert(r->script_pc == SCRIPT_AT + 8u);   /* $1E does reach the gate */

        r = stage();
        r->region = 0x1C;
        sis_nslots = 1;
        slot(0)->status = 1;
        slot(0)->region = 0x1D;
        wr_be16(&image[SCRIPT2_AT], 0x13);
        RUN(r, 0x12, (uint16_t)(SCRIPT2_AT >> 16), (uint16_t)SCRIPT2_AT);
        assert(r->script_pc == SCRIPT2_AT + 2u);   /* $1D does not */

        /* K4: AND ONE REGION BEHIND NEVER STOPS IT, the comparison
         * being `slot == rec + 1` and not a distance. */
        r = stage();
        r->region = 0x1F;
        sis_nslots = 1;
        slot(0)->status = 1;
        slot(0)->region = 0x1E;
        RUN(r, 0x12, 0x0000, 0x0000);
        assert(n_cue == 1);

        /* K5: A DEAD SLOT IS SKIPPED AND THE POINTER STILL MOVES, which
         * is where this walk differs from opcode 8's. Slot 0 dead and
         * slot 1 in the region: the record is held, so slot 1 WAS
         * examined. */
        r = stage();
        r->region = 0x1E;
        sis_nslots = 2;
        slot(0)->status = 0;
        slot(0)->region = 0x1E;
        slot(1)->status = 1;
        slot(1)->region = 0x1E;
        RUN(r, 0x12, 0x0000, 0x0000);
        assert(n_cue == 0);

        /* K6: THE REGIONS ARE SIGNED. A record at -1 with a slot at 0 is
         * one ahead, but 0 is below $1E so the gate rejects it; read
         * unsigned, $FF plus one is $100 and matches nothing either, so
         * the two readings agree here.
         *
         * AND THE CUE IS NOT ASKED FOR, the index being -1 - $1E. This
         * assert used to be that the call happened at all, against a
         * 256-long array that every index stayed inside; see F4 in
         * tests/test_region.c for what that array cost and what it
         * proved. */
        r = stage();
        r->region = 0xFF;
        sis_nslots = 1;
        slot(0)->status = 1;
        slot(0)->region = 0x00;
        RUN(r, 0x12, 0x0000, 0x0000);
        assert(n_cue == 0);
    }

    /* ---- L: the loop itself ------------------------------------------ */
    {
        /* L1: THE RUN KEEPS GOING UNTIL AN ARM STOPS IT, so a setup
         * sequence runs in one call. Nine opcodes before the mode, every
         * one of them observable. */
        r = stage();
        r->index = 2;
        RUN_I(r, W(0x0C), L(list2),
              W(0x0D), L(list3),
              W(0x0E), W(0x0010), W(0x0020),
              W(0x10),
              W(1), W(0x0032), W(0x0004));
        assert(r->anim_a == list2);
        assert(r->anim_b == list3);
        assert(r->vel_x.all == 0x1000u);
        assert(r->pos_x.all == 0x1000u);
        assert(r->mode == 1);
        assert(r->anim == list3);   /* the mode's choice, last */

        /* L2: AND NOTHING AFTER THE STOP RUNS. The kill below would
         * count if the loop went on. */
        r = stage();
        RUN(r, 3, 0x0001, 0x0F, 0x0000);
        assert(r->mode == 0);
        assert(n_op == 0);

        /* L3: AND THE STOPPING OPCODES ARE EXACTLY SIX. Each is staged
         * with a kill behind it; a seventh arm that stopped would make
         * one of the continuing opcodes fail this. */
        {
            /* OPCODE $0F IS LEFT OUT because the kill behind each of
             * these IS opcode $0F: a case for it could not tell a stop
             * from a second pass. G4 is where it stops, its cursor
             * sitting two past the start. */
            static const uint16_t stops[] = { 1, 2, 3, 0x11 };
            static const uint16_t runs[] = {
                4, 5, 6, 7, 0x0B, 0x0C, 0x0D, 0x0E, 0x10
            };
            unsigned k;
            unsigned j;

            for (k = 0; k != sizeof stops / sizeof stops[0]; k++) {
                uint16_t w[6];

                w[0] = stops[k];
                w[1] = 0;
                w[2] = 0;
                w[3] = 0;
                w[4] = 0;
                w[5] = 0;
                program(SCRIPT_AT, w, 6);
                r = stage();
                program(SCRIPT_AT, w, 6);
                /* The kill goes past every operand any stopping opcode
                 * reads, which is five words for opcode 0's long arm and
                 * three for the rest. */
                wr_be16(&image[SCRIPT_AT + 12u], 0x0F);
                sis_script_run(r);
                assert(n_op == 0);
            }

            /* AND EVERY OTHER OPCODE RUNS ON TO IT. OPCODES 9 AND $0A
             * ARE LEFT OUT because they take a long target where this
             * arrangement puts a kill, and F1 and F2 already show both
             * continuing: each ends with the cursor past the terminator
             * at the far end, which only a run that went on could
             * reach. Opcode 8's and $12's own branches are J1 and K2. */
            for (k = 0; k != sizeof runs / sizeof runs[0]; k++) {
                uint16_t w[1];

                w[0] = runs[k];
                r = stage();
                r->loop_at = SCRIPT_AT + 4u;
                r->loop2_at = SCRIPT_AT + 4u;
                r->script_ret = SCRIPT_AT + 4u;
                program(SCRIPT_AT, w, 1);
                /* A KILL AT EVERY WORD PAST THE WIDEST OPERAND. Three
                 * of them used to clear every operand here, because the
                 * widest was a long; $0C and $0D carry a POINTER now,
                 * which on a host is wider than that and would swallow
                 * a kill sitting two words in. The first $0F the cursor
                 * reaches after its own operand is the one that acts,
                 * so filling the run costs nothing. */
                for (j = 0; j != 6u; j++) {
                    wr_be16(&image[SCRIPT_AT + 2u + 2u * j], 0x0F);
                }
                sis_script_run(r);
                assert(n_op == 1);
            }
        }
    }

    printf("test_script: ok\n");
    return 0;
}
