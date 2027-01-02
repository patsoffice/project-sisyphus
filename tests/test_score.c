/* Host groups for $28608, the score add, and $285B0, the award.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "membus.h"
#include "memmap.h"
#include "players.h"
#include "recmap.h"
#include "bios.h"    /* for the three stubs' prototypes */
#include "romcall.h" /* for sis_rom_1b4's */
#include "romdata.h"
#include "score.h"
#include "textdesc.h"
#include "text.h"  /* sis_print_string, stubbed below */

#include "pace.h"   /* sis_frame_hold, stubbed below */
#include "setup.h"  /* sis_level_enter, with it */
#include "sndcue.h" /* sis_sound_request, with it */

/* WHY A HOST GROUP AT ALL, when the board oracle covers this routine's
 * one live path: because the shift is the body. Every call the game
 * makes carries an index of 0 or 1, so a board row cannot tell the
 * ROM's `asl.l` apart from any of the three C spellings that disagree
 * with it above 7. These groups stage the indices the game does not. */
/* THE BIOS SEAM, STUBBED, and that is what the printer being ours
 * changed here. There is no longer a ROM call under $28624 to count:
 * $28E3C is in score.c now, and what it does is ask $3874 to format,
 * $255A to position and $2572 to blit. The three stubs below record
 * each of those in order, so the six arguments the upload passes are
 * still visible one call at a time: the value, the flags and the width
 * through the formatter, the column and the row through the
 * positioner, the mode through the blit.
 *
 * THE REAL SERVICES ARE NOT WANTED HERE. bios_fmt_dec is tested where
 * it lives; running it in these groups would lay digits into a buffer
 * nothing reads, and stubbing it is also what lets group L see whether
 * the trim ran at all.
 *
 * Six arrays rather than one of structs, to match how the arguments
 * arrive. */
/* EIGHT WAS ENOUGH UNTIL $11FF8, which asks for ten lines and makes
 * twenty-one requests of the recorders below in one call. */
#define MAX_PRINTS 32
static int n_print;
static int n_desc;
static int n_blit;
static int32_t e3c_value[MAX_PRINTS];
static int32_t e3c_flags[MAX_PRINTS];
static int32_t e3c_col[MAX_PRINTS];
static int32_t e3c_row[MAX_PRINTS];
static int32_t e3c_width[MAX_PRINTS];
static int32_t e3c_mode[MAX_PRINTS];
static uint32_t e3c_buf[MAX_PRINTS];
static uint32_t desc_at[MAX_PRINTS];
static char desc_line[MAX_PRINTS][12];
static uint32_t blit_entry[MAX_PRINTS];
static uint32_t blit_desc[MAX_PRINTS];

/* The field the descriptor points at, and the image SIS_AT reads it
 * through. $28F28 walks real bytes, so the groups that reach it need
 * real storage rather than an address nothing backs. */
/* FAR ENOUGH UP TO COVER sis_defscores at $1EEA0, which $11FF8 reads
 * through SIS_AT like any other address: on a host that is an index
 * into this array, so the table has to be inside it. */
#define IMAGE_LEN 0x1F000
#define FIELD_AT 0x80
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* THE HIGH SCORE INSERT, STUBBED, and the one place the extra-turn
 * mutation is visible at all: the board differential cannot see it
 * because $428E tests the rank and writes nothing above 9, and the ab
 * row has no window to see it in. Recording the pairs here means the
 * COUNT of calls is an assertion, so a loop stopping at 11 fails. */
/* ITS OWN BOUND, AND NOT MAX_PRINTS: a rank of -1 takes eleven turns,
 * which is the case that found the 8 these arrays first borrowed. */
#define MAX_INSERTS 16
static int n_insert;
static int32_t ins_rank[MAX_INSERTS];
static uint32_t ins_rec[MAX_INSERTS];

void sis_rom_1b4(int32_t rank, uint32_t rec)
{
    assert(n_insert < MAX_INSERTS);
    ins_rank[n_insert] = rank;
    ins_rec[n_insert] = rec;
    n_insert++;
}

void bios_fmt_dec(uint32_t buf, int32_t value, uint8_t flags, uint8_t width)
{
    assert(n_print < MAX_PRINTS);
    e3c_value[n_print] = value;
    e3c_flags[n_print] = flags;
    e3c_width[n_print] = width;
    e3c_buf[n_print] = buf;
    n_print++;
}

void bios_desc(uint32_t desc, uint8_t x, uint8_t y)
{
    assert(n_desc < MAX_PRINTS);
    e3c_col[n_desc] = x;
    e3c_row[n_desc] = y;
    desc_at[n_desc] = desc;
    /* THE BUFFER AS IT STANDS AT THE PLACEMENT, which is the only
     * moment a line exists: the next pass writes over it, and a group
     * that read it afterwards would see the tenth line ten times. That
     * is not hypothetical - it let a zero-based rank through, because
     * rank ten's "10" is two literals and carries no `i`. */
    memcpy(desc_line[n_desc], &image[FIELD_AT], sizeof desc_line[0]);
    n_desc++;
}

void bios_stage_blit(struct bios_blit *stage, uint32_t entry, uint32_t desc,
                     uint16_t arg)
{
    assert(n_blit < MAX_PRINTS);
    e3c_mode[n_blit] = arg;
    blit_entry[n_blit] = entry;
    blit_desc[n_blit] = desc;
    n_blit++;
    ++stage->n;
}

/* $11FF8'S TWO REMAINING CALLS, both recorders. bios_hiscore answers a
 * record this file stages rather than unpacking one: the groups below
 * are about what sis_scores_show does with the entries, and the
 * unpacking has its own coverage in tests/test_bios.c.
 *
 * THE RECORD IS ONE BUFFER AND IT IS OVERWRITTEN, as the BIOS's is:
 * handing back a different address per index would let a port keep ten
 * pointers and read them all at the end, which on the board would read
 * the tenth entry ten times. */
#define HI_ENTRIES 10
static struct sis_hiscore_rec hi_table[HI_ENTRIES];
static int32_t hi_asked[MAX_PRINTS];
static int n_hi;
struct sis_hiscore_rec *bios_hiscore(uint8_t *const *ctl,
                                    struct sis_hiscore_rec *rec,
                                    int32_t index)
{
    assert(n_hi < MAX_PRINTS);
    hi_asked[n_hi] = index;
    n_hi++;
    /* THE PORT HANDS OVER THE CELL AND THE RECORD, not buffers of its
     * own. The two recorders this replaced were written and never
     * asserted, which made them a check that could not fail; these
     * fire on every call and catch a caller that passed anything
     * else. */
    assert(ctl == &sis_bios_hictl);
    assert(rec == &sis_bios_hirec);
    if ((uint32_t)index > 9u)
        return NULL;
    /* INTO THE CELL, as $4220 and $426C do: one buffer, overwritten by
     * every call, which is why the routine has to read each entry out
     * before asking for the next. */
    *rec = hi_table[index];
    return rec;
}

static int32_t p286_col;
static int32_t p286_row;
static int32_t p286_mode;
static const char *const *p286_table;
static int n_286;

void sis_print_string(const char *const *table, int32_t col, int32_t row,
                      int32_t mode)
{
    p286_table = table;
    p286_col = col;
    p286_row = row;
    p286_mode = mode;
    n_286++;
}

/* $118D2'S THREE OUTSIDE CALLS, STUBBED AND NOT ASSERTED ON. The bonus
 * panel landed in score.c beside the number printer it uses, and these
 * three are what it reaches outside this file. Its own checks are
 * tests/phosphor/diff_118d2.rhai, which plants the call on the board
 * and steps over every callee: twelve vectors, and twenty-eight of
 * thirty-two deliberate breakages fail them. There is no group for it
 * here because the arms that would be worth writing are the palette
 * passes, and this file's image stops at $1F000 where the palette is at
 * $B00000. Recording the calls without asserting on them is what these
 * three do: they close the link. */
static int n_bonus_calls;

void sis_frame_hold(int32_t frames) { (void)frames; n_bonus_calls++; }
void sis_level_enter(void) { n_bonus_calls++; }
int32_t sis_sound_request(int32_t cue)
{
    (void)cue;
    n_bonus_calls++;
    return 0;
}

static void reset(void)
{
    memset(sis_slots, 0, sizeof sis_slots);
    memset(image, 0, sizeof image);
    memset(&sis_score_blit, 0, sizeof sis_score_blit);
    memset(&sis_glyph_blit, 0, sizeof sis_glyph_blit);
    sis_host_image = image;
    sis_textdesc.text = FIELD_AT;
    sis_score_request[0] = 0;
    sis_nslots = 0;
    n_print = 0;
    n_desc = 0;
    n_blit = 0;
    n_hi = 0;
    n_286 = 0;
    p286_row = -1;
    memset(hi_asked, 0, sizeof hi_asked);
    memset(&sis_bios_hirec, 0, sizeof sis_bios_hirec);
}

/* Ten entries in BOTH tables, which is what "the table is still
 * Atari's" means to the routine.
 *
 * THE VALUES ARE THIS FIXTURE'S AND THE SHAPE IS THE ROM'S. A host has
 * no ROM behind SIS_AT, so sis_defscores is whatever is staged here,
 * and a group that compared the two tables' real contents would be
 * comparing what one memcpy wrote. What these groups are about is the
 * comparison itself - which bytes it reads, when it stops - and every
 * one of them perturbs ONE side afterwards. The real table's contents
 * are tests/phosphor/diff_11ff8.rhai's business, which reads them off
 * the ROM. */
/* ATARI'S TEN, SPELLED OUT. This is an answer key and not a copy of
 * the table: staging the live entries FROM sis_defscores made $11FF8
 * compare the carried array against itself, and corrupting an initial
 * in the generator then left this file passing. Group P asserts the
 * array against these, and stage_defaults builds the live table from
 * these, so one break cannot move both sides.
 *
 * Before the defaults were carried this staged synthetic entries at
 * SIS_DEFSCORES_ADDR and copied those into the BIOS table. The image
 * copy is read by nothing now. */
static const struct {
    uint32_t score;
    char initials[3];
} hi_want[HI_ENTRIES] = {
    { 14500u, { 'C', ' ', 'R' } }, { 14000u, { 'U', 'F', 'O' } },
    { 13500u, { 'G', 'J', 'L' } }, { 13000u, { 'S', 'K', 'P' } },
    { 12500u, { 'P', 'C', 'T' } }, { 12000u, { 'P', 'T', 'R' } },
    { 11500u, { 'J', 'D', 'H' } }, { 11000u, { 'D', 'A', 'T' } },
    { 10500u, { 'J', 'F', 'S' } }, { 10000u, { 'D', 'A', 'R' } },
};

static void stage_defaults(void)
{
    int i;

    for (i = 0; i < HI_ENTRIES; i++) {
        int k;

        hi_table[i].score = hi_want[i].score;
        for (k = 0; k < 3; k++) {
            hi_table[i].initials[k] = hi_want[i].initials[k];
        }
        hi_table[i].pad = 0;
    }
}

int main(void)
{
    struct sis_player_rec *p = &sis_slots[0];

    /* ---- A: the two indices the game uses --------------------------- */
    {
        reset();
        p->index = 0;
        p->score = 1000;
        sis_score_add(p, 250);

        /* A1: the amount lands on the slot's own long. */
        assert(p->score == 1250);

        /* A2: and bit 0 goes into the request byte. */
        assert(sis_score_request[0] == 0x01);
    }
    {
        reset();
        p->index = 1;
        sis_score_add(p, 6000);
        assert(p->score == 6000);
        assert(sis_score_request[0] == 0x02);
    }

    /* ---- B: the byte is ORed, not written -------------------------- */
    {
        /* Player 2 scoring after player 1 must leave player 1's request
         * standing: $2861C is `or.b`, and $28624 clears the byte itself
         * once it has uploaded. A port that assigned would drop the
         * other player's upload on every award. */
        reset();
        sis_score_request[0] = 0x01;
        p->index = 1;
        sis_score_add(p, 500);
        assert(sis_score_request[0] == 0x03);
    }

    /* ---- C: the amount is signed ----------------------------------- */
    {
        /* $2860C reads the pushed long whole and $28610 adds it, so a
         * negative award subtracts. Nothing in the game passes one
         * today; the ROM's instruction is the authority, and a port
         * that took an unsigned amount would differ only here. */
        reset();
        p->score = 1000;
        sis_score_add(p, -250);
        assert(p->score == 750);
    }

    /* ---- D: the wrap is the 68010's -------------------------------- */
    {
        /* $28610 is `add.l`, which wraps. A port that saturated or
         * promoted to a wider type would not. */
        reset();
        p->score = 0xFFFFFF00u;
        sis_score_add(p, 0x200);
        assert(p->score == 0x100u);
    }

    /* ---- E: the shift above 7, which no board row can reach --------- */
    {
        /* E1: bits 8 and up never reach the byte, because $2861C is
         * `or.b`. An index of 8 asks for nothing at all. */
        reset();
        p->index = 8;
        sis_score_add(p, 250);
        assert(p->score == 250);
        assert(sis_score_request[0] == 0);

        /* E2: and an index of 7 is the last one that does ask. The pair
         * is the boundary: a port that masked the index to three bits
         * would pass E1 by accident and fail here with $01. */
        reset();
        p->index = 7;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0x80);
    }
    {
        /* E3: A COUNT OF 32 ANSWERS ZERO on the 68010, where C's `<<`
         * is undefined. This is the group that fails if the shift is
         * written as a bare `1u << rec->index`: UBSan reports the
         * shift, and without the sanitizer the answer is whatever the
         * host's shifter does, which on x86 is `1 << 0`.
         *
         * $20 and $21 together pin that it is the WHOLE range 32 to 63
         * and not one value. */
        reset();
        p->index = 0x20;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0);

        reset();
        p->index = 0x21;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0);
    }
    {
        /* E4: AND THE COUNT IS TAKEN MODULO 64, so $40 is a shift of 0
         * and asks for bit 0 after all. This is the one case where the
         * ROM's answer is not zero and not the index's own bit, and it
         * is why the port masks with $3F before comparing with 32
         * rather than comparing the index itself. */
        reset();
        p->index = 0x40;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0x01);

        /* E5: $41 is bit 1 by the same rule. */
        reset();
        p->index = 0x41;
        sis_score_add(p, 250);
        assert(sis_score_request[0] == 0x02);
    }

    /* ---- F: the second slot ---------------------------------------- */
    {
        /* The record is the argument, so crediting slot 1 must leave
         * slot 0's score alone: a port that indexed sis_slots from the
         * record's own index would pass every group above. */
        reset();
        sis_slots[0].score = 1000;
        sis_slots[1].index = 1;
        sis_score_add(&sis_slots[1], 250);
        assert(sis_slots[0].score == 1000);
        assert(sis_slots[1].score == 250);
    }

    /* ---- G: $285B0, the award ------------------------------------- */
    {
        /* G1: the amount comes from the table and reaches the score
         * through $28608, and the animation reaches +$D4. Award 3 is
         * the one $15BD0 asks for. */
        reset();
        p->index = 0;
        sis_award(p, 3);
        assert(p->score == (uint32_t)sis_awarddelta[3]);
        assert(sis_score_request[0] == 0x01);
        assert(p->anim_alt == sis_awardanim[3]);

        /* G2: and the four bytes that start the animation over. A port
         * that cleared +$69 with the other two would leave $00 here. */
        assert(p->pulse_slow == 0);
        assert(p->col_bias == 0);
        assert(p->unk_69 == 0xFF);
        assert(p->flag_d8 == 1);
    }
    {
        /* G3: A DIFFERENT AWARD READS A DIFFERENT PAIR, which is what
         * rules out a port that hardcoded either table's first entry.
         * 13 is the last that pays and 0 the first; the two amounts
         * differ by a factor of 24, so a port that read the wrong
         * table would have to be wrong by exactly that. */
        reset();
        sis_award(p, 13);
        assert(p->score == 6000);
        assert(p->anim_alt == sis_awardanim[13]);

        reset();
        sis_award(p, 0);
        assert(p->score == 250);
        assert(p->anim_alt == sis_awardanim[0]);
    }
    {
        /* G4: AN AWARD THAT PAYS NOTHING STILL ASKS FOR THE UPLOAD.
         * Awards 14 to 16 hold zero in the amount table, and $285B0
         * has no test for it: $28608 runs anyway and sets the request
         * bit. A port that skipped the call to save it would leave the
         * byte clear here and the animation unarmed. */
        reset();
        sis_award(p, 14);
        assert(p->score == 0);
        assert(sis_score_request[0] == 0x01);
        assert(p->anim_alt == sis_awardanim[14]);
        assert(p->flag_d8 == 1);
    }
    {
        /* G5: THE AWARD NUMBER IS A BYTE. $103 and 3 are the same
         * award, for the same reason $18CD2's count is: $285B8 reads
         * the pushed long's low byte. A port that took the long would
         * index 259 entries into a table of 17. */
        reset();
        sis_award(p, 0x103);
        assert(p->score == (uint32_t)sis_awarddelta[3]);
        assert(p->anim_alt == sis_awardanim[3]);
    }
    {
        /* G6: and the award lands on the slot it was handed. */
        reset();
        sis_slots[1].index = 1;
        sis_award(&sis_slots[1], 3);
        assert(sis_slots[0].score == 0);
        assert(sis_slots[1].score == 1000);
        assert(sis_score_request[0] == 0x02);
    }

    /* ---- H: $28624, the upload ------------------------------------ */
    {
        /* H1: ONE SLOT REQUESTED, one call, with that slot's score and
         * that slot's column. The four literals ride along: a port
         * that transposed the flags and the column would put 2 where
         * the table's 3 belongs. */
        reset();
        n_print = 0;
        sis_nslots = 1;
        sis_slots[0].score = 1234;
        sis_score_request[0] = 0x01;
        sis_score_upload();
        assert(n_print == 1);
        assert(e3c_value[0] == 1234);
        assert(e3c_flags[0] == 2);
        assert(e3c_col[0] == sis_scorecol[0]);
        assert(e3c_row[0] == 2);
        assert(e3c_width[0] == 7);
        assert(e3c_mode[0] == 0x2000);

        /* H2: and the request byte is cleared whole. */
        assert(sis_score_request[0] == 0);
    }
    {
        /* H3: TWO SLOTS, TWO CALLS, IN SLOT ORDER, and the second gets
         * the other column and the other mode. $2864A branches on the
         * counter being zero, so slot 1 and any later slot share
         * $2400; the pair is what pins which way round that is. */
        reset();
        n_print = 0;
        sis_nslots = 2;
        sis_slots[0].score = 1234;
        sis_slots[1].score = 9999;
        sis_score_request[0] = 0x03;
        sis_score_upload();
        assert(n_print == 2);
        assert(e3c_value[0] == 1234);
        assert(e3c_mode[0] == 0x2000);
        assert(e3c_col[0] == 0x03);
        assert(e3c_value[1] == 9999);
        assert(e3c_mode[1] == 0x2400);
        assert(e3c_col[1] == 0x20);

        /* And a bit that is clear is skipped, not reordered. */
        reset();
        n_print = 0;
        sis_nslots = 2;
        sis_slots[1].score = 9999;
        sis_score_request[0] = 0x02;
        sis_score_upload();
        assert(n_print == 1);
        assert(e3c_value[0] == 9999);
        assert(e3c_col[0] == 0x20);
    }
    {
        /* H4: A BYTE WITH NO LOW BIT SET ASKS FOR NOTHING, and $7F
         * beside it is what keeps the first half from passing for the
         * wrong reason: a port that tested the byte for nonzero rather
         * than masking per slot would upload on $80 here and fail.
         *
         * WHAT THIS PAIR DOES NOT PIN is the ROM's sign extension of
         * that byte. It only shows at a slot index of 8 or more, which
         * no state a group may stage can reach: the slot array has two
         * entries, and the ROM's walk past it is off the end of ours.
         * This comment is the second draft; the first claimed the $80
         * case caught the sign, and reading the byte unsigned passed
         * it, so the port now reads it unsigned and says so. */
        reset();
        n_print = 0;
        sis_nslots = 2;
        sis_score_request[0] = 0x80;
        sis_score_upload();
        assert(n_print == 0);
        assert(sis_score_request[0] == 0);

        reset();
        n_print = 0;
        sis_nslots = 2;
        sis_score_request[0] = 0x7F;
        sis_score_upload();
        assert(n_print == 2);
    }
    {
        /* H5: A COUNT OF ZERO RUNS NO ITERATIONS AND STILL CLEARS.
         * $286A4 is after the loop and outside the test, so a port
         * that cleared the byte inside the `if` would leave $01 here
         * and ask for the same upload for ever. */
        reset();
        n_print = 0;
        sis_nslots = 0;
        sis_score_request[0] = 0x01;
        sis_score_upload();
        assert(n_print == 0);
        assert(sis_score_request[0] == 0);
    }

    /* ---- I: $28F28, ending the field at its first space ------------- */
    {
        /* I1: THE TWO COUNTER TESTS ARE NOT ONE TEST. $28F36 asks about
         * the byte before $28F42 asks about the counter, so the walk can
         * stop on a space that sits exactly at the limit, and $28F4C
         * then declines to write it. These two rows differ only in where
         * the space is and they want opposite answers: a port with a
         * single test keeps "a b" wrong or "ab " wrong, whichever way it
         * ordered the pair. */
        reset();
        memcpy(&image[FIELD_AT], "ab ", 4);
        sis_num_trim(FIELD_AT, 2);
        assert(memcmp(&image[FIELD_AT], "ab ", 4) == 0);

        reset();
        memcpy(&image[FIELD_AT], "a b", 4);
        sis_num_trim(FIELD_AT, 2);
        assert(memcmp(&image[FIELD_AT], "a\0b", 4) == 0);

        /* I2: A SPACE AT THE FRONT ENDS AN EMPTY FIELD, which is the
         * walk running zero times. Nothing else in the field moves. */
        reset();
        memcpy(&image[FIELD_AT], " 12", 4);
        sis_num_trim(FIELD_AT, 7);
        assert(memcmp(&image[FIELD_AT], "\00012", 4) == 0);

        /* I3: AND A FIELD WITH NO SPACE IN RANGE IS LEFT WHOLE. The
         * walk ends on the counter and the tail's own test declines. */
        reset();
        memcpy(&image[FIELD_AT], "1234567 ", 9);
        sis_num_trim(FIELD_AT, 7);
        assert(memcmp(&image[FIELD_AT], "1234567 ", 9) == 0);

        /* I4: A LIMIT OF ZERO WRITES NOTHING AT ALL, even over a space
         * sitting at the first byte: $28F4C's `bge` fires on 0 >= 0. A
         * port whose tail tested `>` would clear it. */
        reset();
        memcpy(&image[FIELD_AT], " ab", 4);
        sis_num_trim(FIELD_AT, 0);
        assert(memcmp(&image[FIELD_AT], " ab", 4) == 0);

        /* I5: A NEGATIVE LIMIT IS THE SAME ANSWER, not a long walk.
         * $28F42 compares signed, so the first comparison already
         * fails; an unsigned port would read -1 as four billion, walk
         * the whole image and clear a space the ROM leaves alone. */
        reset();
        memcpy(&image[FIELD_AT], " ab", 4);
        sis_num_trim(FIELD_AT, -1);
        assert(memcmp(&image[FIELD_AT], " ab", 4) == 0);
    }

    /* ---- J: $28F62, placing the descriptor ------------------------- */
    {
        /* J1: TWO BIOS CALLS IN ORDER, both naming the text descriptor,
         * and the position is the column then the row. A port that
         * passed them the other way round would put the score's column
         * in the row byte. */
        reset();
        sis_num_place(0x20, 2, 0x2400);
        assert(n_desc == 1 && n_blit == 1);
        assert(desc_at[0] == SIS_TEXTDESC_ADDR);
        assert(blit_desc[0] == SIS_TEXTDESC_ADDR);
        assert(e3c_col[0] == 0x20);
        assert(e3c_row[0] == 2);
        assert(e3c_mode[0] == 0x2400);

        /* J2: THE BLITTER ASKED FOR IS $2572, AS AN ENTRY AND NOT AS A
         * THUNK. bios_thunk_for maps the entry to the $142 the cartridge
         * calls; handing it $142 instead matches nothing, stages the
         * record anyway and draws nothing on the board, which is the
         * failure src/bios.c describes at length. */
        assert(blit_entry[0] == BIOS_BLIT_WORDS);

        /* J3: ALL THREE ARGUMENTS NARROW. The ROM reads each as a word
         * and the position pair then reaches the descriptor as bytes,
         * so a column of $0100 is a column of 0 and a mode's high word
         * never reaches the blit. */
        reset();
        sis_num_place(0x0100, 0x7FF02, 0x12340000 | 0x2400);
        assert(e3c_col[0] == 0);
        assert(e3c_row[0] == 2);
        assert(e3c_mode[0] == 0x2400);
    }

    /* ---- J2: $28FA0, the same placing through the glyph blitter ---- */
    {
        /* THIS GROUP IS WHY $28FA0 HAS A HOST VECTOR AT ALL, and it is
         * the one assertion the board differential cannot make.
         * diff_28f62.rhai plants both tails and compares the DESCRIPTOR,
         * which the two stage identically; it points the string at a
         * NUL so the blit walks nothing, so the choice of blitter leaves
         * no mark in video RAM for it to see. A port of this routine
         * that asked for the WORD blitter would pass that script on
         * every vector. The staged entry is where the difference is
         * visible, which is what the record in score.c is for.
         *
         * L1: the same two calls, the same descriptor, the same
         * column-then-row order as $28F62's group above. */
        reset();
        sis_glyph_place(0x20, 2, 0x3400);
        assert(n_desc == 1 && n_blit == 1);
        assert(desc_at[0] == SIS_TEXTDESC_ADDR);
        assert(blit_desc[0] == SIS_TEXTDESC_ADDR);
        assert(e3c_col[0] == 0x20);
        assert(e3c_row[0] == 2);
        assert(e3c_mode[0] == 0x3400);

        /* L2: AND THE BLITTER IS $3520, NOT $2572. The whole difference
         * between this routine and $28F62 is one jump-table slot, $200
         * against $142, so this line is the port. */
        assert(blit_entry[0] == BIOS_BLIT_GLYPH);

        /* L3: the request landed on the GLYPH record and left the word
         * one alone, which is the part of "two records, not one" that a
         * test can actually see. The stub above records the entry, the
         * descriptor and the mode into its own arrays and bumps only
         * `n` on the record it is handed, so `n` is the whole of what
         * the record itself witnesses here: an assertion on its
         * .entry field would be checking the stub and failed when it
         * was first written that way. */
        assert(sis_glyph_blit.n == 1);
        assert(sis_score_blit.n == 0);

        /* L4: all three arguments narrow, as they do for the twin. */
        reset();
        sis_glyph_place(0x0100, 0x7FF02, 0x12340000 | 0x3400);
        assert(e3c_col[0] == 0);
        assert(e3c_row[0] == 2);
        assert(e3c_mode[0] == 0x3400);
    }

    /* ---- K: $28E3C, the printer's own composition ------------------- */
    {
        /* K1: THE BUFFER IS THE DESCRIPTOR'S POINTER, not the
         * descriptor. $28E5E pushes the long AT $40041E, so what the
         * formatter writes into is the field elsewhere; a port handing
         * it $40041C would format over the descriptor itself. */
        reset();
        sis_textdesc.text = FIELD_AT + 0x10u;
        sis_num_print(1234, 0, 3, 2, 7, 0x2000);
        assert(n_print == 1);
        assert(e3c_buf[0] == FIELD_AT + 0x10u);
        assert(e3c_value[0] == 1234);
        assert(e3c_width[0] == 7);

        /* K2: AND THE PLACE RUNS AFTER THE FORMAT, with the arguments
         * the printer was given rather than the ones it passed on. */
        assert(n_desc == 1 && n_blit == 1);
        assert(e3c_col[0] == 3);
        assert(e3c_row[0] == 2);
        assert(e3c_mode[0] == 0x2000);

        /* K3: THE TRIM IS GATED ON FLAGS == 2, which is the one setting
         * that pads on the right. The space planted here survives every
         * other flag value and is overwritten by that one. NAME THE EDIT
         * THAT MAKES THIS FAIL: drop the `if` and row 0 loses its space;
         * invert it and row 2 keeps one. */
        {
            static const struct {
                int32_t flags;
                int trims;
            } gate[] = {
                { 0, 0 }, { 1, 0 }, { 2, 1 }, { 3, 0 }, { -1, 0 },
            };
            unsigned k;

            for (k = 0; k != sizeof gate / sizeof gate[0]; k++) {
                reset();
                memcpy(&image[FIELD_AT], "12 45", 6);
                sis_num_print(1234, gate[k].flags, 3, 2, 7, 0x2000);
                assert(image[FIELD_AT + 2] == (gate[k].trims ? 0 : ' '));
                /* AND THE REST OF THE WORK HAPPENS EITHER WAY: the gate
                 * is on the trim alone, not on the print. */
                assert(n_print == 1 && n_desc == 1 && n_blit == 1);
            }
        }

        /* K4: THE GATE IS A WORD TEST. $28E6C is a `cmp.w`, so a flag
         * long whose low word is 2 trims and one whose low word is not
         * does nothing, however the high half reads. A port comparing
         * the whole long agrees with every call the game makes and
         * differs here. */
        reset();
        memcpy(&image[FIELD_AT], "12 45", 6);
        sis_num_print(1234, 0x00010002, 3, 2, 7, 0x2000);
        assert(image[FIELD_AT + 2] == 0);

        reset();
        memcpy(&image[FIELD_AT], "12 45", 6);
        sis_num_print(1234, 0x00020000, 3, 2, 7, 0x2000);
        assert(image[FIELD_AT + 2] == ' ');

        /* K5: THE TRIM'S LIMIT IS THE WIDTH, SIGN-EXTENDED FROM ITS
         * WORD. $28E76 re-reads the same argument the formatter took and
         * pushes it as a long, so a width of 2 leaves a space at column
         * 2 alone where a width of 7 ends the field there. The second
         * row is what a port passing the byte the formatter takes would
         * get wrong: $FFFF as a byte is 255 and would trim. */
        reset();
        memcpy(&image[FIELD_AT], "12 45", 6);
        sis_num_print(1234, 2, 3, 2, 2, 0x2000);
        assert(image[FIELD_AT + 2] == ' ');

        reset();
        memcpy(&image[FIELD_AT], "12 45", 6);
        sis_num_print(1234, 2, 3, 2, 0xFFFF, 0x2000);
        assert(image[FIELD_AT + 2] == ' ');

        /* K6: THE VALUE IS THE ONE ARGUMENT READ WHOLE. $28E40 is a
         * `move.l`, so a score above a word reaches the formatter
         * entire; every other argument arrives through a `move.w`. */
        reset();
        sis_num_print(0x00123456, 0, 3, 2, 7, 0x2000);
        assert(e3c_value[0] == 0x00123456);
    }

    /* ---- M: $28EB2, the same composition onto the glyph blitter ----- */
    {
        /* WHY THIS GROUP EXISTS AND WHY IT IS NOT GROUP K AGAIN. $28EB2
         * is byte-identical to $28E3C but for the placer it ends at, so
         * the one thing worth asserting separately is the thing that
         * differs: which blitter the composition reaches. The board
         * differential plants both entries and compares the field and
         * the descriptor, which the two tails leave identical, so a
         * port of this routine that called sis_num_place would pass
         * every vector in diff_28e3c.rhai.
         *
         * M1: the same three steps, and the request on the GLYPH record
         * with the word one untouched. */
        reset();
        sis_textdesc.text = FIELD_AT + 0x10u;
        sis_glyph_print(1234, 0, 3, 2, 7, 0x3400);
        assert(n_print == 1 && n_desc == 1 && n_blit == 1);
        assert(e3c_buf[0] == FIELD_AT + 0x10u);
        assert(e3c_value[0] == 1234);
        assert(e3c_width[0] == 7);
        assert(e3c_col[0] == 3);
        assert(e3c_row[0] == 2);
        assert(e3c_mode[0] == 0x3400);
        assert(blit_entry[0] == BIOS_BLIT_GLYPH);
        assert(sis_glyph_blit.n == 1);
        assert(sis_score_blit.n == 0);

        /* M2: THE GATE AND ITS WORD TEST, ASKED OF THIS PORT. The twin's
         * K3 and K4 establish what the ROM does; they say nothing about
         * whether THIS function's `if` reads the same half of the same
         * argument, which is a separate line of C that a separate
         * mistake can break. $00020000 is the row that tells a word
         * test from a long one. */
        {
            static const struct {
                int32_t flags;
                int trims;
            } gate[] = {
                { 0, 0 }, { 1, 0 }, { 2, 1 }, { 3, 0 },
                { 0x00010002, 1 }, { 0x00020000, 0 },
            };
            unsigned k;

            for (k = 0; k != sizeof gate / sizeof gate[0]; k++) {
                reset();
                memcpy(&image[FIELD_AT], "12 45", 6);
                sis_glyph_print(1234, gate[k].flags, 3, 2, 7, 0x3400);
                assert(image[FIELD_AT + 2] == (gate[k].trims ? 0 : ' '));
                assert(n_print == 1 && n_desc == 1 && n_blit == 1);
                assert(blit_entry[0] == BIOS_BLIT_GLYPH);
            }
        }

        /* M3: the trim's limit is the width as a sign-extended WORD, so
         * $FFFF does not trim where 7 does. A port passing the byte the
         * formatter takes reads 255 and trims. */
        reset();
        memcpy(&image[FIELD_AT], "12 45", 6);
        sis_glyph_print(1234, 2, 3, 2, 0xFFFF, 0x3400);
        assert(image[FIELD_AT + 2] == ' ');

        /* M4: and the value is the one argument read whole. */
        reset();
        sis_glyph_print(0x00123456, 0, 3, 2, 7, 0x3400);
        assert(e3c_value[0] == 0x00123456);
    }

    /* ---- N: $11AD8, the rank and record each insert is handed ------ */
    {
        /* N1: FROM RANK 0 THE WHOLE TABLE GOES BACK, ten calls, each
         * rank paired with its own record eight bytes on. The count is
         * half the assertion: nothing else in the tree can fail on an
         * eleventh call, $1B4 writing nothing for a rank above 9. */
        int k;

        n_insert = 0;
        sis_scores_default(0);
        assert(n_insert == 10);
        for (k = 0; k < 10; k++) {
            assert(ins_rank[k] == k);
            assert(ins_rec[k]
                   == (uint32_t)(uintptr_t)sis_defscores
                          + (uint32_t)k * 8u);
        }

        /* N2: from rank 4, the argument the second call site passes,
         * six calls starting at the fifth record. A port that started
         * the pointer at the table's base and the rank at 4 keeps the
         * count and fails here. */
        n_insert = 0;
        sis_scores_default(4);
        assert(n_insert == 6);
        assert(ins_rank[0] == 4);
        assert(ins_rec[0] == (uint32_t)(uintptr_t)sis_defscores + 32u);
        assert(ins_rank[5] == 9);
        assert(ins_rec[5] == (uint32_t)(uintptr_t)sis_defscores + 72u);

        /* N3: rank 9 is one call and rank 10 is none, $11AF2 branching
         * to the test before the body. */
        n_insert = 0;
        sis_scores_default(9);
        assert(n_insert == 1);
        assert(ins_rank[0] == 9);

        n_insert = 0;
        sis_scores_default(10);
        assert(n_insert == 0);

        /* N4: THE RANK IS A SIGNED BYTE. $11ADC reads the argument's
         * low byte and $11AE2 sign-extends it, so 0x104 is rank 4 and
         * -1 starts one record BELOW the table and takes eleven turns.
         * A port keeping the argument as a long gets neither. */
        n_insert = 0;
        sis_scores_default(0x104);
        assert(n_insert == 6);
        assert(ins_rank[0] == 4);

        n_insert = 0;
        sis_scores_default(-1);
        assert(n_insert == 11);
        assert(ins_rank[0] == -1);
        assert(ins_rec[0] == (uint32_t)(uintptr_t)sis_defscores - 8u);
    }

    /* ---- P: THE CARRIED DEFAULTS ARE ATARI'S ---------------------
     *
     * Group O below only shows that $11FF8 walks a MATCHING table to
     * the end, and it stages that table from hi_want. What says the
     * array the routine compares against holds the right bytes is this
     * group, which is the only place the transcription is checked on
     * the host at all. */
    {
        int8_t i;

        for (i = 0; i != HI_ENTRIES; i = (int8_t)(i + 1)) {
            int8_t k;

            assert(sis_defscores[i].score == hi_want[i].score);
            for (k = 0; k != 3; k = (int8_t)(k + 1)) {
                assert(sis_defscores[i].initials[k]
                       == hi_want[i].initials[k]);
            }
            assert(sis_defscores[i].pad == 0u);
        }
    }

    /* ---- O: $11FF8's comparison against the defaults -------------- */
    {
        /* O1: A MATCH AT ENTRY 0 ENDS THE WALK. The flag is set before
         * the loop and only ever cleared, so $12052 leaves on the first
         * entry: one read for the comparison and ten for the table. */
        reset();
        stage_defaults();
        sis_scores_show(-1);
        assert(n_hi == 11);
        assert(hi_asked[0] == 0);
        assert(n_286 == 0);             /* the ROM descriptor instead */
        /* THE HEADING AND TWO BLITS A LINE: sis_num_place asks for one
         * and sis_num_print asks for its own after formatting. */
        assert(n_blit == 21);
        assert(n_desc == 20);
        assert(n_print == 10);
        assert(blit_desc[0] == SIS_OFF(sis_troublemakers));
        assert(e3c_mode[0] == 0x1400);

        /* O2: AND A DIFFERENCE PAST ENTRY 0 IS NEVER SEEN. Somebody's
         * real score at rank 10 still gets Atari's heading. */
        reset();
        stage_defaults();
        hi_table[9].score = 0x123456;
        sis_scores_show(-1);
        assert(n_hi == 11);
        assert(n_286 == 0);
        assert(blit_desc[0] == SIS_OFF(sis_troublemakers));

        /* O3: ENTRY 0'S SCORE BY ONE IS A DIFFERENCE, and then all ten
         * entries are compared before the answer is settled. */
        reset();
        stage_defaults();
        hi_table[0].score++;
        sis_scores_show(-1);
        assert(n_hi == 20);
        assert(n_286 == 1);
        assert(p286_table == &sis_hiroller);
        assert(p286_col == 0x0F);
        assert(p286_row == 9);
        assert(p286_mode == 0x1400);

        /* O4: SO IS ONE INITIAL, which is the comparison's other half. */
        reset();
        stage_defaults();
        hi_table[0].initials[2] = 'Q';
        sis_scores_show(-1);
        assert(n_286 == 1);

        /* O5: OPERATOR MODE TAKES THE PRINTED HEADING whatever the
         * table holds, at a row of its own. */
        reset();
        stage_defaults();
        sis_master = 2;
        sis_scores_show(-1);
        assert(n_286 == 1);
        assert(p286_row == 3);
        sis_master = 1;
    }

    /* ---- P: the lines, the ranks and the shift --------------------- */
    {
        int i;

        reset();
        for (i = 0; i < HI_ENTRIES; i++) {
            hi_table[i].score = (uint32_t)(i + 1) * 100u;
            hi_table[i].initials[0] = (char)('A' + i);
            hi_table[i].initials[1] = 'A';
            hi_table[i].initials[2] = 'A';
            hi_table[i].pad = 0;
        }
        sis_scores_show(-1);

        /* P1: TEN LINES, each asking for its own index. */
        assert(n_hi == 20);
        for (i = 0; i < 10; i++)
            assert(hi_asked[10 + i] == i);

        /* P2: THE ROWS WALK DOWN FROM $B, with the text at column $D
         * and the score at $14. bios_desc is reached twice a line and
         * not at all by the heading, which hands a whole descriptor
         * over, so the pairs start at zero. */
        assert(n_desc == 20);
        for (i = 0; i < 10; i++) {
            const size_t place = (size_t)i * 2u;

            assert(e3c_col[place] == 0x0D);
            assert(e3c_row[place] == (uint8_t)(0x0B + i));
            assert(e3c_col[place + 1u] == 0x14);
            assert(e3c_row[place + 1u] == (uint8_t)(0x0B + i));
        }

        /* P3: AND THE SCORE OF EACH LINE IS THE ENTRY'S OWN. */
        for (i = 0; i < 10; i++) {
            assert(e3c_value[i] == (int32_t)(i + 1) * 100);
            assert(e3c_width[i] == 7);
            assert(e3c_flags[i] == 0);
        }
    }
    {
        /* P4: THE RANK TEXT. Nine lines carry a leading space and the
         * tenth spends it on the second digit. */
        int i;

        reset();
        for (i = 0; i < HI_ENTRIES; i++) {
            hi_table[i].score = 0;
            hi_table[i].initials[0] = 'X';
            hi_table[i].initials[1] = 'Y';
            hi_table[i].initials[2] = 'Z';
            hi_table[i].pad = 0;
        }
        memset(&image[FIELD_AT], 0x7F, 16);
        sis_scores_show(-1);
        /* EVERY LINE, snapshotted at its placement. Nine carry a
         * leading space and a single digit; the tenth spends the space
         * on a second digit. Each ends in a terminator of its own,
         * which the BIOS does not write. */
        assert(memcmp(desc_line[0], " #1 XYZ", 8) == 0);
        assert(memcmp(desc_line[2], " #2 XYZ", 8) == 0);
        assert(memcmp(desc_line[4], " #3 XYZ", 8) == 0);
        assert(memcmp(desc_line[16], " #9 XYZ", 8) == 0);
        assert(memcmp(desc_line[18], "#10 XYZ", 8) == 0);
        /* And the buffer still holds the last of them. */
        assert(memcmp(&image[FIELD_AT], "#10 XYZ", 8) == 0);
    }

    /* ---- Q: the shift past the insert ------------------------------ */
    {
        int i;

        reset();
        for (i = 0; i < HI_ENTRIES; i++) {
            hi_table[i].score = (uint32_t)(i + 1) * 100u;
            hi_table[i].initials[0] = (char)('A' + i);
            hi_table[i].initials[1] = 'A';
            hi_table[i].initials[2] = 'A';
            hi_table[i].pad = 0;
        }

        /* Q1: A SLOT OF 3 REPEATS ENTRY 3 and drops entry 9: ranks
         * below the insert come from one index earlier, because the new
         * score is not in the stored table yet. */
        sis_scores_show(3);
        assert(hi_asked[10 + 3] == 3);
        assert(hi_asked[10 + 4] == 3);
        assert(hi_asked[10 + 9] == 8);

        /* Q2: AND -1 SHIFTS NOTHING. */
        reset();
        sis_scores_show(-1);
        for (i = 0; i < 10; i++)
            assert(hi_asked[10 + i] == i);

        /* Q3: A SLOT OF 0 DRAWS ENTRY 0 TWICE, since the comparison is
         * strictly greater. */
        reset();
        sis_scores_show(0);
        assert(hi_asked[10 + 0] == 0);
        assert(hi_asked[10 + 1] == 0);

        /* Q4: ONLY THE LAST BYTE OF THE ARGUMENT IS READ: $11FFC is a
         * byte move, so the high half of a long is not part of it. */
        reset();
        sis_scores_show(0x12340003);
        assert(hi_asked[10 + 4] == 3);
        assert(hi_asked[10 + 9] == 8);
    }

    printf("test_score: ok\n");
    return 0;
}
