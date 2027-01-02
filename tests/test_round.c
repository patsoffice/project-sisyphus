/* Host groups for $10504, the round driver.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THIS FILE IS THE ONLY ORACLE FOR MOST OF THE ROUTINE, and that is a
 * measured claim rather than a convenience. Attract enters $10504 once
 * per pass with sis_master at 1, which takes the one branch that skips
 * the banner, the bonus payout and the continue offer outright; both
 * recorded sessions are single-player games, and the payout is gated on
 * two slots having been alive and the offer on two slots with one of
 * them now out. Neither planted gate can carry a row at all, because
 * five sis_frame_wait calls inside the routine would spin forever with
 * interrupts masked. So the board sees the clears, the scroll-in and
 * the tail, and everything else is checked here.
 *
 * EVERY CALLEE IS STUBBED AND LOGGED IN ORDER, which is what makes the
 * descriptor choices falsifiable: the level index into the two pointer
 * tables, the two-way banner fork, the per-player panel and bank, and
 * the five continue messages are all arguments to $2572 and $2678 and
 * are recorded nowhere else. src/bios.c is deliberately NOT linked, so
 * bios_classify, bios_spend and bios_account are this file's too and
 * the credit arithmetic can be driven both ways.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bios.h"
#include "countdown.h"
#include "display_alpha.h"
#include "display_list.h"
#include "display_mob.h"
#include "upload.h"
#include "drive.h"
#include "input.h"
#include "membus.h"
#include "textdesc.h"
#include "memmap.h"
#include "pace.h"
#include "palette.h"
#include "players.h"
#include "recmap.h"
#include "rlink.h"
#include "rng.h"
#include "romcall.h"
#include "romdata.h"   /* sis_bonustab, now that the rows are carried */
#include "round.h"
#include "score.h"
#include "scroll.h"
#include "setup.h"
#include "sndcue.h"
#include "text.h"
#include "textdesc.h"

/* Big enough for the whole board: the routine reads six ROM tables
 * through SIS_AT and writes the display queue at $400408, so the image
 * has to span both. test_boot sizes its own the same way. */
#define IMAGE_LEN 0x880002u
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* ---------------------------------------------------------------- */
/* The logs.                                                         */

struct req {
    char kind;        /* 'R' a register, 'X' a retire */
    uint32_t desc;
    uint16_t arg;
};

#define REQ_MAX 64
static struct req reqs[REQ_MAX];
static int n_req;

static void note_req(char kind, uint32_t desc, uint16_t arg)
{
    if (n_req < REQ_MAX) {
        reqs[n_req].kind = kind;
        reqs[n_req].desc = desc;
        reqs[n_req].arg = arg;
    }
    n_req++;
}

struct glyph {
    int32_t value;
    int32_t flags;
    int32_t col;
    int32_t row;
    int32_t width;
    int32_t mode;
};

#define GLYPH_MAX 64
static struct glyph glyphs[GLYPH_MAX];
static int n_glyph;

#define CUE_MAX 32
static int32_t cues[CUE_MAX];
static int n_cue;

#define HOLD_MAX 64
static int32_t holds[HOLD_MAX];
static int n_hold;

#define STR_MAX 32
static const char *const *strs[STR_MAX];
static int32_t str_rows[STR_MAX];
static int n_str;

static int n_wait;
/* Waits taken while the continue offer is up. THE OFFER CLEARS THE EDGE
 * BYTE ON ENTRY, so a button raised against the global count is wiped
 * before the loop ever reads it; $10CD4's fifteen seconds on the global
 * clock is what marks the offer, and nothing else writes that value. */
static int n_offer_wait;
static int n_build;
static int n_setup;
static int n_upload;
static int n_seed;
static int n_clear16e8e;
static int n_283c2;
static int n_account;
static int32_t scroll_from;
static int32_t scroll_to;
static int32_t pal_level;

/* The callee log, one letter each, so order across modules is one
 * string rather than a count per stub. */
static char trace[256];
static int n_trace;

static const char *logs(void);

static void tr(char c)
{
    if (n_trace < (int)sizeof(trace) - 1) {
        trace[n_trace] = c;
    }
    n_trace++;
    /* A ROUND THAT NEVER ENDS IS THIS FILE'S OWN FAILURE MODE: the
     * routine waits on cells the fixture drives, so a wait the fixture
     * forgot to feed spins rather than failing. The cap is far past
     * the longest honest round, which is the 68-step scroll-in. */
    if (n_trace > 200000) {
        (void)fprintf(stderr, "test_round: runaway, trace began %s\n",
                      logs());
        abort();
    }
}

static const char *logs(void)
{
    trace[n_trace < (int)sizeof(trace) - 1 ? n_trace : (int)sizeof(trace) - 1]
        = '\0';
    return trace;
}

/* ---------------------------------------------------------------- */
/* What the fixture drives.                                          */

/* sis_frame_wait runs the global clock down: the continue offer waits
 * on sis_countdown.secs reaching -1 and nothing else would move it. */
static int wait_budget;
static int16_t rand_answer;
static int32_t price_answer;
static int32_t spend_answer;
/* The edge bits sis_frame_wait raises, and on which call. */
static int edge_at;
static uint8_t edge_bits;
/* How many credits the fixture adds, and when, so the loop's
 * "the count moved" arm can be driven. */
static int credit_at;
static int16_t credit_to;

/* ---------------------------------------------------------------- */
/* The stubs.                                                        */

void sis_palette_clear(void) { tr('p'); }
void sis_border_draw(void) { tr('a'); n_283c2++; }
void sis_records_free(void) { tr('f'); }
void sis_rlink_seed(void) { tr('l'); n_seed++; }
void sis_drive_tick(void) { tr('t'); }
void sis_upload(void) { tr('c'); }
void sis_paint_rows(void) { tr('b'); }
/* MODE 6 IS GONE BY THE TIME THE ROUTINE RETURNS, because $10F42's
 * tail clears +$1A on every slot it finds alive. $259B4 at $10EEA is
 * the one reader between the write and that clear, so what it saw is
 * the only witness the write has. */
static uint8_t setup_mode[2];
static uint8_t setup_status[2];

void sis_setup(void)
{
    tr('s');
    n_setup++;
    setup_mode[0] = sis_slots[0].mode;
    setup_mode[1] = sis_slots[1].mode;
    setup_status[0] = sis_slots[0].status;
    setup_status[1] = sis_slots[1].status;
}
void sis_display_build(void) { tr('d'); n_build++; }
void sis_score_upload(void) { tr('u'); n_upload++; }

/* $144E4, NOT $12DFA. The port called sis_drive_scroll here and this
 * stub agreed with it, which is a fixture confirming the port rather
 * than the ROM: $105DC and $105F8 both target $144E4, and the three
 * spawns it runs before delegating were silently skipped. */
void sis_scroll_cross(int32_t from, int32_t to)
{
    tr('S');
    scroll_from = from;
    scroll_to = to;
}

/* $10784 IS HANDED THE STEP ITSELF, and $10676's one call before the
 * loop is handed the camera instead, so the arguments are what tell the
 * two apart and what makes the -$20 threshold falsifiable. */
#define FLIP_MAX 96
static int32_t flips[FLIP_MAX];
static int n_pageflip;

void sis_mob_pageflip(int32_t shift)
{
    tr('m');
    if (n_pageflip < FLIP_MAX) {
        flips[n_pageflip] = shift;
    }
    n_pageflip++;
}

void sis_lvlpal_load(int16_t level)
{
    tr('v');
    pal_level = level;
}

void sis_timer_show(const struct sis_timer *t, int32_t slot)
{
    tr('e');
    (void)t;
    (void)slot;
}

void sis_alpha_clear_rows(int32_t from)
{
    tr('z');
    n_clear16e8e++;
    assert(from == 4);
}

int16_t sis_rand(int32_t bound)
{
    tr('r');
    assert(bound == 0x100);
    return rand_answer;
}

int32_t sis_sound_request(int32_t cue)
{
    tr('q');
    if (n_cue < CUE_MAX) {
        cues[n_cue] = cue;
    }
    n_cue++;
    return 1;
}

void sis_frame_hold(int32_t frames)
{
    tr('h');
    if (n_hold < HOLD_MAX) {
        holds[n_hold] = frames;
    }
    n_hold++;
}

void sis_frame_wait(void)
{
    tr('w');
    n_wait++;

    /* EVERYTHING THE FIXTURE DRIVES IS TIED TO THE OFFER, including
     * the clock. The scroll-in and the bonus payout wait dozens of
     * times before the offer opens, and a budget those waits had
     * already spent would leave the offer's own loop with nothing to
     * end it: the clock would never reach -1 and the round would spin
     * forever. */
    if (sis_countdown.secs != 0x0F) {
        return;
    }

    n_offer_wait++;

    if (edge_bits != 0u && n_offer_wait == edge_at) {
        sis_inputdbnc.edges = (uint8_t)(sis_inputdbnc.edges | edge_bits);
    }
    if (credit_at != 0 && n_offer_wait == credit_at) {
        sis_snd_timer = credit_to;
    }

    if (wait_budget > 0) {
        wait_budget--;
        if (wait_budget == 0) {
            sis_countdown.secs = -1;
        }
    }
}

void bios_stage_blit(struct bios_blit *stage, uint32_t entry,
                     uint32_t desc, uint16_t arg)
{
    tr('R');
    assert(entry == BIOS_BLIT_WORDS);
    note_req('R', desc, arg);
    stage->entry = entry;
    stage->desc = desc;
    stage->arg = arg;
    ++stage->n;
}

void sis_rom_118(uint32_t desc)
{
    tr('X');
    note_req('X', desc, 0);
}

void sis_glyph_print(int32_t value, int32_t flags, int32_t col, int32_t row,
                     int32_t width, int32_t mode)
{
    tr('g');
    if (n_glyph < GLYPH_MAX) {
        glyphs[n_glyph].value = value;
        glyphs[n_glyph].flags = flags;
        glyphs[n_glyph].col = col;
        glyphs[n_glyph].row = row;
        glyphs[n_glyph].width = width;
        glyphs[n_glyph].mode = mode;
    }
    n_glyph++;
}

void sis_print_string(const char *const *table, int32_t col, int32_t row,
                      int32_t mode)
{
    tr('P');
    assert(mode == 0x3400);
    (void)col;
    if (n_str < STR_MAX) {
        strs[n_str] = table;
        str_rows[n_str] = row;
    }
    n_str++;
}

int32_t bios_classify(const struct bios_state *s)
{
    tr('C');
    /* The slice the port built has to name the real cells: a field
     * pointing somewhere else would still answer, so this is where a
     * wrong address is caught. */
    assert(s->ctl == SIS_BIOS_HICTL_ADDR);
    assert(s->cred == SIS_BIOS_CREDITS_ADDR + 3u);
    assert(s->spare == SIS_BIOS_CREDITS_ADDR + 1u);
    assert(s->ticks == SIS_BIOS_TICKS_ADDR);
    assert(s->stamp == SIS_BIOS_STAMP_ADDR);
    assert(s->flags == SIS_BIOS_HIREC_ADDR + 7u);
    return price_answer;
}

static int32_t spend_asked;

int32_t bios_spend(const struct bios_state *s, int32_t n)
{
    tr('D');
    assert(s->ctl == SIS_BIOS_HICTL_ADDR);
    spend_asked = n;
    return spend_answer;
}

uint32_t bios_account(const struct bios_state *s, uint8_t newflags)
{
    tr('A');
    assert(s->stamp == SIS_BIOS_STAMP_ADDR);
    assert(newflags == 3u);
    n_account++;
    return s->stamp + 4u;
}

/* ---------------------------------------------------------------- */
/* The fixture.                                                      */

static void reset(void)
{
    memset(image, 0, sizeof image);
    sis_host_image = image;

    /* A NAMED CELL IS NOT IN THE IMAGE ON A HOST, so every one this
     * routine touches is cleared on its own. memset above reaches the
     * ones it reads through SIS_AT and none of these. */
    memset(sis_slots, 0, sizeof sis_slots);
    memset(&sis_countdown, 0, sizeof sis_countdown);
    memset(&sis_inputdbnc, 0, sizeof sis_inputdbnc);
    sis_row_request[0] = 0;
    sis_scroll_armed[0] = 0;
    sis_scroll_step[0] = 0;
    memset(sis_heartbeat, 0, sizeof sis_heartbeat);
    memset(sis_draw_frame, 0, sizeof sis_draw_frame);
    sis_draw_rec = NULL;
    memset(sis_drawn_frame, 0, sizeof sis_drawn_frame);
    sis_reccount[0] = 0;
    sis_score_request[0] = 0;
    sis_ram_398[0] = 0;
    sis_ram_3a4[0] = 0;
    sis_ram_3e0[0] = 0;
    sis_ram_3e0[1] = 0;
    sis_ram_75e[0] = 0;
    sis_planter_gate[0] = 0;
    sis_markarm[0] = 0;
    sis_markroll[0] = 0;
    sis_yscroll = 0;
    sis_yscroll_live = 0;
    sis_ram_45c = 0;
    sis_ram_760 = 0;
    sis_palcyc_phase = 0;
    sis_palcyc_pre = 0;
    sis_snd_delay = 0;
    sis_snd_once = 0;
    sis_snd_timer = 0;
    sis_frame_latch = 0;
    sis_camtotal = 0;
    sis_level = 0;
    sis_nslots = 1;
    sis_master = 0;
    memset(&sis_round_blits, 0, sizeof sis_round_blits);

    n_req = 0;
    n_glyph = 0;
    n_cue = 0;
    n_hold = 0;
    n_str = 0;
    n_trace = 0;
    n_wait = 0;
    n_offer_wait = 0;
    n_build = 0;
    n_setup = 0;
    memset(setup_mode, 0xFF, sizeof setup_mode);
    memset(setup_status, 0xFF, sizeof setup_status);
    n_upload = 0;
    n_seed = 0;
    n_pageflip = 0;
    n_clear16e8e = 0;
    n_283c2 = 0;
    n_account = 0;
    scroll_from = 0;
    scroll_to = 0;
    pal_level = -1;
    wait_budget = 0;
    rand_answer = 0;
    price_answer = 1;
    spend_answer = 0;
    spend_asked = -1;
    edge_at = 0;
    edge_bits = 0;
    credit_at = 0;
    credit_to = 0;

    /* NO ROM TABLE IS REACHED BY ADDRESS ANY MORE, so this function has
     * nothing left to stage. sis_roundhud and sis_roundbonus went to
     * src/textdesc.c, sis_roundcue, sis_bonusrow and sis_roundcol are
     * carried scalars, and sis_bonustab and its five rows were the last
     * of them.
     *
     * WHAT THE PROBES LOST IS A PLANTED VALUE AND NOT THEIR CLAIM. Each
     * one names the entry it expects the way the port reaches it, which
     * still pins WHICH table and WHICH index: point $10928 at
     * sis_roundbonus where it wants sis_roundhud, or at a neighboring
     * level, and the address stops matching; read bonus row 0 where the
     * option word asks for row 3 and the figure is 45 where 30 was
     * wanted. */
}

static int req_is(int at, char kind, uint32_t desc, uint16_t arg)
{
    return at < n_req && reqs[at].kind == kind && reqs[at].desc == desc
        && reqs[at].arg == arg;
}

/* Find the n-th request of a kind, or -1. */
static int req_find(char kind, uint32_t desc)
{
    int i;

    for (i = 0; i < n_req && i < REQ_MAX; i++) {
        if (reqs[i].kind == kind && reqs[i].desc == desc) {
            return i;
        }
    }
    return -1;
}

/* Two players, both alive, past level 1: the state the offer wants. */
static void two_players(int16_t level)
{
    sis_nslots = 2;
    sis_level = (uint16_t)level;
    sis_master = 0;
    sis_slots[0].status = 1;
    sis_slots[0].index = 0;
    sis_slots[1].status = 1;
    sis_slots[1].index = 1;
}

/* ---------------------------------------------------------------- */

int main(void)
{
    /* A: THE ATTRACT ROUND. One slot, level 0, master 1: the clears,
     * the scroll-in and the tail, and neither middle. */
    {
        reset();
        sis_master = 1;
        sis_level = 0;
        sis_nslots = 1;
        sis_slots[0].status = 1;
        sis_reccount[0] = 0x5A;
        sis_score_request[0] = 0x5A;
        sis_ram_45c = 0x5A5A;
        sis_snd_once = 0x5A;
        wr_be32(sis_draw_frame, 0xA5A5A5A5u);
        sis_camtotal = 0x1000;
        rand_answer = 0x1234;

        sis_round_start();

        assert(sis_reccount[0] == 0);
        assert(sis_ram_45c == 0);
        assert(sis_snd_once == 0);
        assert(sis_snd_delay == -1);
        assert(sis_palcyc_pre == -1);
        assert(sis_ram_75e[0] == 1);
        assert(rd_be32(sis_draw_frame) == 0);
        /* $10578: the queue head points at its own first byte. */
        assert(sis_dispq == sis_dispq_buf);
        /* $10AC0: sixty seconds flat, and no banner or offer. */
        assert(sis_slots[0].timer.secs == 0x3C);
        assert(req_find('R', SIS_OFF(&sis_roundbanner[0])) < 0);
        assert(n_glyph == 0);
        assert(n_str == 0);
        /* The tail ran: one live slot counted, the clock restarted. */
        assert(sis_ram_3e0[0] == 1);
        assert(sis_slots[0].timer.sixths == 5);
        assert(sis_ram_3a4[0] == 0xFF);
        assert(sis_markarm[0] == 1);
        assert(sis_markroll[0] == 0x34);
        assert(sis_heartbeat[0] == 1);
        /* master 1 is NOT level 0's scroll-in: that wants master != 1,
         * so the camera never moves and no step is taken. */
        assert(n_pageflip == 0);
        assert(sis_yscroll == 0);
        /* $105C4: level 0 takes the minus arm. */
        assert(scroll_from == 0x1000 - 0x19);
        assert(scroll_to == 0x1000);
        assert(n_seed == 0);
        assert(n_build == 2);
    }

    /* B: THE SCROLL-IN, 68 steps. Four pixels a frame down to -$20 and
     * two after it, which is 52 + 16 and lands exactly on zero. */
    {
        reset();
        sis_master = 0;
        sis_level = 0;
        sis_nslots = 1;
        sis_slots[0].status = 1;

        sis_round_start();

        assert(sis_yscroll == 0);
        assert(n_pageflip == 69);  /* 68 steps plus $10676's one flip */
        /* $10676 is handed the camera, which sits at -$F0. */
        assert(flips[0] == -0xF0);
        /* Then fifty-two fours down to -$20 and sixteen twos to zero:
         * step 52 is the last four and 53 the first two. */
        assert(flips[1] == 4);
        assert(flips[52] == 4);
        assert(flips[53] == 2);
        assert(flips[68] == 2);
        /* $1061A seeded both cells; only the loop's own cell moves. */
        assert((int16_t)sis_yscroll_live == -0xF0);
        /* Five waits outside the loop plus one a step. */
        assert(n_wait == 68 + 4);
        /* Level 0's cue is entry 0 and nothing else. */
        assert(n_cue == 1 && cues[0] == (int32_t)sis_roundcue[0]);
    }

    /* C: LEVEL 4 COMES IN FROM THE OTHER SIDE. */
    {
        reset();
        sis_master = 1;
        sis_level = 4;
        sis_camtotal = -0x400;
        sis_slots[0].status = 1;

        sis_round_start();

        assert(scroll_from == -0x400 + 0x19);
        assert(scroll_to == -0x400);
        /* Level 4 is not level 2, so no link seed. */
        assert(n_seed == 0);
        assert(pal_level == 4);
    }

    /* D: LEVEL 2 SEEDS THE LINKS. */
    {
        reset();
        sis_master = 1;
        sis_level = 2;
        sis_slots[0].status = 1;

        sis_round_start();

        assert(n_seed == 1);
    }

    /* E: THE PLAYER LABELS. Two per slot, and slot 1's pair only when
     * there are two slots. */
    {
        reset();
        sis_master = 1;
        sis_level = 0;
        sis_nslots = 1;
        sis_slots[0].status = 1;

        sis_round_start();

        assert(req_is(0, 'R', SIS_OFF(&sis_scorelabel[0]), 0x1C00));
        assert(req_is(1, 'R', SIS_OFF(&sis_scorelabel[1]), 0x2000));
        assert(req_find('R', SIS_OFF(&sis_scorelabel[2])) < 0);
        /* $106D0: one player is mask 1. */
        assert(sis_score_request[0] == 1);

        reset();
        sis_master = 1;
        two_players(0);

        sis_round_start();

        assert(req_is(2, 'R', SIS_OFF(&sis_scorelabel[2]), 0x1C00));
        assert(req_is(3, 'R', SIS_OFF(&sis_scorelabel[3]), 0x2400));
        /* Two players is mask 3. */
        assert(sis_score_request[0] == 3);
    }

    /* F: THE BANNER FORK AND THE TWO PER-LEVEL TABLES. Level 1 takes
     * the first chain and level 2 the second, and both pointer tables
     * are indexed by the level. */
    {
        reset();
        two_players(1);
        sis_slots[0].timer.secs = 7;
        sis_slots[1].timer.secs = 7;

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_roundbanner[0])) >= 0);
        assert(req_find('R', SIS_OFF(&sis_roundbanner[3])) < 0);
        assert(req_find('R', SIS_OFF(sis_roundhud[1])) >= 0);
        assert(req_find('R', SIS_OFF(sis_roundbonus[1])) >= 0);
        assert(reqs[req_find('R', SIS_OFF(sis_roundhud[1]))].arg
               == 0x3000);
        assert(reqs[req_find('R', SIS_OFF(sis_roundbonus[1]))].arg
               == 0x3400);
        /* Retired again on the way out, all three. */
        assert(req_find('X', SIS_OFF(&sis_roundbanner[0])) >= 0);
        assert(req_find('X', SIS_OFF(sis_roundhud[1])) >= 0);
        assert(req_find('X', SIS_OFF(sis_roundbonus[1])) >= 0);

        reset();
        two_players(2);

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_roundbanner[3])) >= 0);
        assert(req_find('R', SIS_OFF(&sis_roundbanner[0])) < 0);
        assert(req_find('R', SIS_OFF(sis_roundhud[2])) >= 0);
    }

    /* G: THE BONUS FIGURE IS TWO LOOKUPS DEEP, and the option word
     * picks the row. THE ROWS ARE CARRIED, so what this stages is the
     * option word and the level and the figure is Atari's: row 3's
     * level-2 entry is 30. Every assertion below names the entry, so a
     * port reading row 0 or level 0 is still caught - the five rows
     * differ past level 1. */
    {
        reset();
        two_players(2);
        sis_ram_3dc = 3;

        sis_round_start();

        /* The figure is printed before anything is counted down. */
        assert(n_glyph >= 1);
        assert(glyphs[0].value == sis_bonustab[3][2]);
        assert(glyphs[0].flags == 0);
        assert(glyphs[0].col == 0x1D);
        assert(glyphs[0].row == 9);
        assert(glyphs[0].width == 2);
        assert(glyphs[0].mode == 0x3400);

        /* $109D8: five at a time, and the last step overshoots. Thirty
         * takes six steps to 0, and 0 is not greater than 0. */
        assert(glyphs[1].value == sis_bonustab[3][2] - 5);
        assert(glyphs[6].value == 0);
        /* Both live slots get five seconds a step: six steps is 30. */
        assert(sis_slots[0].timer.secs == sis_bonustab[3][2]);
        assert(sis_slots[1].timer.secs == sis_bonustab[3][2]);
        /* $10A58 spends the rest of the second on the figure. */
        assert(holds[n_hold - 1] == 0x3C - sis_bonustab[3][2]);
    }

    /* G2: AND THE MASK IS THREE BITS WIDE. Option 3 above cannot say so:
     * 3 survives `& 7` and `& 3` alike, so a port masking with two bits
     * passes every assertion in G. Option 5 separates them, because
     * sis_bonusrow folds 5 back to row 2 while `5 & 3` would read row 1,
     * and those rows differ at level 2 (35 against 40). */
    {
        reset();
        two_players(2);
        sis_ram_3dc = 5;

        sis_round_start();

        assert(n_glyph >= 1);
        assert(glyphs[0].value == sis_bonustab[2][2]);
        assert(sis_slots[0].timer.secs == sis_bonustab[2][2]);
    }

    /* H: A DEAD SLOT IS NOT PAID. A status of 3 is what a continue
     * leaves and is not 1. */
    {
        reset();
        two_players(2);
        sis_ram_3dc = 0;
        sis_slots[1].status = 3;

        sis_round_start();

        /* Row 0's level-2 figure, which is 45 and pays exactly. */
        assert(sis_slots[0].timer.secs == sis_bonustab[0][2]);
        assert(sis_slots[1].timer.secs == 0);
    }

    /* I: THE PER-PLAYER AWARD. All three gates, the right panel and
     * bank, the right column, and five steps of one second. */
    {
        reset();
        two_players(3);
        sis_ram_3e0[0] = 2;
        sis_ram_3a4[0] = 1;
        sis_ram_3dc = 0;

        sis_round_start();

        /* Slot 1's panel at $2C00, and the countdown printed at that
         * slot's own column. */
        assert(req_is(4, 'R', SIS_OFF(&sis_contbonus[2]), 0x2C00));
        assert(glyphs[0].value == 5);
        assert(glyphs[0].col == 0x21);
        assert(glyphs[0].mode == 0x2C00);
        assert(glyphs[1].value == 4);
        assert(glyphs[5].value == 0);
        /* Five seconds to slot 1 alone, then the bonus on top of it. */
        assert(req_find('X', SIS_OFF(&sis_contbonus[2])) >= 0);
        assert(n_283c2 == 2);

        reset();
        two_players(3);
        sis_ram_3e0[0] = 2;
        sis_ram_3a4[0] = 0;
        sis_ram_3dc = 0;

        sis_round_start();

        assert(req_is(4, 'R', SIS_OFF(&sis_contbonus[0]), 0x2800));
        assert(glyphs[0].col == 0x0D);
        assert(glyphs[0].mode == 0x2800);

        /* The -1 index skips it outright. */
        reset();
        two_players(3);
        sis_ram_3e0[0] = 2;
        sis_ram_3a4[0] = 0xFF;
        sis_ram_3dc = 0;

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_contbonus[0])) < 0);
        assert(n_283c2 == 1);

        /* And so does a previous tail that counted only one slot. */
        reset();
        two_players(3);
        sis_ram_3e0[0] = 1;
        sis_ram_3a4[0] = 0;
        sis_ram_3dc = 0;

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_contbonus[0])) < 0);
    }

    /* J: THE CONTINUE OFFER'S THREE GATES, each shown to skip it on
     * its own. */
    {
        /* One slot. */
        reset();
        sis_level = 2;
        sis_nslots = 1;
        sis_ram_398[0] = 1;
        sis_slots[0].status = 0;

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_contframe[0])) < 0);

        /* The flag clear. */
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 0;

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_contframe[0])) < 0);

        /* Level 1 is not past the first race. */
        reset();
        two_players(1);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 1;

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_contframe[0])) < 0);

        /* Both slots alive: nobody to offer it to. */
        reset();
        two_players(2);
        sis_ram_398[0] = 1;

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_contframe[0])) < 0);
        assert(sis_ram_398[0] == 1);  /* and the flag is not consumed */
    }

    /* K: THE OFFER TIMES OUT. The clock reaches -1, nothing is bought,
     * and the losing cue goes out. */
    {
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_slots[0].timer.secs = 42;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 1;
        spend_answer = 0;
        wait_budget = 5;

        sis_round_start();

        /* $10B12 consumes the flag on the way in. */
        assert(sis_ram_398[0] == 0);
        assert(req_find('R', SIS_OFF(&sis_contframe[0])) >= 0);
        /* Slot 1's column is $12 and its heading is +$30. */
        assert(req_find('R', SIS_OFF(&sis_contmsg[4])) >= 0);
        /* THE SCORE SHOWN IS THE OTHER PLAYER'S, AND THE PAYOUT HAS
         * ALREADY RUN: 42 on the clock plus row 0's level-2 figure,
         * which is 45 and pays exactly. A figure of 42 here would mean
         * the offer was drawn before the payout. */
        assert(sis_slots[0].timer.secs == 42 + sis_bonustab[0][2]);
        assert(glyphs[n_glyph - 1].value == 42 + sis_bonustab[0][2]);
        assert(glyphs[n_glyph - 1].flags == 1);
        assert(glyphs[n_glyph - 1].col == 0x12 + 7);
        assert(glyphs[n_glyph - 1].row == 0x13);
        /* $10E9C clears the text rows and $10EF8 plays the loss. */
        assert(n_clear16e8e == 1);
        /* The loss, and then the tail's own level cue behind it. */
        assert(cues[n_cue - 2] == 0x62);
        assert(cues[n_cue - 1] == (int32_t)sis_roundcue[2]);
        /* Nothing affordable, so the opening jingle was the short one. */
        assert(cues[0] == 0x65);
        assert(n_account == 0);
        /* Nothing changed about the two slots. */
        assert(sis_slots[0].status == 1);
        assert(sis_slots[1].status == 0);
    }

    /* L: THE OFFER IS BOUGHT. The start edge, a spend that answers 1,
     * and the whole acceptance tail. */
    {
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_slots[0].timer.secs = 120;   /* over the cap */
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 2;
        spend_answer = 1;
        wait_budget = 40;
        edge_at = 3;
        edge_bits = 2;

        sis_round_start();

        /* $10B36 caps the figure at 99 and $10EBE hands it over. */
        assert(sis_slots[1].timer.secs == 99);
        assert(spend_asked == 2);
        assert(n_account == 1);
        assert(sis_slots[0].status == 3);
        assert(sis_slots[1].status == 3);
        /* $10EEA saw both records already continued, and the tail then
         * took mode 6 away again. */
        assert(setup_mode[0] == 6 && setup_mode[1] == 6);
        assert(setup_status[0] == 3 && setup_status[1] == 3);
        assert(sis_slots[0].mode == 0);
        assert(sis_slots[1].mode == 0);
        assert(n_setup == 2);   /* $1063E's and $10EEA's */
        /* The win cue, then the tail's own level cue. */
        assert(cues[n_cue - 2] == 0x63);
        /* $10E14 clears bit 1 before spending. */
        assert((sis_inputdbnc.edges & 2u) == 0u);
    }

    /* M: THE ABORT EDGE. Bit 0 ends the offer with nothing bought and
     * is cleared on the way out. */
    {
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 1;
        spend_answer = 1;    /* would buy, if it were ever asked */
        wait_budget = 40;
        edge_at = 2;
        edge_bits = 1;

        sis_round_start();

        assert(spend_asked == -1);
        assert(cues[n_cue - 2] == 0x62);
        assert((sis_inputdbnc.edges & 1u) == 0u);
        assert(sis_slots[0].status == 1);
    }

    /* N: A CHANGED CREDIT COUNT SPENDS WITHOUT THE BUTTON, which is
     * how a coin dropped during the offer buys it. */
    {
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 1;
        spend_answer = 1;
        wait_budget = 40;
        credit_at = 2;
        credit_to = 12;

        sis_round_start();

        assert(spend_asked == 1);
        assert(sis_slots[0].status == 3);
    }

    /* O: THE HALF-PRICE OPTION rounds UP: a price of 3 costs 2. */
    {
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0x1000;
        price_answer = 3;
        spend_answer = 1;
        wait_budget = 40;
        edge_at = 2;
        edge_bits = 2;

        sis_round_start();

        assert(spend_asked == 2);

        /* And the other three settings of those two bits do not. */
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0x3000;
        price_answer = 3;
        spend_answer = 1;
        wait_budget = 40;
        edge_at = 2;
        edge_bits = 2;

        sis_round_start();

        assert(spend_asked == 3);
    }

    /* P: THE MESSAGE FORK. The credit count decides which of the three
     * lines the tick swaps in, and $10DD0's counter decides when. */
    {
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 1;
        spend_answer = 0;
        sis_snd_timer = 12;       /* one whole credit: affordable */
        wait_budget = 3;

        sis_round_start();

        /* The tick starts at $27 and reaches $28 on the first wait,
         * so the plain line goes up at once. Slot 1's is +$0C. */
        assert(req_find('R', SIS_OFF(&sis_contmsg[1])) >= 0);
        assert(reqs[req_find('R', SIS_OFF(&sis_contmsg[1]))].arg == 0x3000);

        /* One unit short takes the second line. */
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 1;
        spend_answer = 0;
        sis_snd_timer = 0;
        wait_budget = 3;

        sis_round_start();

        /* 0 * 1 / 12 - 1 is -1 exactly: the one-unit line, +$24. */
        assert(req_find('R', SIS_OFF(&sis_contmsg[3])) >= 0);
        assert(req_find('R', SIS_OFF(&sis_contmsg[1])) < 0);

        /* More than one short takes the third. */
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 4;
        spend_answer = 0;
        sis_snd_timer = 0;
        wait_budget = 3;

        sis_round_start();

        /* 0 * 4 / 12 - 4 is -4: the many-units line, +$6C. */
        assert(req_find('R', SIS_OFF(&sis_contmsg[9])) >= 0);
    }

    /* Q: FREE PLAY TAKES THE AFFORDABLE ARM however short the count,
     * which is the `|| credits == -1` half of the test. */
    {
        reset();
        two_players(2);
        sis_slots[1].status = 0;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 4;
        spend_answer = 0;
        sis_snd_timer = -1;
        wait_budget = 3;

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_contmsg[1])) >= 0);
        assert(cues[0] == 0x67);
    }

    /* R: SLOT 0 GETS THE OTHER COLUMN AND THE OTHER FIVE MESSAGES. */
    {
        reset();
        two_players(2);
        sis_slots[0].status = 0;
        sis_slots[1].timer.secs = 55;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 1;
        spend_answer = 0;
        wait_budget = 3;

        sis_round_start();

        assert(req_find('R', SIS_OFF(&sis_contmsg[5])) >= 0);
        assert(req_find('R', SIS_OFF(&sis_contmsg[4])) < 0);
        assert(glyphs[n_glyph - 1].col == 0x06 + 7);
        /* 55 on slot 1's clock and row 0's level-2 figure on top. That
         * sum is 100 and $10B36's cap takes it to 99; the first line
         * is what says so, and fails if the figure is ever transcribed
         * low enough to clear the cap. Case L is where the cap is the
         * point - here it is only what the sum reaches. */
        assert(55 + sis_bonustab[0][2] > 99);
        assert(glyphs[n_glyph - 1].value == 99);
        /* $10BA8's nine lines, the blank standing in five times: rows
         * $0B through $15 less row $0C, which carries the heading
         * descriptor rather than a string, and less row $0E, which
         * carries nothing at all. */
        assert(n_str == 9);
        assert(strs[0] == &sis_contstr[0] && str_rows[0] == 0x0B);
        assert(strs[1] == &sis_contstr[0] && str_rows[1] == 0x0D);
        assert(strs[2] == &sis_contstr[1] && str_rows[2] == 0x0F);
        assert(strs[3] == &sis_contstr[2] && str_rows[3] == 0x10);
        assert(strs[4] == &sis_contstr[3] && str_rows[4] == 0x11);
        assert(strs[5] == &sis_contstr[0] && str_rows[5] == 0x12);
        assert(strs[6] == &sis_contstr[0] && str_rows[6] == 0x13);
        assert(strs[7] == &sis_contstr[4] && str_rows[7] == 0x14);
        assert(strs[8] == &sis_contstr[0] && str_rows[8] == 0x15);
    }

    /* S: THE INDEX BYTE AND NOT THE SLOT NUMBER picks the mate. A
     * record sitting in slot 0 with an index of 1 takes slot 0's own
     * clock as the figure, which is what `1 - index` says. */
    {
        reset();
        two_players(2);
        sis_slots[0].status = 0;
        sis_slots[0].index = 1;
        sis_slots[0].timer.secs = 31;
        sis_slots[1].timer.secs = 77;
        sis_ram_398[0] = 1;
        sis_ram_3dc = 0;
        price_answer = 1;
        spend_answer = 0;
        wait_budget = 3;

        sis_round_start();

        assert(glyphs[n_glyph - 1].value == 31);
        /* And the index decides the column too. */
        assert(glyphs[n_glyph - 1].col == 0x12 + 7);
    }

    /* T: THE TAIL'S LEVEL GATES. */
    {
        reset();
        sis_master = 1;
        sis_level = 3;
        sis_slots[0].status = 1;
        sis_slots[0].mode = 9;
        sis_slots[0].vel_x.all = 0x11223344u;
        sis_slots[0].vel_y.all = 0x55667788u;

        sis_round_start();

        assert(sis_slots[0].mode == 0);
        assert(sis_slots[0].vel_x.all == 0);
        assert(sis_slots[0].vel_y.all == 0);
        /* $10F0E's cue, then $10F8A's level-3 one. */
        assert(n_cue == 2);
        assert(cues[0] == (int32_t)sis_roundcue[3]);
        assert(cues[1] == 0x43);
        assert(sis_palcyc_pre == -1);

        reset();
        sis_master = 1;
        sis_level = 5;
        sis_slots[0].status = 1;

        sis_round_start();

        assert(cues[0] == (int32_t)sis_roundcue[5]);
        assert(n_cue == 1);
        assert(sis_palcyc_pre == 0);
    }

    /* U: A DEAD SLOT IS NOT RESET BUT IS STILL REDRAWN, and the live
     * count is what the next round's award gate reads. */
    {
        reset();
        sis_master = 1;
        two_players(1);
        sis_slots[1].status = 0;
        sis_slots[1].mode = 9;
        sis_slots[1].vel_x.all = 0xDEADBEEFu;

        sis_round_start();

        assert(sis_ram_3e0[0] == 1);
        assert(sis_slots[1].mode == 9);
        assert(sis_slots[1].vel_x.all == 0xDEADBEEFu);
        assert(sis_slots[1].timer.sixths == 0);
        assert(sis_slots[0].timer.sixths == 5);
    }

    (void)logs();
    printf("test_round: ok\n");
    return 0;
}
