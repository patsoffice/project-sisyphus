/* The mini enemies on the host: the gates, thresholds and the payout.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT A BOARD ROW CANNOT STAGE HERE. The routine fires on level 5 in
 * one band, and whether a window holds a creature three units away or
 * five is the recording's business: a row sees the distances the
 * playthrough happened to produce. The boundary is where a port goes
 * wrong, so the pairs at 3 against 4 and 4 against 5 are staged
 * deliberately, in both axes, for both thresholds.
 *
 * THE TWO SCORE ROUTINES ARE REAL HERE AND $194BA IS NOT. The first two
 * are ours and cheap; $194BA is still Atari's, so it counts its calls
 * and records the record it was handed, which is also how a case tells a
 * squash from a near miss without reading five fields.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "mini.h"

#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "rng.h"      /* for $13A98's stub: the port is not linked here */
#include "romcall.h"
#include "romdata.h"  /* sis_stepx and sis_stepy, the headings $19976 reads */
#include "bios.h"     /* for the three BIOS stubs' prototypes */
#include "score.h"
#include "text.h"  /* sis_print_string, stubbed below */
#include "sndcue.h"

#include "pace.h"   /* sis_frame_hold, stubbed below */
#include "setup.h"  /* sis_level_enter, with it */

static int n_cue;
static int32_t cue[8];

/* THE FOLD IS OURS NOW, so there is no call left to count: $194BA is
 * sis_mini_anim in mini.c and the groups below read the records
 * instead. Every record's sequence pointer is parked at a sentinel
 * before each call, and a fold is the only thing in this file that
 * moves one: mode 2 plants by kind, and the squash then puts its own
 * frame over the top for kinds 9 and 7.
 *
 * IT ASKS MORE THAN THE COUNTER DID. The squash sets the mode to 2
 * BEFORE handing the record over, and the dispatch plants a sequence
 * only for mode 2, so a port that called the fold first would reach the
 * mode 0 arm, plant nothing, and read as no fold at all. */
/* A CURSOR NO ARM PLANTS, which is what $ABCD was: the fold pass
 * replaces a record's cursor and this is how a record it has not
 * reached is told from one it has. */
static const struct sis_frame *unplanted[1];
#define FOLD_SENTINEL unplanted

static void park_sequences(void)
{
    uint8_t i;

    for (i = 0; i != SIS_MINIREC_COUNT; i++)
        sis_minirec[i].anim = FOLD_SENTINEL;
}

static int folded_at(uint8_t i)
{
    return sis_minirec[i].anim != FOLD_SENTINEL;
}

static int n_folded(void)
{
    uint8_t i;
    int n = 0;

    for (i = 0; i != SIS_MINIREC_COUNT; i++)
        n += folded_at(i);
    return n;
}

/* The ROM routines the fold's other two modes still reach, recorded in
 * ORDER as well as counted. There were three and now there is one:
 * $198BC, the second heading search, which our own mode 1 head runs as
 * its tail. The squash arrives with mode 2 every time, so group R reads
 * zero here and group S is what drives the other arms.
 *
 * THE RECORD IS KEPT TOO, because the fold hands each of them the record
 * it was given and a port passing something else would still count. */
/* WHERE THE ARENA IS. $19460 shifts a position right by 3 and biases
 * each axis by a byte, $59 across and $5A down, so cell (c, r) begins at
 * ((c + $59) * 8, (r + $5A) * 8). The two the groups below use are read
 * off Atari's own bitmap: row 1 column 1 is clear and row 0 column 0 is
 * wall, as is everything outside the grid.
 *
 * THIS IS WHAT REPLACED A DIAL. The verdict used to be a stub answering
 * from a counter, which meant the search's groups agreed with any
 * $1937C at all. Now the step below places the record in one of these
 * two cells and the REAL verdict decides: inverting the bit sense in
 * $19460 fails group S as well as X, which is a reach the dial did not
 * have. */
#define ARENA_X(c) ((int16_t)(((c) + 0x59) * 8))
#define ARENA_Y(r) ((int16_t)(((r) + 0x5A) * 8))

/* $19976 IS OURS NOW, so there is no step to stub and these groups
 * run the real one: the real tables, the real maze and the real
 * neighbor walk. What that costs is the dial. The old stub decided
 * which probe landed in wall, and nothing here can do that directly,
 * because the neighbor box is 12 units wide and a step is at most 4:
 * a record placed to block one heading's landing is inside the box of
 * every other heading's landing too. THE WALL IS THE ONLY TEST THAT
 * CAN TELL TWO HEADINGS APART, and what decides it is the cell the
 * step crosses into.
 *
 * So the search groups below work the other way around. They compute
 * which headings a given start leaves clear, by stepping a COPY and
 * asking the map, and then assert that the search picked the first
 * clear one IN ITS OWN ORDER. That is independent of the search and
 * not of the step, which is the right split: the step has its own
 * groups and its own board differential, and these are about the
 * order, the turn and the bound. */

/* The long $19976 builds for a heading, before the kind is consulted. */
static int32_t step_long(const int16_t *tab, uint8_t facing)
{
    return (int32_t)((uint32_t)(int32_t)tab[facing] << 8);
}

/* And the long it LEAVES THERE, which is the same step quartered for a
 * kind 7 and not for the others. $199B8 is a byte compare against 7
 * exactly. The position never sees this: it takes the full step
 * whatever the kind, which is the asymmetry the port's comment and
 * diff_19976.rhai's S0 and S1 are about.
 *
 * $6200 IS THE BOARD'S OWN NUMBER. mobrec.h records record 0 advancing
 * by $6200 a tick over ten frames of the all-levels recording, read off
 * the machine long before this was ported; that is a kind 7 at heading
 * 3, and it is what this returns. */
static int32_t step_vel(const int16_t *tab, uint8_t facing, uint8_t kind)
{
    int32_t v = step_long(tab, facing);

    return kind == 7u ? v >> 2 : v;
}

/* A cell with every neighbor clear, so one step out of it lands clear
 * whatever the heading: the quiet default for the groups that are not
 * about the search. Column 5, row 5 of the picture in
 * atari-assets/romdata_step.h's neighbor, romdata_maze.h. */
#define CLEAR_COL 5
#define CLEAR_ROW 5

static void in_arena(struct sis_mini_rec *t, int col, int row)
{
    t->pos_x.all = (uint32_t)((int32_t)ARENA_X(col) << 16);
    t->pos_y.all = (uint32_t)((int32_t)ARENA_Y(row) << 16);
}

/* Would a step along this heading land somewhere the record may stand?
 * A COPY is stepped, so the record itself is where the search left it.
 * This asks the map and the neighbors exactly as $1937C does, through
 * the same two entries, and knows nothing about the search's order. */
static int heading_clear(struct sis_mini_rec *t, uint8_t facing)
{
    uint32_t px = t->pos_x.all;
    uint32_t py = t->pos_y.all;
    uint32_t vx = t->vel_x.all;
    uint32_t vy = t->vel_y.all;
    uint8_t was = t->facing;
    int clear;

    /* THE RECORD ITSELF IS STEPPED, not a copy of it, and that is not a
     * convenience. $193D8 skips the record it was handed BY ADDRESS, so
     * a copy on the stack is a tenth record as far as the walk is
     * concerned: it sits at the unstepped position, within the 12-unit
     * box of wherever the step lands, and every heading reads blocked.
     * A first draft of this did exactly that and the sweep failed on
     * its first cell, which is the port's own comment coming true. */
    t->facing = facing;
    sis_mini_step(t);
    clear = sis_mini_blocked(t) == 0;

    t->pos_x.all = px;
    t->pos_y.all = py;
    t->vel_x.all = vx;
    t->vel_y.all = vy;
    t->facing = was;
    return clear;
}

/* The heading $19692 must come back with: the entry heading if its step
 * is clear, else the first clear one `turn` at a time, or $10 when none
 * of the `tries` retries finds one. */
static uint8_t expect_found(struct sis_mini_rec *t, uint8_t turn,
                            int tries)
{
    uint8_t f = t->facing;
    int i;

    if (heading_clear(t, f)) {
        return f;
    }
    for (i = 0; i != tries; i++) {
        f = (uint8_t)((uint8_t)(f + turn) & 0x0Fu);
        if (heading_clear(t, f)) {
            return f;
        }
    }
    return 0x10u;
}

/* THE DRAWS ARE STAGED, not real: rng.c is not linked here, and a group
 * about which branch the head takes needs the answers fixed rather than
 * faithful. The queue is consumed in order and the bounds are recorded,
 * because the order of the four draws is itself part of the routine. */
static int16_t draw_queue[6];
static int32_t draw_bound[6];
static int n_draw;

static int32_t removed[16][2];
static int n_remove;
static int n_added;

int16_t sis_rand(int32_t bound)
{
    int16_t answer = 0;

    if (n_draw < (int)(sizeof draw_queue / sizeof draw_queue[0])) {
        answer = draw_queue[n_draw];
        draw_bound[n_draw] = bound;
    }
    n_draw++;
    return answer;
}

static void stage_draws(int16_t a, int16_t b, int16_t c, int16_t d)
{
    n_draw = 0;
    memset(draw_bound, 0, sizeof draw_bound);
    draw_queue[0] = a;
    draw_queue[1] = b;
    draw_queue[2] = c;
    draw_queue[3] = d;
}

/* THE NUMBER PRINTER COMES WITH score.c, which these groups link for
 * the payout, and it asks the BIOS for three things. Nothing here
 * reaches it - $28624 is what prints and no case calls that - so the
 * three stubs exist to satisfy the link and to say so if one ever runs.
 * Counted rather than left out, for that second reason. */
static int n_28e3c;

void bios_fmt_dec(uint32_t buf, int32_t value, uint8_t flags, uint8_t width)
{
    (void)buf;
    (void)value;
    (void)flags;
    (void)width;
    n_28e3c++;
}

void bios_desc(uint32_t desc, uint8_t x, uint8_t y)
{
    (void)desc;
    (void)x;
    (void)y;
    n_28e3c++;
}

void bios_stage_blit(struct bios_blit *stage, uint32_t entry, uint32_t desc,
                     uint16_t arg)
{
    (void)stage;
    (void)entry;
    (void)desc;
    (void)arg;
    n_28e3c++;
}

/* $18E6C, the other half of the pair, stubbed for the same reason. Only
 * the COUNT is kept: the one group that reaches a spawn is $18FFA's
 * guard, which asserts there was none. */
void sis_mob_add(int32_t type, int32_t index)
{
    (void)type;
    (void)index;
    n_added++;
}

/* $18F46, STUBBED RATHER THAN LINKED, as display_mob.c's own comment
 * says: linking that file means stubbing the whole display chain, and
 * what $190EE needs checked is the pair it hands over, which these
 * counters hold. diff_190ee.rhai is what reads the removal itself. */
void sis_mob_remove(int32_t type, int32_t index)
{
    if (n_remove < (int)(sizeof removed / sizeof removed[0])) {
        removed[n_remove][0] = type;
        removed[n_remove][1] = index;
    }
    n_remove++;
}

/* $158AC ANSWERS NOW, for $117B2's coin path. Nothing here
 * reads it, so the stub gives the suppressed path's 0. */
int32_t sis_sound_request(int32_t id)
{
    if (n_cue < (int)(sizeof cue / sizeof cue[0]))
        cue[n_cue] = id;
    n_cue++;
    return 0;
}

/* LINKED IN ONLY BECAUSE score.c IS. Nothing in test_mini reaches
 * $11AD8; this satisfies the reference and asserts if anything here
 * does reach it, which would mean the squash took a path to the high
 * score table and the groups below are testing something else. */
void sis_rom_1b4(int32_t rank, uint32_t rec)
{
    (void)rank;
    (void)rec;
    assert(0);
}

/* Level 5, the right band, one live creature of the given kind at the
 * published point plus the offsets. Every other record is left dead, so
 * a squash that walked past its own index would show as a second call.
 */
static struct sis_player_rec *stage(uint8_t kind, int16_t dx, int16_t dy)
{
    struct sis_player_rec *p = &sis_slots[0];
    struct sis_mini_rec *t = &sis_minirec[4];

    memset(sis_slots, 0, sizeof(sis_slots));
    memset(sis_minirec, 0, sizeof(sis_minirec));
    park_sequences();
    n_cue = 0;
    memset(cue, 0, sizeof cue);

    sis_level = 4;
    sis_snd_disable = 0;
    sis_pub_x = 0x40;
    sis_pub_y = 0x60;

    p->region = 1;
    p->timer.secs = 57;
    p->index = 0;
    p->score = 1000;

    t->status = 1;
    t->mode = 0;
    t->kind = kind;
    t->pos_x.w.whole = (int16_t)(sis_pub_x - dx);
    t->pos_y.w.whole = (int16_t)(sis_pub_y - dy);
    return p;
}

static int n_hiscore;
static int n_286b0;

/* $11FF8's two calls, which score.c reaches and this file does not
 * test: a recorder each, so the link closes and a call that arrived
 * here by accident would be visible. */
struct sis_hiscore_rec *bios_hiscore(uint8_t *const *ctl,
                                    struct sis_hiscore_rec *rec,
                                    int32_t index)
{
    (void)ctl;
    (void)index;
    n_hiscore++;
    return rec;
}

void sis_print_string(const char *const *table, int32_t col, int32_t row,
                      int32_t mode)
{
    (void)table;
    (void)col;
    (void)row;
    (void)mode;
    n_286b0++;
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

int main(void)
{
    /* ---- O: the two gates ------------------------------------------ */
    {
        uint16_t lv;

        /* O1: EVERY OTHER LEVEL DOES NOTHING. The word is zero based, so
         * the one level that squashes is 4 here and 5 on the screen. */
        for (lv = 0; lv < 6u; lv++) {
            struct sis_player_rec *p = stage(8, 0, 0);

            if (lv == 4u)
                continue;
            sis_level = lv;
            sis_mini_squash(p);
            assert(n_folded() == 0);
            assert(n_cue == 0);
            assert(sis_minirec[4].mode == 0);
        }

        /* O2: AND SO DOES ANY REGION BUT 1. $19262 is an equality test
         * against 1: a port reading it as nonzero fires here. */
        {
            struct sis_player_rec *p = stage(8, 0, 0);

            p->region = 2;
            sis_mini_squash(p);
            assert(n_folded() == 0);

            p = stage(8, 0, 0);
            p->region = 0;
            sis_mini_squash(p);
            assert(n_folded() == 0);
        }
    }

    /* ---- P: the thresholds, from both sides ------------------------ */
    {
        /* P1: A TYPE 8 SQUASHES AT 3 AND NOT AT 4, in each axis and in
         * both directions. The ROM's `bls` makes the threshold strict,
         * so a port spelling it `<=` squashes a creature a full unit
         * further away and passes every other case in this file. */
        static const struct {
            int16_t dx;
            int16_t dy;
            int want;
        } near8[] = {
            { 0, 0, 1 },   { 3, 0, 1 },   { -3, 0, 1 },
            { 0, 3, 1 },   { 0, -3, 1 },  { 3, 3, 1 },
            { 4, 0, 0 },   { -4, 0, 0 },  { 0, 4, 0 },
            { 0, -4, 0 },  { 3, 4, 0 },   { 4, 3, 0 },
        };
        unsigned k;

        for (k = 0; k != sizeof near8 / sizeof near8[0]; k++) {
            struct sis_player_rec *p = stage(8, near8[k].dx, near8[k].dy);

            sis_mini_squash(p);
            assert(n_folded() == near8[k].want);
        }

        /* P2: A TYPE 7 GETS ONE UNIT MORE, which is the only thing its
         * kind changes about the test: 4 squashes where a type 8's 4
         * does not, and 5 does not. */
        {
            struct sis_player_rec *p = stage(7, 4, 4);

            sis_mini_squash(p);
            assert(n_folded() == 1);

            p = stage(7, 5, 0);
            sis_mini_squash(p);
            assert(n_folded() == 0);

            p = stage(7, 0, 5);
            sis_mini_squash(p);
            assert(n_folded() == 0);
        }

        /* P3: AND A TYPE 9 IS A TYPE 8 FOR THE THRESHOLD. Only 7 widens
         * it; reading the test as "not 8" would widen this one too. */
        {
            struct sis_player_rec *p = stage(9, 4, 0);

            sis_mini_squash(p);
            assert(n_folded() == 0);

            p = stage(9, 3, 0);
            sis_mini_squash(p);
            assert(n_folded() == 1);
        }
    }

    /* ---- Q: which creatures are even looked at --------------------- */
    {
        struct sis_player_rec *p = stage(8, 0, 0);

        /* Q1: A DEAD ONE IS SKIPPED. $19274 tests +$18 first, before any
         * distance is taken, so a creature at the marble's own point is
         * still passed over. */
        sis_minirec[4].status = 0;
        sis_mini_squash(p);
        assert(n_folded() == 0);

        /* Q2: AND SO IS ONE ALREADY SQUASHED. Mode 2 is the flattened
         * state: without that test a squashed creature would be squashed
         * again every frame the marble sat on it, paying 500 points and
         * three seconds each time. */
        p = stage(8, 0, 0);
        sis_minirec[4].mode = 2;
        sis_mini_squash(p);
        assert(n_folded() == 0);
        assert(p->timer.secs == 57);

        /* Q3: ALL NINE ARE WALKED. One live creature in the last slot is
         * found, which a loop bounded at eight would miss. */
        p = stage(8, 0, 0);
        memset(sis_minirec, 0, sizeof(sis_minirec));
        park_sequences();
        sis_minirec[8].status = 1;
        sis_minirec[8].kind = 8;
        sis_minirec[8].pos_x.w.whole = sis_pub_x;
        sis_minirec[8].pos_y.w.whole = sis_pub_y;
        sis_mini_squash(p);
        assert(n_folded() == 1);
        assert(folded_at(8));

        /* Q4: AND MORE THAN ONE CAN GO IN A CALL. The ROM has no break:
         * two creatures on the same point are both squashed, and both
         * are paid for. */
        p = stage(8, 0, 0);
        sis_minirec[5] = sis_minirec[4];
        sis_mini_squash(p);
        assert(n_folded() == 2);
        assert(p->timer.secs == 57 + 6);
        assert(p->score == 1000 + 1000);
    }

    /* ---- R: what a squash pays ------------------------------------- */
    {
        struct sis_player_rec *p = stage(9, 1, 1);

        sis_mini_squash(p);

        /* R1: THE CREATURE STOPS. Mode 2, both velocity longs cleared,
         * and the fold called with this very record. */
        assert(sis_minirec[4].mode == 2);
        assert(sis_minirec[4].vel_x.all == 0);
        assert(sis_minirec[4].vel_y.all == 0);
        assert(folded_at(4));

        /* R2: THE KIND PICKS THE SPLAT AND THE CUE. A 9 gets $21EFE and
         * cue $5C. */
        assert(sis_minirec[4].anim == sis_mini_anim9);
        assert(n_cue == 1 && cue[0] == 0x5C);

        /* R3: THE PLAYER GETS THREE SECONDS AND 500 POINTS, through the
         * two score routines rather than by writing the fields: the
         * award also sets the banner, which is why $285B0 is linked in
         * and not stubbed. */
        assert(p->timer.secs == 60);
        assert(p->score == 1500);
        assert(p->flag_d8 == 1);

        /* R4: A 7 GETS THE OTHER PAIR. */
        p = stage(7, 1, 1);
        sis_mini_squash(p);
        assert(sis_minirec[4].anim == sis_squash_anim7);
        assert(n_cue == 1 && cue[0] == 0x5B);

        /* R5: AND AN 8 GETS A CUE AND THE FOLD'S OWN FRAME. The squash
         * has no third arm: $1933A falls through to the cue with no
         * store. WHAT THE RECORD ENDS WITH IS STILL NOT WHAT IT ARRIVED
         * WITH, and this line used to say it was: with the fold stubbed
         * out the staged sentinel survived, and now that the fold is
         * ours $19528 plants $21A62 for a kind 8. A port that gave the
         * squash a splat of its own for 8 fails here. */
        p = stage(8, 1, 1);
        sis_mini_squash(p);
        assert(sis_minirec[4].anim == sis_mini_anim8);
        assert(n_cue == 1 && cue[0] == 0x5A);

        /* R6: AND THE FOLD SAW MODE 2 ON EVERY ONE OF THEM. The squash
         * stores the mode before it hands the record over, so none of
         * the three routines the other arms dispatch to was entered.
         * NAME THE EDIT: move that store below the call and this fails
         * together with R2, R4 and R5. */
        assert(sis_minirec[4].facing != 0x10);
    }

    /* ---- S: $194BA on its own, the arms the squash cannot reach ----- */
    {
        struct sis_mini_rec *t = &sis_minirec[4];

        /* S1: MODE 0 RUNS TWO ROUTINES IN ORDER and plants nothing.
         * $194E8 is the head and $194F0 is the facing picker.
         *
         * THE WHOLE ARM IS OURS NOW, head, search and picker, so there
         * is no ROM call under mode 0 to count. What says the picker ran
         * AFTER the head is the animation: the head's kind 9 stop clears
         * the velocity pair, and a picker that ran first would have read
         * the velocity the record came in with and planted the DOWN
         * frame instead of the standing one. */
        (void)stage(9, 0, 0);
        stage_draws(1, 0, 0, 0);
        t->mode = 0;
        t->vel_y.all = 0x00010000u;
        sis_mini_anim(t);
        /* NO ASSERTION HERE THAT THE MODE 1 TAIL STAYED OUT. The row
         * used to count ROM calls and assert zero, which under mode 0
         * nothing could have incremented: $198BC is the mode 1 arm's
         * tail and this arm cannot reach it. The witness that would
         * work elsewhere, a heading of $10, is written by this arm's
         * own kind 9 stop, so it says nothing either. What covers the
         * dispatch reading the wrong arm is the animation below: the
         * chase would have chosen a heading and planted a different
         * frame. */
        assert(t->vel_y.all == 0);
        assert(t->anim == sis_mini_face9_still);
        assert(n_folded() == 1);

        /* S2: MODE 1 RUNS A DIFFERENT HEAD AND THE SAME TAIL. The head
         * is the chase, whose own tail is $198BC, so the sequence names
         * that; the picker then runs on whatever the chase left.
         * Reading the two modes as one arm passes S1. */
        (void)stage(8, 0, 0);
        t->mode = 1;
        t->vel_y.all = 0x00010000u;
        sis_mini_anim(t);
        /* OFF THE GRID EVERY HEADING IS WALL, so the chase's own tail
         * runs its nine attempts and gives up, which is what $10 here
         * says. The rows above, where the tail does not run, keep the
         * heading the staging wrote.
         *
         * AND THE FRAME FOLLOWS FROM THAT, which is the arm read end to
         * end rather than in pieces: giving up clears both velocity
         * longs, so the picker that runs after it sees a creature at
         * rest and plants the STANDING frame. It planted the down one
         * while $198BC was Atari's and the test stubbed it, because the
         * stub left the velocity the row had written. */
        assert(t->facing == 0x10);
        assert(t->vel_x.all == 0 && t->vel_y.all == 0);
        assert(t->anim == sis_mini_face8_still);
        assert(n_folded() == 1);

        /* S3: MODE 2 PLANTS BY KIND AND CALLS NOTHING. A 7 and an 8 get
         * their own sequences and every other kind gets $21EFE, which
         * is why a 9 and a 3 land in the same place. */
        {
            /* THE ARRAYS THEMSELVES, not their addresses. A pointer is a
             * constant a static initializer accepts; SIS_OFF is not, and
             * the two raw literals here were Atari's $21F8A and $21A62. */
            static const struct {
                uint8_t kind;
                const struct sis_frame *const *want;
            } bykind[] = {
                { 7, sis_mini_anim7 }, { 8, sis_mini_anim8 },
                { 9, sis_mini_anim9 }, { 3, sis_mini_anim9 },
            };
            unsigned k;

            for (k = 0; k != sizeof bykind / sizeof bykind[0]; k++) {
                (void)stage(bykind[k].kind, 0, 0);
                t->mode = 2;
                sis_mini_anim(t);
                assert(sis_minirec[4].anim == bykind[k].want);
                assert(t->facing != 0x10);
            }
        }

        /* S4: EVERY OTHER MODE DOES NOTHING AT ALL, which is a test of
         * the MISSING DEFAULT ARM and not of how the byte is read.
         * $194E2 branches to the exit when the compare against 2 fails,
         * so 3 and up fall out, and the negatives $194CE catches fall
         * out at the other end.
         *
         * THE SIGN IS NOT TESTABLE HERE, and a group claiming it would
         * be a fraud: with no default arm, an unsigned read sends $80
         * through $FF past the same three compares to the same return,
         * so the two readings agree on all 256 values. Both halves of
         * the range are in the table to say that they END UP THE SAME,
         * not that the cast decides it.
         *
         * NAME THE EDIT: give the routine a default arm - plant $21EFE
         * for anything that is not 0 or 1 - and every row here fails
         * while S1 through S3 still pass. */
        {
            static const uint8_t quiet[] = {
                3u, 4u, 0x7Fu, 0x80u, 0xFEu, 0xFFu
            };
            unsigned k;

            for (k = 0; k != sizeof quiet / sizeof quiet[0]; k++) {
                (void)stage(8, 0, 0);
                t->mode = quiet[k];
                sis_mini_anim(t);
                assert(t->facing != 0x10);
                assert(!folded_at(4));
                assert(t->mode == quiet[k]);
            }
        }
    }

    /* ---- T: $1960E, mode 0's head ---------------------------------- */
    {
        struct sis_mini_rec *t = &sis_minirec[4];

        /* T1: A KIND 7 STEPS THE BYTE IT ALREADY HOLDS, by the draw
         * minus two, and keeps four bits. It takes ONE draw, of bound 5,
         * and reaches neither the +$00 test nor the bound 4 draw below.
         * NAME THE EDIT: drop the mask and the wrap at the bottom of the
         * table fails while the middle rows pass. */
        {
            static const struct {
                uint8_t was;
                int16_t drew;
                uint8_t want;
            } step7[] = {
                {  0, 2,  0 }, {  0, 4,  2 }, {  5, 0,  3 },
                {  0, 0, 14 }, {  1, 0, 15 }, { 15, 4,  1 },
                { 14, 3, 15 },
            };
            unsigned k;

            for (k = 0; k != sizeof step7 / sizeof step7[0]; k++) {
                (void)stage(7, 0, 0);
                stage_draws(step7[k].drew, 9, 9, 9);
                t->facing = step7[k].was;
                in_arena(t, CLEAR_COL, CLEAR_ROW);
                sis_mini_mode0(t);
                assert(t->facing == step7[k].want);
                assert(n_draw == 1);
                assert(draw_bound[0] == 5);
            }
        }

        /* T2: EVERY OTHER KIND IS GIVEN A FRESH VALUE, and which of two
         * pairs comes from the record's +$00 LONG: clear gives 0 or 8,
         * set gives 4 or 12. $1963C is a `tst.l`, so a port testing a
         * byte or a word would read the clear arm for a +$00 of
         * $00000001 and land on 8 instead of 12. */
        {
            static const struct {
                uint32_t head;
                int16_t drew;
                uint8_t want;
            } pick[] = {
                { 0x00000000u, 0,  0 }, { 0x00000000u, 1,  8 },
                { 0x00000001u, 0,  4 }, { 0x80000000u, 1, 12 },
                { 0x00010000u, 0,  4 },
            };
            unsigned k;

            for (k = 0; k != sizeof pick / sizeof pick[0]; k++) {
                (void)stage(8, 0, 0);
                stage_draws(pick[k].drew, 1, 9, 9);
                t->vel_x.all = pick[k].head;
                in_arena(t, CLEAR_COL, CLEAR_ROW);
                sis_mini_mode0(t);
                assert(t->facing == pick[k].want);

                /* AND BOTH ARMS GO ON TO THE SECOND DRAW, of bound 4:
                 * the first is 2 either way and the second decides
                 * whether the record stops. */
                assert(n_draw == 2);
                assert(draw_bound[0] == 2 && draw_bound[1] == 4);
            }
        }

        /* T3: A KIND 9 THAT DRAWS ZERO ON THE SECOND STOPS. $19674 puts
         * $10 in the byte just chosen and $1967C and $19680 clear both
         * head longs, which is the branch the whole D0 reading is about.
         * THE ORDER MATTERS: the byte is picked first and then
         * overwritten, so a port that tested before picking would leave
         * $10 in place but take the wrong draw. */
        (void)stage(9, 0, 0);
        stage_draws(1, 0, 9, 9);
        t->vel_x.all = 0x11112222u;
        t->vel_y.all = 0x33334444u;
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_mini_mode0(t);
        assert(t->facing == 0x10);
        assert(t->vel_x.all == 0);
        assert(t->vel_y.all == 0);

        /* T4: AND ONLY A KIND 9. An 8 with the same two draws keeps the
         * byte the arm above chose and the long the tail leaves alone.
         *
         * ONLY vel_y WITNESSES IT, and $19976 being ours is why. The
         * tail's step writes BOTH longs now, so neither survives the
         * call; what separates the two outcomes is their value. Heading
         * 12 has no x component at all, so vel_x reads zero whether the
         * stop fired or the step ran, while vel_y carries the heading's
         * own -$400 shifted. The group above, where the facing is $10
         * and both are zero, is what reads the clear itself. */
        (void)stage(8, 0, 0);
        stage_draws(1, 0, 9, 9);
        t->vel_x.all = 0x11112222u;
        t->vel_y.all = 0x33334444u;
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_mini_mode0(t);
        assert(t->facing == 12);
        assert(t->vel_y.all == (uint32_t)step_vel(sis_stepy, 12, 8u));

        /* T5: AND ONLY ON A ZERO. The same kind 9 with the second draw
         * answering 1 is left alone, which is the half of $1966A that
         * our own $194BA broke when the head was still Atari's: with the
         * dispatch in C the long that `tst.l` reads carried our leftover
         * and this branch stopped happening at all. */
        (void)stage(9, 0, 0);
        stage_draws(1, 1, 9, 9);
        t->vel_x.all = 0x11112222u;
        t->vel_y.all = 0x33334444u;
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_mini_mode0(t);
        assert(t->facing == 12);
        assert(t->vel_y.all == (uint32_t)step_vel(sis_stepy, 12, 8u));

        /* T6: THE TAIL RUNS WHATEVER THE ARM. $19682 is below every
         * branch, so both paths that leave the record moving reach the
         * search, which takes its first step from the heading the arm
         * above had just written.
         *
         * THE TAIL IS OURS NOW, so there is no ROM call to count and
         * this reads the step instead. Kind 9's stopping arm is left
         * out ON PURPOSE: it writes the $10 the search returns on, so
         * no step happens and the group could not tell a tail that ran
         * from one that was never called. Group V1 is what covers it. */
        {
            static const struct {
                uint8_t kind;
                int16_t drew;
                uint8_t head;
            } arms[] = {
                { 7u, 5u, 3u },   /* 5 + 0, then minus 2, masked */
                { 8u, 1u, 8u },   /* 1 << 3, the velocity being zero */
            };
            unsigned k;

            for (k = 0; k != sizeof arms / sizeof arms[0]; k++) {
                (void)stage(arms[k].kind, 0, 0);
                in_arena(t, CLEAR_COL, CLEAR_ROW);
                stage_draws(arms[k].drew, 1, 9, 9);
                in_arena(t, CLEAR_COL, CLEAR_ROW);
                sis_mini_mode0(t);
                assert(t->facing == arms[k].head);
                /* THE STEP RAN, and the velocity is how that is read now
                 * the tail is ours: $19976 leaves the heading's own step
                 * there, and the clear cell above means no turn happened
                 * to change which heading that is. A tail that was never
                 * called leaves the zero the staging wrote. */
                assert(t->vel_x.all
                       == (uint32_t)step_vel(sis_stepx, arms[k].head,
                                             arms[k].kind));
                assert(t->vel_y.all
                       == (uint32_t)step_vel(sis_stepy, arms[k].head,
                                             arms[k].kind));
            }
        }
    }

    /* ---- U: $1953E, the facing picker ------------------------------ */
    {
        struct sis_mini_rec *t = &sis_minirec[4];

        /* U1: THE Y AXIS DECIDES FIRST. Every row here carries a
         * velocity on BOTH axes, so a port that read x before y would
         * pass none of the four: the diagonal is the case the game is
         * mostly in and the one a straight-line table cannot see. */
        {
            static const struct {
                uint8_t kind;
                int32_t vx;
                int32_t vy;
                const struct sis_frame *const *want;
            } diag[] = {
                { 8,  0x10000,  0x10000, sis_mini_face8_down },
                { 8,  0x10000, -0x10000, sis_mini_face8_up },
                { 8, -0x10000,  0x10000, sis_mini_face8_down },
                { 9, -0x10000, -0x10000, sis_mini_face9_up },
            };
            unsigned k;

            for (k = 0; k != sizeof diag / sizeof diag[0]; k++) {
                (void)stage(diag[k].kind, 0, 0);
                t->vel_x.all = (uint32_t)diag[k].vx;
                t->vel_y.all = (uint32_t)diag[k].vy;
                sis_mini_face(t);
                assert(t->anim == diag[k].want);
            }
        }

        /* U2: THE X AXIS IS REACHED ONLY ON A ZERO Y, and the standing
         * frame only when both are zero. Ten rows, five per kind, which
         * is every arm of the two tables. */
        {
            static const struct {
                uint8_t kind;
                int32_t vx;
                const struct sis_frame *const *want;
            } axis[] = {
                { 8,  0x10000, sis_mini_face8_right },
                { 8, -0x10000, sis_mini_face8_left },
                { 8,        0, sis_mini_face8_still },
                { 9,  0x10000, sis_mini_face9_right },
                { 9, -0x10000, sis_mini_face9_left },
                { 9,        0, sis_mini_face9_still },
            };
            unsigned k;

            for (k = 0; k != sizeof axis / sizeof axis[0]; k++) {
                (void)stage(axis[k].kind, 0, 0);
                t->vel_x.all = (uint32_t)axis[k].vx;
                t->vel_y.all = 0;
                sis_mini_face(t);
                assert(t->anim == axis[k].want);
            }
        }

        /* U3: ONLY THE WHOLE WORD IS READ, so a creature moving a
         * fraction of a pixel a frame stands still in the picture. Both
         * axes carry a fraction here and the answer is the standing
         * frame; a port reading the long would plant the DOWN frame. */
        (void)stage(8, 0, 0);
        t->vel_x.all = 0x0000FFFFu;
        t->vel_y.all = 0x00001234u;
        sis_mini_face(t);
        assert(t->anim == sis_mini_face8_still);

        /* AND A NEGATIVE FRACTION IS STILL A ZERO WHOLE. $FFFF8000 is
         * minus a half, whose whole word is -1 and which DOES face up,
         * where $0000FFFF is almost one and does not face down. The
         * pair is what pins the boundary. */
        (void)stage(8, 0, 0);
        t->vel_y.all = 0xFFFF8000u;
        sis_mini_face(t);
        assert(t->anim == sis_mini_face8_up);

        /* U4: A KIND 7 TAKES ONE FRAME WHATEVER IT IS DOING. $19576 is
         * reached before any velocity test, so the four rows differ in
         * the velocity and agree in the answer. */
        {
            static const struct {
                int32_t vx;
                int32_t vy;
            } any[] = {
                { 0, 0 }, { 0x10000, 0 }, { 0, -0x10000 },
                { -0x10000, 0x10000 },
            };
            unsigned k;

            for (k = 0; k != sizeof any / sizeof any[0]; k++) {
                (void)stage(7, 0, 0);
                t->vel_x.all = (uint32_t)any[k].vx;
                t->vel_y.all = (uint32_t)any[k].vy;
                sis_mini_face(t);
                assert(t->anim == sis_mini_face7);
            }
        }

        /* U5: AND EVERY OTHER KIND IS LEFT ALONE. $1955C and $19570
         * branch to the exit, so the sentinel the staging planted
         * survives. The sign of the kind byte CANNOT be seen here, for
         * the reason group S4 gives: with no default arm, $87 exits
         * whether it reads as -121 or as 135. */
        {
            static const uint8_t other[] = { 0u, 6u, 10u, 0x87u, 0xFFu };
            unsigned k;

            for (k = 0; k != sizeof other / sizeof other[0]; k++) {
                (void)stage(other[k], 0, 0);
                t->vel_y.all = 0x00010000u;
                sis_mini_face(t);
                assert(t->anim == FOLD_SENTINEL);
            }
        }
    }

    /* ---- V: $19692, the heading search ----------------------------- */
    {
        struct sis_mini_rec *t = &sis_minirec[4];
        uint32_t px;
        uint32_t py;

        /* V1: A STOPPED RECORD IS NOT STEPPED AT ALL. $1969A tests the
         * heading byte against the same $10 the exhausted exit writes,
         * so the search is a no-op once it has given up. Dropping that
         * test steps, and the velocity is what says it did. */
        (void)stage(8, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        t->facing = 0x10;
        px = t->pos_x.all;
        t->vel_x.all = 0u;
        sis_mini_steer(t);
        assert(t->pos_x.all == px);
        assert(t->facing == 0x10);
        assert(t->vel_x.all == 0u);

        /* V2: A CLEAR FIRST STEP ENDS THE SEARCH, and the position goes
         * back. The heading is untouched, which says no turn happened,
         * and the velocity the step wrote SURVIVES: the save and the
         * restore are of the position pair only. The cell is the one
         * with every neighbor clear, so the first probe cannot fail. */
        (void)stage(8, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        t->facing = 3;
        px = t->pos_x.all;
        py = t->pos_y.all;
        sis_mini_steer(t);
        assert(t->facing == 3);
        assert(t->pos_x.all == px);
        assert(t->pos_y.all == py);
        assert(t->vel_x.all == (uint32_t)step_vel(sis_stepx, 3, 8u));
        assert(t->vel_y.all == (uint32_t)step_vel(sis_stepy, 3, 8u));

        /* V3: THE SEARCH OVER THE WHOLE ARENA. Every cell, every entry
         * heading, both turn sizes: the heading it comes back with must
         * be the first one the map leaves clear, counted in the order
         * the kind turns. expect_found knows the order, the turn and
         * the bound and nothing else; which headings are clear it asks
         * the map, so this compares the search against the map rather
         * than against another copy of the search.
         *
         * THE EDITS IT CATCHES are the three numbers in $19692 that no
         * single staging can reach: the turn of 4 against 1 at $196B4,
         * the $F mask at $196F8, and the twelve at $196E4. Each of them
         * changes which heading wins in some cell of the sweep.
         *
         * AND THE SWEEP SAYS SO ITSELF. A window that never blocks
         * agrees with any search at all, so the counters below record
         * what it actually reached and the asserts after the loop are
         * what keep this from going quiet if the maze or the step ever
         * changes under it. */
        {
            static const struct {
                uint8_t kind;
                uint8_t turn;
                int tries;
            } walk[] = { { 7u, 1u, 12 }, { 8u, 4u, 3 }, { 9u, 4u, 3 } };
            int seen_first = 0;
            int seen_turned = 0;
            int seen_stopped = 0;
            unsigned k;

            for (k = 0; k != sizeof walk / sizeof walk[0]; k++) {
                int col;

                for (col = 0; col != 16; col++) {
                    int row;

                    for (row = 0; row != 16; row++) {
                        uint8_t f;

                        for (f = 0; f != 16u; f++) {
                            uint8_t want;

                            (void)stage(walk[k].kind, 0, 0);
                            in_arena(t, col, row);
                            t->facing = f;
                            px = t->pos_x.all;
                            py = t->pos_y.all;
                            want = expect_found(t, walk[k].turn,
                                                walk[k].tries);
                            sis_mini_steer(t);

                            assert(t->facing == want);
                            assert(t->pos_x.all == px);
                            assert(t->pos_y.all == py);

                            if (want == 0x10u) {
                                /* $19720 clears the pair on the way out. */
                                assert(t->vel_x.all == 0u);
                                assert(t->vel_y.all == 0u);
                                seen_stopped++;
                            } else {
                                assert(t->vel_x.all
                                       == (uint32_t)step_vel(
                                              sis_stepx, want,
                                              walk[k].kind));
                                assert(t->vel_y.all
                                       == (uint32_t)step_vel(
                                              sis_stepy, want,
                                              walk[k].kind));
                                if (want == f) {
                                    seen_first++;
                                } else {
                                    seen_turned++;
                                }
                            }
                        }
                    }
                }
            }

            /* THE THREE OUTCOMES ALL HAPPEN. Without the middle one
             * every row agrees with a search that never turns, and
             * without the last one with a search that never gives up. */
            assert(seen_first > 0);
            assert(seen_turned > 0);
            assert(seen_stopped > 0);
        }

        /* V4: THE EXHAUSTED EXIT IN FULL, said once rather than read
         * out of the sweep. Off the grid every heading is wall, so this
         * reaches the giving-up arm whatever the maze holds. $19720
         * writes $10 over the heading the last turn left and clears the
         * velocity pair; $1972E restores the position. */
        {
            static const uint8_t kinds[] = { 7u, 8u, 9u };
            unsigned k;

            for (k = 0; k != sizeof kinds / sizeof kinds[0]; k++) {
                (void)stage(kinds[k], 0, 0);
                in_arena(t, 0, 0);
                t->facing = 3;
                t->vel_x.all = 0x11112222u;
                t->vel_y.all = 0x33334444u;
                px = t->pos_x.all;
                py = t->pos_y.all;
                sis_mini_steer(t);
                assert(t->facing == 0x10);
                assert(t->vel_x.all == 0);
                assert(t->vel_y.all == 0);
                assert(t->pos_x.all == px);
                assert(t->pos_y.all == py);
            }
        }
    }

    /* ---- W: $1973C, the chase -------------------------------------- */
    {
        struct sis_mini_rec *t = &sis_minirec[4];

        /* A SLOT PLACED dx, dy FROM THE CREATURE, which is the
         * difference $1973C reads: it takes both positions off the
         * records and the published point is not in it. Every row below
         * says its dx and dy rather than the slot's address.
         *
         * THE CREATURE IS IN THE ARENA NOW, not at 64 by 96, and the
         * macro follows it rather than naming a fixed point. $198BC is
         * ours, so the chase's own tail runs for real: off the grid
         * every heading would be wall and the tail would stop the
         * record at $10, which is what these rows are not about. In the
         * clear cell the turn keeps the heading the chase chose, and
         * group V is where the turning itself is read. */
        #define WHERE(p, dx, dy)                                        \
            do {                                                        \
                (p)->status = 1;                                        \
                (p)->pos_x.w.whole =                                    \
                    (int16_t)(t->pos_x.w.whole - (dx));                 \
                (p)->pos_y.w.whole =                                    \
                    (int16_t)(t->pos_y.w.whole - (dy));                 \
            } while (0)

        /* THE BUDGET IS TWENTY PIXELS, which decides how every row here
         * is written. $19744 seeds the best distance at $140 and the
         * metric is the larger axis times SIXTEEN, so a slot is adopted
         * only when it is under twenty pixels away. That is why the
         * walking rows below use single-digit offsets and read their
         * answer off the QUADRANT, which the sign gives at any distance,
         * rather than off the ratio: at every distance a slot can be
         * adopted at, both axes shift down to zero cells and the ratio
         * arm is always the first one. Groups W6 and after reach the
         * other ratio arms through the fallback, and say so. */

        /* W1: THE NEARER OF TWO LIVE SLOTS WINS, and which one won is
         * read off the quadrant: slot 0 is down and right of the
         * creature and slot 1 is up and left, so the two answers differ
         * by 8. */
        (void)stage(7, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_nslots = 2;
        WHERE(&sis_slots[0], 12, 12);
        WHERE(&sis_slots[1], -6, -6);
        sis_mini_chase(t);
        assert(t->facing == 8);
        /* AND THE TAIL RAN ON THIS RECORD. $198BC is ours, so there is
         * no call to count: what says it ran is the step it left, which
         * only $19976 writes and only through the record it was handed.
         * The staging zeroes both longs, so a chase that never reached
         * its tail leaves them zero. */
        assert(t->vel_x.all == (uint32_t)step_vel(sis_stepx, 8, 7u));
        assert(t->vel_y.all == (uint32_t)step_vel(sis_stepy, 8, 7u));

        /* AND THE OTHER WAY ROUND, so neither row is passing on the
         * order of the walk. */
        (void)stage(7, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_nslots = 2;
        WHERE(&sis_slots[0], 6, 6);
        WHERE(&sis_slots[1], -12, -12);
        sis_mini_chase(t);
        assert(t->facing == 0);

        /* W2: A DEAD SLOT IS NO TARGET however close it is. $19756
         * tests +$18 before the distance, so the farther live slot
         * wins. */
        (void)stage(7, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_nslots = 2;
        WHERE(&sis_slots[0], 12, 12);
        WHERE(&sis_slots[1], -6, -6);
        sis_slots[1].status = 0;
        sis_mini_chase(t);
        assert(t->facing == 0);

        /* W3: AND THE COUNT BOUNDS THE WALK. The same pair with the
         * count at 1 never reaches slot 1, so the farther slot wins
         * again, this time with slot 1 alive. */
        (void)stage(7, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_nslots = 1;
        WHERE(&sis_slots[0], 12, 12);
        WHERE(&sis_slots[1], -6, -6);
        sis_mini_chase(t);
        assert(t->facing == 0);

        /* W4: AND NOTHING INSIDE THE BUDGET CHASES SLOT 0 ANYWAY, even
         * when slot 0 is dead. $19748 seeds the winner at the first
         * slot and the ROM never asks whether the walk improved on it,
         * so both slots being 600 pixels off leaves the heading coming
         * from a record the walk rejected and the status byte said was
         * not there.
         *
         * A PORT THAT CHECKED would be reasonable and wrong: falling
         * back on the live slot instead would answer 10. */
        (void)stage(7, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_nslots = 2;
        WHERE(&sis_slots[0], 600, 600);
        WHERE(&sis_slots[1], -600, -600);
        sis_slots[0].status = 0;
        sis_mini_chase(t);
        assert(t->facing == 2);

        /* W5: THE METRIC IS OCTAGONAL: the larger axis times 16 plus
         * the smaller times 6. Two rows, each against a metric a port
         * might reach for instead, and both inside the 320 budget.
         *
         * AGAINST MANHATTAN: slot 0 is 6 by 9 away, metric 180, and
         * slot 1 is 12 by 2, metric 204. Octagonal takes slot 0;
         * summing the axes takes slot 1 (15 against 14 scaled, 240
         * against 224). */
        (void)stage(7, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_nslots = 2;
        WHERE(&sis_slots[0], 6, 9);
        WHERE(&sis_slots[1], -12, -2);
        sis_mini_chase(t);
        assert(t->facing == 0);

        /* AGAINST CHEBYSHEV: slot 0 is 10 by 10, metric 220, and slot 1
         * is 13 by 1, metric 214. Octagonal takes slot 1; the larger
         * axis alone takes slot 0 (160 against 208). */
        (void)stage(7, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_nslots = 2;
        WHERE(&sis_slots[0], 10, 10);
        WHERE(&sis_slots[1], -13, -1);
        sis_mini_chase(t);
        assert(t->facing == 8);

        /* W6: A KIND 7 GETS ONE OF SIXTEEN HEADINGS, four quadrants by
         * four ratios. The whole map, because the quadrant arms and the
         * ratio arms are independent and a row per quadrant would leave
         * three quarters of the ratios unread.
         *
         * EVERY ROW HERE IS OUT OF BUDGET, which is not a flaw in the
         * rows but the only way to reach these arms: a slot the walk
         * adopts is within twenty pixels, where both cell counts are
         * zero. The chase still reads the position of the slot these
         * rows place, because that slot is the one $19748 seeded the
         * winner with. The game reaches the ratio arms the same way. */
        {
            static const struct {
                int16_t dx;
                int16_t dy;
                uint8_t want;
            } face16[] = {
                /* dx > 0, dy > 0: the quadrant that adds nothing */
                {  64,  16, 1u }, {  64,  64, 2u }, {  16,  64, 3u },
                /* dx < 0, dy > 0: plus 4 */
                { -64,  16, 5u }, { -64,  64, 6u }, { -16,  64, 7u },
                /* dx < 0, dy < 0: plus 8 */
                { -64, -16, 9u }, { -64, -64, 10u }, { -16, -64, 11u },
                /* dx > 0, dy < 0: plus 12 */
                {  64, -16, 13u }, {  64, -64, 14u }, {  16, -64, 15u },
            };
            unsigned k;

            for (k = 0; k != sizeof face16 / sizeof face16[0]; k++) {
                (void)stage(7, 0, 0);
                in_arena(t, CLEAR_COL, CLEAR_ROW);
                sis_nslots = 1;
                WHERE(&sis_slots[0], face16[k].dx, face16[k].dy);
                sis_mini_chase(t);
                assert(t->facing == face16[k].want);
            }
        }

        /* W7: AND A CREATURE EXACTLY LEVEL WITH THE MARBLE ALWAYS HEADS
         * THE SAME WAY, whichever side of it the creature is on. A zero
         * y difference takes the ratio arm's first branch for heading 0
         * AND falls through every quadrant arm, since each of the three
         * needs dy strictly positive or strictly negative. The rows
         * differ in the sign of dx and agree in the answer. */
        {
            static const int16_t level[] = { 64, -64, 0 };
            unsigned k;

            for (k = 0; k != sizeof level / sizeof level[0]; k++) {
                (void)stage(7, 0, 0);
                in_arena(t, CLEAR_COL, CLEAR_ROW);
                sis_nslots = 1;
                WHERE(&sis_slots[0], level[k], 0);
                sis_mini_chase(t);
                assert(t->facing == 0);
            }
        }

        /* W8: THE RATIO READS CELLS AND THE QUADRANT READS PIXELS,
         * which is the asymmetry a sub-cell difference exposes. Eight
         * pixels of y is half a cell, so $19822's shift makes it zero
         * and the ratio answers 0 as above - but $1984C tests the
         * difference itself, so the quadrant still fires and the answer
         * is a multiple of 4 rather than 0.
         *
         * READING EITHER TEST AT THE OTHER'S WIDTH FAILS A ROW HERE: at
         * cell width the quadrant would add nothing and all four would
         * answer 0, and at pixel width the ratio would answer 1 or 3 and
         * none of the four would be a clean multiple. */
        {
            static const struct {
                int16_t dx;
                int16_t dy;
                uint8_t want;
            } sub[] = {
                {  64,  8, 0u },  {  -64,  8, 4u },
                { -64, -8, 8u },  {   64, -8, 12u },
            };
            unsigned k;

            for (k = 0; k != sizeof sub / sizeof sub[0]; k++) {
                (void)stage(7, 0, 0);
                in_arena(t, CLEAR_COL, CLEAR_ROW);
                sis_nslots = 1;
                WHERE(&sis_slots[0], sub[k].dx, sub[k].dy);
                sis_mini_chase(t);
                assert(t->facing == sub[k].want);
            }
        }

        /* W9: A KIND 8 OR 9 GETS ONE OF FOUR, from the SIGNED y
         * difference shifted down by 4, and reaches the x test only
         * when that is exactly zero. */
        {
            static const struct {
                uint8_t kind;
                int16_t dx;
                int16_t dy;
                uint8_t want;
            } face4[] = {
                { 8u,   0,  64, 4u }, { 8u,   0, -64, 0x0Cu },
                { 8u,  64,   0, 0u }, { 8u, -64,   0, 8u },
                { 8u,   0,   0, 8u },
                { 9u,   0,  64, 4u }, { 9u, -64,   0, 8u },
            };
            unsigned k;

            for (k = 0; k != sizeof face4 / sizeof face4[0]; k++) {
                (void)stage(face4[k].kind, 0, 0);
                in_arena(t, CLEAR_COL, CLEAR_ROW);
                sis_nslots = 1;
                WHERE(&sis_slots[0], face4[k].dx, face4[k].dy);
                sis_mini_chase(t);
                assert(t->facing == face4[k].want);
            }
        }

        /* W10: AND THE FOUR-WAY SHIFT IS ARITHMETIC, WHICH IS NOT
         * SYMMETRIC. $1987C is `asr.w #4`, so 8 pixels of y shifts to 0
         * and MINUS 8 shifts to minus 1: a creature half a cell below
         * the marble reads as level and one half a cell above reads as
         * above. A port dividing by 16 rounds both to zero and answers
         * the same heading twice. */
        (void)stage(8, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_nslots = 1;
        WHERE(&sis_slots[0], 64, 8);
        sis_mini_chase(t);
        assert(t->facing == 0);

        (void)stage(8, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        sis_nslots = 1;
        WHERE(&sis_slots[0], 64, -8);
        sis_mini_chase(t);
        assert(t->facing == 0x0C);

        #undef WHERE
    }

    /* ---- X: $19460, the wall -------------------------------------- */
    {
        /* READ OFF THE PICTURE in atari-assets/romdata_maze.h, which the
         * emitter draws from the same bytes: row 1 is
         * `#..###..###...##`, so columns 1 and 2 are clear and 0 and 3
         * are wall. These rows name the cell rather than the coordinate
         * so the bias arithmetic is stated once, in ARENA_X and ARENA_Y.
         */

        /* X1: A CLEAR CELL READS CLEAR. */
        assert(sis_mini_wall(ARENA_X(1), ARENA_Y(1)) == 0);
        assert(sis_mini_wall(ARENA_X(2), ARENA_Y(1)) == 0);

        /* X2: A WALL CELL READS WALL. Column 0 is the arena's left edge
         * and column 3 is an interior wall, so this is not only the
         * border answering. */
        assert(sis_mini_wall(ARENA_X(0), ARENA_Y(1)) == 1);
        assert(sis_mini_wall(ARENA_X(3), ARENA_Y(1)) == 1);

        /* X3: ANY CELL WITHIN A CELL'S WIDTH OF A CLEAR ONE IS STILL IT.
         * A cell is eight units, so the seven after the boundary read the
         * same; the eighth is the next cell, which here is wall. This is
         * what pins the shift at 3: a shift of 4 would make the clear
         * run sixteen wide and row 1 column 3 clear with it. */
        assert(sis_mini_wall((int16_t)(ARENA_X(1) + 7), ARENA_Y(1)) == 0);
        assert(sis_mini_wall((int16_t)(ARENA_X(2) + 7), ARENA_Y(1)) == 0);
        assert(sis_mini_wall((int16_t)(ARENA_X(2) + 8), ARENA_Y(1)) == 1);

        /* X4: OFF THE GRID IS WALL, on all four sides. The range check is
         * what holds a creature in, and dropping any one of its four
         * branches fails exactly one of these. */
        assert(sis_mini_wall(ARENA_X(-1), ARENA_Y(1)) == 1);
        assert(sis_mini_wall(ARENA_X(16), ARENA_Y(1)) == 1);
        assert(sis_mini_wall(ARENA_X(1), ARENA_Y(-1)) == 1);
        assert(sis_mini_wall(ARENA_X(1), ARENA_Y(16)) == 1);

        /* X5: AND THE GRID WRAPS EVERY 256 CELLS. A column 256 cells to
         * the right comes back as column 1 and reads CLEAR, because
         * nothing range-checks the position before the bias narrows it.
         * The third row says the wrap lands on the right column rather
         * than merely somewhere clear.
         *
         * WHAT THIS CATCHES is the plausible fix: rejecting a position
         * far outside the arena up front, which reads wall for all three
         * and is what a reader who had not checked would write. It does
         * NOT catch a subtract done on the word instead of the byte;
         * those two are the same routine for every input, and mini.c says
         * why. */
        assert(sis_mini_wall((int16_t)(ARENA_X(1) + 0x800), ARENA_Y(1)) == 0);
        assert(sis_mini_wall(ARENA_X(1), (int16_t)(ARENA_Y(1) + 0x800)) == 0);
        assert(sis_mini_wall((int16_t)(ARENA_X(3) + 0x800), ARENA_Y(1)) == 1);
    }

    /* ---- Y: $193D8, the neighbor box ------------------------------- */
    {
        struct sis_mini_rec *t = &sis_minirec[4];
        struct sis_mini_rec *o = &sis_minirec[0];
        const int16_t x = ARENA_X(1);
        const int16_t y = ARENA_Y(1);

        /* Y1: AN EMPTY ARRAY IS CLEAR. stage() leaves every record but
         * one dead, so this is the walk finding nothing. */
        (void)stage(8, 0, 0);
        assert(sis_mini_near(t, x, y) == 0);

        /* Y2: A LIVE ONE AT THE POINT IS NOT. */
        (void)stage(8, 0, 0);
        o->status = 1;
        o->pos_x.w.whole = x;
        o->pos_y.w.whole = y;
        assert(sis_mini_near(t, x, y) == 1);

        /* Y3: THE BOX IS TWELVE, EXCLUSIVE, on both axes and both signs.
         * Eight rows, because `< 12` against `<= 12` is one character and
         * only the exact edge can see it. */
        {
            static const struct {
                int16_t dx;
                int16_t dy;
                int32_t want;
            } edge[] = {
                { 11, 0, 1 },  { 12, 0, 0 },  { -11, 0, 1 }, { -12, 0, 0 },
                { 0, 11, 1 },  { 0, 12, 0 },  { 0, -11, 1 }, { 0, -12, 0 },
            };
            size_t k;

            for (k = 0; k != sizeof edge / sizeof edge[0]; k++) {
                (void)stage(8, 0, 0);
                o->status = 1;
                o->pos_x.w.whole = (int16_t)(x + edge[k].dx);
                o->pos_y.w.whole = (int16_t)(y + edge[k].dy);
                assert(sis_mini_near(t, x, y) == edge[k].want);
            }
        }

        /* Y4: A DEAD ONE IS NOT THERE AT ALL, however close. */
        (void)stage(8, 0, 0);
        o->status = 0;
        o->pos_x.w.whole = x;
        o->pos_y.w.whole = y;
        assert(sis_mini_near(t, x, y) == 0);

        /* Y5: AND NEITHER IS A FLATTENED ONE. Mode 2 is the squashed
         * state, so a creature walks over a splat; dropping that test
         * would make every squashed creature an obstacle for the rest of
         * the level. */
        (void)stage(8, 0, 0);
        o->status = 1;
        o->mode = 2;
        o->pos_x.w.whole = x;
        o->pos_y.w.whole = y;
        assert(sis_mini_near(t, x, y) == 0);

        /* Y6: A RECORD DOES NOT BLOCK ITSELF. The staged one is live and
         * sitting exactly where it is asked about, and the answer is
         * still clear, because the skip is by ADDRESS. */
        (void)stage(8, 0, 0);
        t->pos_x.w.whole = x;
        t->pos_y.w.whole = y;
        assert(sis_mini_near(t, x, y) == 0);

        /* Y7: AND IT ONLY SKIPS ITSELF. The same position in a DIFFERENT
         * record is an obstacle, which is what says the skip is not just
         * "a record at this point". */
        (void)stage(8, 0, 0);
        t->pos_x.w.whole = x;
        t->pos_y.w.whole = y;
        o->status = 1;
        o->pos_x.w.whole = x;
        o->pos_y.w.whole = y;
        assert(sis_mini_near(t, x, y) == 1);

        /* Y8: THE WALK REACHES ALL NINE. The only neighbor is the LAST
         * record, so a loop one short reads clear. */
        (void)stage(8, 0, 0);
        sis_minirec[SIS_MINIREC_COUNT - 1].status = 1;
        sis_minirec[SIS_MINIREC_COUNT - 1].pos_x.w.whole = x;
        sis_minirec[SIS_MINIREC_COUNT - 1].pos_y.w.whole = y;
        assert(sis_mini_near(t, x, y) == 1);
    }

    /* ---- Z: $1937C, the two tests together ------------------------- */
    {
        struct sis_mini_rec *t = &sis_minirec[4];
        struct sis_mini_rec *o = &sis_minirec[0];

        /* Z1: CLEAR CELL, NO NEIGHBORS. */
        (void)stage(8, 0, 0);
        t->pos_x.w.whole = ARENA_X(1);
        t->pos_y.w.whole = ARENA_Y(1);
        assert(sis_mini_blocked(t) == 0);

        /* Z2: THE WALL ALONE BLOCKS. */
        (void)stage(8, 0, 0);
        t->pos_x.w.whole = ARENA_X(3);
        t->pos_y.w.whole = ARENA_Y(1);
        assert(sis_mini_blocked(t) == 1);

        /* Z3: AND A NEIGHBOR ALONE BLOCKS, in a cell the wall says is
         * clear. Z2 and Z3 together are what say both tests are wired:
         * dropping either one fails exactly one of them. */
        (void)stage(8, 0, 0);
        t->pos_x.w.whole = ARENA_X(1);
        t->pos_y.w.whole = ARENA_Y(1);
        o->status = 1;
        o->pos_x.w.whole = ARENA_X(1);
        o->pos_y.w.whole = ARENA_Y(1);
        assert(sis_mini_blocked(t) == 1);

        /* Z4: IT READS THE RECORD'S OWN POSITION. The same record, moved
         * between the two calls and nothing else changed, answers
         * differently; a port that took the coordinates from anywhere
         * else would answer the same twice. */
        (void)stage(8, 0, 0);
        t->pos_x.w.whole = ARENA_X(1);
        t->pos_y.w.whole = ARENA_Y(1);
        assert(sis_mini_blocked(t) == 0);
        t->pos_x.w.whole = ARENA_X(3);
        assert(sis_mini_blocked(t) == 1);
    }

    /* ---- AA: $19976, the heading step ------------------------------ */
    {
        struct sis_mini_rec *t = &sis_minirec[4];

        /* AA1: THE POSITION TAKES THE FULL STEP AND THE VELOCITY DOES
         * NOT, which is the one thing in this routine no group above
         * can see: $19692 restores the position before it returns, so
         * every V row watches a position that went back. ONLY A DIRECT
         * CALL READS IT. Moving the quartering above the two adds
         * passes the entire file otherwise, which is why this group
         * exists and why it calls the step rather than the search. */
        {
            static const uint8_t kinds[] = { 7u, 8u, 9u };
            unsigned k;

            for (k = 0; k != sizeof kinds / sizeof kinds[0]; k++) {
                uint8_t f;

                for (f = 0; f != 16u; f++) {
                    uint32_t px;
                    uint32_t py;

                    (void)stage(kinds[k], 0, 0);
                    in_arena(t, CLEAR_COL, CLEAR_ROW);
                    t->facing = f;
                    px = t->pos_x.all;
                    py = t->pos_y.all;

                    sis_mini_step(t);

                    /* The whole step, whatever the kind. */
                    assert(t->pos_x.all
                           == (uint32_t)((int32_t)px
                                         + step_long(sis_stepx, f)));
                    assert(t->pos_y.all
                           == (uint32_t)((int32_t)py
                                         + step_long(sis_stepy, f)));
                    /* A quarter of it for a kind 7 only. */
                    assert(t->vel_x.all
                           == (uint32_t)step_vel(sis_stepx, f, kinds[k]));
                    assert(t->vel_y.all
                           == (uint32_t)step_vel(sis_stepy, f, kinds[k]));
                    /* And the heading is read, never written. */
                    assert(t->facing == f);
                }
            }
        }

        /* AA2: THE STEP ACCUMULATES rather than replacing, and heading
         * 4 is the one whose x step is zero, so this says a zero
         * component leaves its axis alone rather than clearing it. */
        (void)stage(8, 0, 0);
        in_arena(t, CLEAR_COL, CLEAR_ROW);
        t->facing = 4;
        {
            uint32_t px = t->pos_x.all;
            uint32_t py = t->pos_y.all;

            sis_mini_step(t);
            sis_mini_step(t);
            assert(t->pos_x.all == px);
            assert(t->pos_y.all
                   == (uint32_t)((int32_t)py + step_long(sis_stepy, 4) * 2));
        }
    }

    /* ---- AB: $198BC, the turn -------------------------------------- */
    {
        struct sis_mini_rec *t = &sis_minirec[4];
        int col;
        int row;
        unsigned k;
        int seen_entry = 0;
        int seen_turned = 0;
        int seen_stopped = 0;
        static const uint8_t kinds[] = { 7u, 8u, 9u };

        /* THE BOARD VECTORS COVER TWO CELLS, this covers every one of
         * the 256, which is the only reason to run the same routine
         * twice. diff_198bc.rhai owns the ORDER the headings are tried
         * in, with a teeth test on each of the three things that set
         * this routine apart from $19692; what is left for here is the
         * sweep, and the properties that hold at every cell.
         *
         * THE REACHABLE SETS ARE READ OFF THE DISASSEMBLY, not off the
         * loop below: the counter runs 0 to 8 and the heading starts
         * four back, so a kind 7 turning by one can only answer in
         * $-3 to +5 around the entry, and a kind 8 turning by four can
         * only answer at +4 or +8. Those two ranges are what a budget
         * of twelve or a missing back-up by four would break, and they
         * do not restate the search: they bound it. */
        for (k = 0; k != sizeof kinds / sizeof kinds[0]; k++) {
            for (col = 0; col != 16; col++) {
                for (row = 0; row != 16; row++) {
                    uint8_t f;

                    for (f = 0; f != 16u; f++) {
                        uint32_t px;
                        uint32_t py;
                        uint8_t got;
                        int clear;

                        (void)stage(kinds[k], 0, 0);
                        in_arena(t, col, row);
                        t->facing = f;
                        px = t->pos_x.all;
                        py = t->pos_y.all;

                        sis_mini_turn(t);
                        got = t->facing;

                        /* ON EVERY PATH, which is the one thing $19692
                         * does not promise and this does. */
                        assert(t->pos_x.all == px);
                        assert(t->pos_y.all == py);

                        if (got == 0x10u) {
                            assert(t->vel_x.all == 0);
                            assert(t->vel_y.all == 0);
                            seen_stopped++;
                            continue;
                        }

                        assert(got < 16u);
                        assert(t->vel_x.all
                               == (uint32_t)step_vel(sis_stepx, got,
                                                     kinds[k]));
                        assert(t->vel_y.all
                               == (uint32_t)step_vel(sis_stepy, got,
                                                     kinds[k]));
                        /* NOT INSIDE THE ASSERT: heading_clear steps
                         * the record and puts it back, and cppcheck is
                         * right that an assert is the wrong place for
                         * that. */
                        t->facing = got;
                        clear = heading_clear(t, got);
                        assert(clear);

                        if (got == f) {
                            seen_entry++;
                            continue;
                        }

                        seen_turned++;
                        if (kinds[k] == 7u) {
                            int d = (int)got - (int)f;

                            if (d > 8) {
                                d -= 16;
                            } else if (d < -8) {
                                d += 16;
                            }
                            assert(d >= -3 && d <= 5);
                        } else {
                            assert(got == (uint8_t)((f + 4u) & 0x0Fu)
                                   || got == (uint8_t)((f + 8u) & 0x0Fu));
                        }
                    }
                }
            }
        }

        /* AND ALL THREE OUTCOMES HAPPENED. A sweep that only ever took
         * the entry probe would agree with a port whose loop never
         * ran, and one that only ever gave up would agree with a port
         * that answered $10 at once. */
        assert(seen_entry != 0);
        assert(seen_turned != 0);
        assert(seen_stopped != 0);
    }

    /* W: $18FFA'S GUARD, which is the half of the spawner a host can
     * reach. The rest of it draws until $1937C accepts a point, which
     * needs the maze and all nine records interacting; diff_18ffa.rhai
     * checks that against a model, field by field.
     *
     * W1: ONE LIVE RECORD AND THE SPAWNER DOES NOTHING AT ALL. Not one
     * draw, not one display-list add, and not one byte of any record.
     */
    {
        uint8_t i;

        memset(sis_minirec, 0, sizeof sis_minirec);
        for (i = 0; i != SIS_MINIREC_COUNT; i++)
            sis_minirec[i].kind = 0xA5u;
        sis_minirec[4].status = 1u;
        n_draw = 0;
        n_added = 0;
        sis_mini_spawn();
        assert(n_draw == 0);
        assert(n_added == 0);
        for (i = 0; i != SIS_MINIREC_COUNT; i++)
            assert(sis_minirec[i].kind == 0xA5u);
        assert(sis_minirec[4].status == 1u);

        /* AND THE OTHER HALF OF THE GUARD IS THE BOARD'S. A record at
         * status 2 is a free record, so a call with one starts placing,
         * and the placement cannot run here: $1937C rejects every point
         * until the maze and all nine records are staged together, so
         * the draw loop does not terminate. It ran until n_draw
         * overflowed, which UBSan caught. diff_18ffa.rhai's f2 is where
         * that reading of the status is checked. */
    }

    /* V: $190EE, THE TEARDOWN. Nine records, each with a kind and an
     * index that differ from each other and from every other record's,
     * so the nine calls can be told apart and a swapped pair cannot
     * match by accident. */
    {
        uint8_t i;

        memset(sis_minirec, 0, sizeof sis_minirec);
        for (i = 0; i != SIS_MINIREC_COUNT; i++) {
            sis_minirec[i].status = (uint8_t)(1u + i);
            sis_minirec[i].kind = (uint8_t)(0x30u + i);
            sis_minirec[i].index = (uint8_t)(0x50u + i);
        }
        /* V1: record 4 starts DEAD and is still torn down, which is what
         * separates a teardown from a sweep. */
        sis_minirec[4].status = 0u;
        n_remove = 0;
        sis_mini_clear();

        /* V2: nine removals, in order, each with its own record's pair
         * the right way round. */
        assert(n_remove == (int)SIS_MINIREC_COUNT);
        for (i = 0; i != SIS_MINIREC_COUNT; i++) {
            assert(removed[i][0] == (int32_t)(0x30 + i));
            assert(removed[i][1] == (int32_t)(0x50 + i));
        }

        /* V3: and all nine are dead afterwards. */
        for (i = 0; i != SIS_MINIREC_COUNT; i++)
            assert(sis_minirec[i].status == 0u);

        /* V4: THE KIND IS SIGN-EXTENDED FROM A SIGNED BYTE. $190F6 is
         * `move.b` into a word then `ext.w`, so a kind of $80 reaches
         * $18F46 as -128 and not as 128. Nothing in the game sets one,
         * the kinds being 7, 8 and 9, but the extension is in the ROM
         * and this is the only place it can be read. */
        memset(sis_minirec, 0, sizeof sis_minirec);
        sis_minirec[0].kind = 0x80u;
        sis_minirec[0].index = 0xFFu;
        n_remove = 0;
        sis_mini_clear();
        assert(removed[0][0] == -128);
        assert(removed[0][1] == -1);
    }

    /* NOTHING PRINTED. The squash asks for score through $28608, which
     * only sets the request bit; the print is $28624's, and no case
     * above calls it. */
    assert(n_28e3c == 0);

    printf("test_mini: ok\n");
    return 0;
}
