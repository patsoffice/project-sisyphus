/* test_boot.c - $1464A's branch structure and its two banners, on the
 * host.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THIS ADDS OVER tests/phosphor/diff_1464a.rhai, which covers the
 * same four paths on both images: that script steps OVER every callee,
 * so it never sees $100E0 arm sis_snd_disable at 300 again, and the
 * sound-board wait's re-arm is the whole finding of the routine. Group
 * E below lets the real sis_boot_screen run and counts the passes.
 *
 * Everything else here is cheaper coverage of what the board already
 * proves, run under UBSan and ASan, plus a call LOG the differential
 * cannot build: a break proves a callee was entered at a point, and the
 * log proves nothing else was entered between two of them.
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "boot.h"

#include "bios.h"
#include "membus.h"
#include "memmap.h"
#include "pace.h"
#include "palette.h"
#include "recmap.h"
#include "romcall.h"
#include "score.h"
#include "setup.h"
#include "sndcue.h"
#include "sysctl.h"
#include "text.h"
#include "textdesc.h"

/* THE ADDRESS SPACE, AND IT REACHES THE HARDWARE, which no other host
 * test here needs: $1464A writes the two scroll mirrors at $800000 and
 * $820000 itself, so an image sized to work RAM faults on the third
 * line of the routine. $880000 is the watchdog, stubbed below, and the
 * image covers it anyway so that unstubbing it does not fault.
 *
 * Only work RAM is sentinelled, because that is the part a store has to
 * be visible against; the hardware words are seeded one at a time in
 * reset() for the same reason, since a region left at zero would agree
 * with a store that never happened. */
#define WORK_LEN 0x402000u
#define IMAGE_LEN 0x880002u
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* THE CALL LOG. One letter per callee, in the order they were entered,
 * which is what lets a vector say "and nothing else ran in between". */
enum {
    L_UNMASK = 'u',
    L_FREE = 'f',
    L_PAL = 'p',
    L_TEXT = 't',
    L_WAIT = 'w',
    L_HOLD = 'h',
    L_CLEAR = 'c',
    L_SCORES = 's',
    L_CUE = 'q',
    L_WDOG = 'd'
};

static char log_buf[128];
static unsigned int n_log;

static void logged(int c)
{
    if (n_log < sizeof log_buf - 1u) {
        log_buf[n_log] = (char)c;
    }
    ++n_log;
}

/* WHAT THE FRAME WAIT DOES TO THE STATE IT IS WAITING ON, which a stub
 * has to supply because on the board it is the VBLANK handler's. Each
 * group sets these: `wait_edges` is ORed into sis_inputdbnc.edges and
 * `wait_secs` is stored into the countdown, both after the log, so a
 * vector can end either drain on whichever condition it is about.
 * `wait_clears_snd` zeroes sis_snd_disable, which is what a live sound
 * board answering looks like. */
static uint8_t wait_edges;
static int16_t wait_secs;
static int wait_clears_snd;
static unsigned int wait_after;
static unsigned int n_wait;

void sis_frame_wait(void)
{
    logged(L_WAIT);
    ++n_wait;
    if (n_wait >= wait_after) {
        sis_inputdbnc.edges = (uint8_t)(sis_inputdbnc.edges | wait_edges);
        if (wait_secs != 0) {
            sis_countdown.secs = wait_secs;
        }
        if (wait_clears_snd) {
            sis_snd_disable = 0;
        }
    }
}

static int32_t hold_frames;

void sis_frame_hold(int32_t frames)
{
    logged(L_HOLD);
    hold_frames = frames;
}

void sis_irq_unmask(void) { logged(L_UNMASK); }
void sis_records_free(void) { logged(L_FREE); }
void sis_text_init(void) { logged(L_TEXT); }
void sis_palette_clear(void) { logged(L_CLEAR); }
void sis_watchdog_pet(void) { logged(L_WDOG); }

static int16_t pal_level;

void sis_lvlpal_load(int16_t level)
{
    logged(L_PAL);
    pal_level = level;
}

static int32_t scores_rank[4];
static unsigned int n_scores;

void sis_scores_default(int32_t rank)
{
    logged(L_SCORES);
    if (n_scores < 4u) {
        scores_rank[n_scores] = rank;
    }
    ++n_scores;
}

static int32_t cue_arg;

int32_t sis_sound_request(int32_t cue)
{
    logged(L_CUE);
    cue_arg = cue;
    return 0;
}

/* THE THREE BIOS THUNKS. $1A8 answers a counter, and the two answers
 * this routine reads drive real branches, so a vector supplies them by
 * index rather than by call order: asking for the wrong counter is then
 * a visible mistake rather than a silent reordering. */
static int32_t counter_answer[16];
static int32_t counter_asked[4];
static unsigned int n_counter;

int32_t sis_rom_1a8(int32_t n)
{
    if (n_counter < 4u) {
        counter_asked[n_counter] = n;
    }
    ++n_counter;
    return (n >= 0 && n < 16) ? counter_answer[n] : -1;
}

static int32_t wrote_counter[2];
static unsigned int n_wrote;

void sis_rom_1c0(int32_t n, int32_t value)
{
    if (n_wrote < 2u) {
        wrote_counter[0] = n;
        wrote_counter[1] = value;
    }
    ++n_wrote;
}

static int32_t insert_rank;
static uint32_t insert_rec;
static unsigned int n_insert;

void sis_rom_1b4(int32_t rank, uint32_t rec)
{
    insert_rank = rank;
    insert_rec = rec;
    ++n_insert;
}

/* THE HIGH SCORE UNPACK IS THE REAL MODEL, not a stub, because bios.c's
 * host arm for $41C8 is already written and $1464A's reading of it is
 * the thing under test: both checks unpack into the SAME buffer, so
 * what the second `tst.l` sees depends on the first having been
 * overwritten. A stub answering two different addresses would hide
 * exactly that. The score table is five bytes an entry starting 30 past
 * the control long, which is what bios.c reads.
 *
 * COUNTING THE CALLS IS NOT NEEDED TO SEE THE EXCLUSIVITY. With both
 * entries blank, an exclusive pair defaults rank 0 and stops, so
 * n_scores is 1; a sequential pair defaults both and it is 2. */
/* THE OPERATOR BLOCK THE BIOS CHASES, as an object of the fixture's
 * own rather than a slice of the image at an invented address.
 * sis_bios_hictl is a pointer cell, so the block can simply be a
 * block: nothing here has to agree with a number. */
static uint8_t hiblock[0x80];

static void stage_score(int rank, uint32_t value)
{
    /* $41FE through $4220: five bytes to an entry, the table starting
     * 30 in, and the score is three bytes most significant first. */
    uint8_t *e = hiblock + 30u + (size_t)(unsigned int)rank * 5u;

    e[0] = (uint8_t)(value >> 16);
    e[1] = (uint8_t)(value >> 8);
    e[2] = (uint8_t)value;
}

/* The state the body reads, staged from one place so each group says
 * only what it is about. A sentinel in every cell the routine writes,
 * so a store that stopped happening is visible rather than agreeing
 * with a cleared image. */
static void reset(int8_t fault, uint16_t snd)
{
    unsigned int i;

    sis_host_image = image;
    memset(image, 0x5A, WORK_LEN);
    at_put16(SIS_VREG_XSCROLL_ADDR, 0x5A5Au);
    at_put16(SIS_VREG_YSCROLL_ADDR, 0x5A5Au);
    memset(sis_blitslot, 0, sizeof sis_blitslot);
    memset(sis_blitflag, 0, sizeof sis_blitflag);
    memset(sis_blitdest, 0, sizeof sis_blitdest);
    memset(sis_blitattr, 0, sizeof sis_blitattr);
    memset(sis_blitzero, 0, sizeof sis_blitzero);
    memset(sis_blitlive, 0, sizeof sis_blitlive);

    /* A NAMED CELL IS NOT IN THE IMAGE ON A HOST, which is the whole
     * reason this block exists beside the memset above. build/memmap.c
     * gives every RAM cell real storage of its own, so SIS_AT and the
     * name reach DIFFERENT bytes here where on the board they are the
     * same: sentinelling the image alone left the scroll bytes at a BSS zero
     * and an assertion against $5A failing for the right reason.
     *
     * EVERY CELL THIS BLOCK SENTINELS IS REACHED BY NAME. sis_dispq and
     * sis_ram_3dc used to be the two exceptions, reached by address
     * because their neighbors in src/palette.c and src/attractseq.c were;
     * both are typed variables now and sentinelled here like the rest. */
    memset(&sis_slots[0], 0x5A, sizeof sis_slots);
    memset(&sis_marbrec[0], 0x5A, sizeof sis_marbrec);
    memset(&sis_countdown, 0x5A, sizeof sis_countdown);
    memset(&sis_inputdbnc, 0x5A, sizeof sis_inputdbnc);
    memset(sis_row_request, 0x5A, sizeof sis_row_request);
    memset(sis_scroll_armed, 0x5A, sizeof sis_scroll_armed);
    memset(sis_scroll_step, 0x5A, sizeof sis_scroll_step);
    memset(sis_heartbeat, 0x5A, sizeof sis_heartbeat);
    sis_ram_3dc = 0x5A5Au;
    sis_yscroll = 0x5A5Au;
    sis_yscroll_live = 0x5A5Au;
    sis_nslots = 0x5A5Au;
    sis_score_request[0] = 0x5Au;
    sis_ram_45c = 0x5A5A;
    sis_attract_count[0] = 0x5Au;
    sis_palcyc_phase = 0x5A;
    sis_palcyc_pre = 0x5A;
    sis_ram_3b2[0] = 0x5Au;
    sis_ram_3b4[0] = 0x5Au;
    sis_snd_state = 0x5Au;
    sis_snd_timer = 0x5A5A;
    sis_attract_jingle[0] = 0x5Au;
    sis_coinmode = 0x5A5A;
    memset(&sis_bios_hirec, 0x5A, sizeof sis_bios_hirec);
    memset(&sis_boot_blits, 0, sizeof sis_boot_blits);
    memset(&sis_boot_vmode, 0, sizeof sis_boot_vmode);

    n_log = 0;
    memset(log_buf, 0, sizeof log_buf);
    wait_edges = 0;
    wait_secs = 0;
    wait_clears_snd = 0;
    wait_after = 0;
    n_wait = 0;
    hold_frames = -1;
    pal_level = -1;
    n_scores = 0;
    n_counter = 0;
    n_wrote = 0;
    n_insert = 0;
    cue_arg = -1;
    for (i = 0; i < 16u; i++) {
        counter_answer[i] = 0;
    }

    sis_faultcode = fault;
    sis_snd_disable = snd;
    sis_master = 0x5A5A;
    /* Both high-score entries blank, which is the live board's state
     * and the path that reaches sis_scores_default(0). */
    memset(hiblock, 0, sizeof hiblock);
    sis_bios_hictl = hiblock;
}

static const char *logs(void)
{
    log_buf[n_log < sizeof log_buf - 1u ? n_log : sizeof log_buf - 1u] = 0;
    return log_buf;
}

int main(void)
{
    /* ---- A: the live path, which is the only one the board runs ---- */
    {
        /* A0: sis_faultcode of -1 skips the whole fault block, and
         * sis_snd_disable of zero skips the sound-board wait, so what
         * runs is the prologue, the text init, the 60-frame hold, the
         * two counter reads and the high-score check. */
        reset(-1, 0);
        sis_boot_init();
        assert(strcmp(logs(), "ddufthsq") == 0);
        assert(hold_frames == 0x3C);
        assert(cue_arg == 0x61);
        /* THREE FRAME BUMPS ON EVERY PATH: $14768, $1488E between the
         * two counter reads, and $14920. */
        assert(sis_heartbeat[0] == 0x5Du);
        assert(sis_heartbeat[1] == 0x5Au);

        /* A1: the prologue's cells, each seeded $5A by reset(). The two
         * scroll registers are HARDWARE, $800000 and $820000, which is
         * why they are reached through the membus and the cells around
         * them are not: there is no C object behind a register. */
        assert(sis_yscroll == 0u);
        assert(sis_yscroll_live == 0u);
        assert(at_u16(SIS_VREG_XSCROLL_ADDR) == 0u);
        assert(at_u16(SIS_VREG_YSCROLL_ADDR) == 0u);
        assert(sis_nslots == 1u);
        assert(sis_score_request[0] == 0u);
        assert(sis_ram_45c == 0);
        assert(sis_attract_count[0] == 0u);
        assert(sis_ram_3b2[0] == 0u);
        assert(sis_ram_3b4[0] == 0u);
        assert(sis_attract_jingle[0] == 0u);
        assert(sis_row_request[0] == 0u);
        assert(sis_scroll_armed[0] == 0u);
        assert(sis_scroll_step[0] == 0u);
        /* $400007, $400009 AND $40000B ARE STILL NOT WRITTEN, and that
         * is still worth checking: the ROM stores three BYTES here, not
         * words. It cannot be checked HERE any more. While these three
         * were one six-byte cell the odd bytes had host storage and
         * three asserts covered them; split, they belong to no object a
         * host test can name. routines.rhai's sis_boot_init row carries
         * it instead, comparing six bytes from sis_row_request on the
         * board, where the three are contiguous. */

        /* A2: the three stop bytes, and sis_countdown keeps the $FF
         * because $147C2's clear is inside the fault block. */
        assert(sis_countdown.sixths == -1);
        assert(sis_palcyc_phase == 0);
        assert(sis_palcyc_pre == -1);
        assert(sis_inputdbnc.prev == 0xFFu);
        assert(sis_inputdbnc.state == 0xFFu);
        assert(sis_inputdbnc.edges == 0u);
        /* The odd halves of the fold are not touched. */
        assert(sis_inputdbnc.odd_1 == 0x5Au);
        assert(sis_inputdbnc.odd_3 == 0x5Au);
        assert(sis_inputdbnc.odd_5 == 0x5Au);

        /* A3: the sound pair, written from one value. */
        assert(sis_snd_state == 0u);
        assert(sis_snd_timer == 0);

        /* A4: the queue cursor points at the first queued byte. */
        assert(sis_dispq == sis_dispq_buf);

        /* A5: the master word is NOT cleared on this path. $1477E is
         * inside the block the negative code skips. */
        assert(sis_master == 0x5A5A);
    }

    /* ---- B: the two-record pass ------------------------------------ */
    {
        reset(-1, 0);
        sis_boot_init();

        assert(sis_slots[0].status == 0u);
        assert(sis_slots[1].status == 0u);
        assert(sis_slots[0].timer.sixths == -1);
        assert(sis_slots[1].timer.sixths == -1);
        assert(sis_slots[0].pulse_slow == 0xFFu);
        assert(sis_slots[0].pulse_fast == 0xFFu);
        assert(sis_slots[1].pulse_slow == 0xFFu);
        assert(sis_slots[1].pulse_fast == 0xFFu);
        /* "AAA", three bytes high to low, and the fourth left alone. */
        assert(sis_slots[0].initials[0] == 0x41u);
        assert(sis_slots[0].initials[1] == 0x41u);
        assert(sis_slots[0].initials[2] == 0x41u);
        assert(sis_slots[0].initials[3] == 0x5Au);
        assert(sis_slots[1].initials[2] == 0x41u);
        assert(sis_slots[1].initials[3] == 0x5Au);
        assert(sis_marbrec[0].status == 0u);
        assert(sis_marbrec[1].status == 0u);

        /* THE REST OF EACH RECORD IS UNTOUCHED, which is what says the
         * pass reaches seven fields and not a span. */
        assert(sis_slots[0].score == 0x5A5A5A5Au);
        assert(sis_slots[1].score == 0x5A5A5A5Au);
        assert(sis_marbrec[0].mode == 0x5Au);
        assert(sis_marbrec[1].mode == 0x5Au);

        /* TWO OF EACH AND NOT THREE is NOT checked here, and saying so
         * is better than an assertion that cannot mean anything: both
         * arrays hold exactly two records on the host, so a third
         * subscript is out of bounds rather than a readable sentinel.
         * ASan catches the overrun if the bound ever grows, and
         * diff_1464a stages $5A where a third record would be on the
         * board, which is where the bound is actually pinned. */

        /* The watchdog is kicked TWICE, once either side of the pass. */
        assert(log_buf[0] == L_WDOG);
        assert(log_buf[1] == L_WDOG);
    }

    /* ---- C: a fault code of zero puts the banner up ----------------- */
    {
        /* The drain ends on a start button, which is what wait_edges
         * stands in for. The order is the ROM's: palette, text, the
         * registration, then the wait, then the clear and the shared
         * text init that follows the block. */
        reset(0, 0);
        wait_edges = 1u;
        sis_boot_init();
        assert(strcmp(logs(), "ddufptwcthsq") == 0);
        assert(sis_master == 0);
        assert(pal_level == 0);
        assert(sis_boot_blits.n == 1u);
        assert(sis_boot_blits.desc == SIS_OFF(&sis_faultdesc[0]));
        assert(sis_boot_blits.arg == 0x3400u);
        /* $147BA arms the countdown and clears both prescalers, so the
         * $FF the prologue put in `sixths` is gone again. */
        assert(sis_countdown.secs == 0x1E);
        assert(sis_countdown.tenths == 0);
        assert(sis_countdown.sixths == 0);
    }

    /* ---- D: the same block ended by the countdown instead ----------- */
    {
        /* $147D8 compares the seconds word against -1, so the clock
         * running out is the other way out of the drain. Two waits:
         * the first leaves the state alone and the second lands it. */
        reset(0, 0);
        wait_secs = -1;
        wait_after = 2u;
        sis_boot_init();
        assert(strcmp(logs(), "ddufptwwcthsq") == 0);
        assert(sis_countdown.secs == -1);
    }

    /* ---- E: a POSITIVE fault code, the bug the board caught --------- */
    {
        /* $147EA's bne gates the deregistration and NOTHING else: it
         * jumps to $147FA, the palette clear, so that call is made on
         * every path through the block. A port that gated both passed
         * every other vector in diff_1464a and failed only this one.
         *
         * No text init and no registration either, because $14794
         * skipped them, so the log is palette-wait-clear with the
         * shared text init after it. */
        reset(1, 0);
        wait_edges = 2u;
        sis_boot_init();
        assert(strcmp(logs(), "ddufpwcthsq") == 0);
        assert(sis_master == 0);
        assert(sis_boot_blits.n == 0u);

        /* THE OTHER START BUTTON. $147D2 masks the edge byte with 3,
         * and this group ends the drain on bit 1 where group C ends it
         * on bit 0, so neither bit alone satisfies both. */
        assert(sis_inputdbnc.edges == 2u);
    }

    /* ---- F: the sound-board wait, and the re-arm ------------------- */
    {
        /* THE ONE THING NO BOARD SCRIPT HERE CAN SEE. diff_1464a steps
         * over $100E0, so it never watches the cell go back to 300.
         * Here sis_boot_screen is the real one: start at 1, and the
         * loop's own decrement lands on zero, calls it, and the arm
         * puts 300 back, so the loop goes round again instead of
         * ending. The wait is what finally clears the cell, which is
         * the sound board answering.
         *
         * The slice has to be staged for the real $100E0, because
         * bios_vmode writes the mode byte into it. */
        reset(-1, 1);
        wait_clears_snd = 1;
        wait_after = 4u;
        sis_boot_init();

        /* FOUR WAITS FROM A COUNT OF ONE, and that is the re-arm. Pass
         * one decrements 1 to 0, which reaches $100E0 rather than the
         * exit and puts 300 back; passes two and three take it to 298;
         * the fourth is where this stub lets the sound board answer.
         * Without the re-arm the loop would have ended after ONE wait,
         * so the log is the assertion. */
        assert(strcmp(logs(), "ddufthpwwwwcsq") == 0);
        assert(n_wait == 4u);
        assert(sis_snd_disable == 0u);
        assert(sis_boot_vmode.n == 1u);

        /* The 6502 banner, registered against the right descriptor, and
         * the level palette loaded before it as $14816 has it. */
        assert(sis_boot_blits.n == 1u);
        assert(sis_boot_blits.desc == SIS_OFF(&sis_sndfaildesc[0]));
        assert(sis_boot_blits.arg == 0x3400u);
        assert(pal_level == 0);

        /* AND NO TEXT INIT INSIDE THIS BLOCK. The fault block calls
         * $28580 before its registration and this one does not; the
         * single 't' in the log above is the shared one at $14800. */
        assert(strchr(logs(), L_TEXT) == strrchr(logs(), L_TEXT));
    }

    /* ---- G: the credit counter and its $E0 boundary ----------------- */
    {
        /* G0: under $E0, the answer keeps only its low two bits and the
         * sound timer is left at the cleared zero. */
        reset(-1, 0);
        counter_answer[0x0B] = 0xDF;
        sis_boot_init();
        assert(counter_asked[0] == 0x0B);
        assert(counter_asked[1] == 0x0C);
        assert(sis_coinmode == 3);
        assert(sis_snd_timer == 0);

        /* G1: $E0 exactly is NOT under it, so free play. */
        reset(-1, 0);
        counter_answer[0x0B] = 0xE0;
        sis_boot_init();
        assert(sis_coinmode == -1);
        assert(sis_snd_timer == -1);

        /* G2: the mask is to a BYTE first, so a wide answer loses its
         * high half before the compare ever sees it.
         *
         * $0100 IS THE INPUT THAT SHOWS IT and $FF02 is not, which this
         * group answered first and which proves nothing: $FF02 is
         * negative as a word, so it takes the same low road a byte
         * mask does, and the `& 3` erases the high half either way.
         * Widening the mask to $FFFF passed. At $0100 a byte mask
         * leaves 0 and a word mask leaves 256, which is over $E0 and
         * comes out as free play instead. */
        reset(-1, 0);
        counter_answer[0x0B] = 0x0100;
        sis_boot_init();
        assert(sis_coinmode == 0);
        assert(sis_snd_timer == 0);

        /* G3: and the negative-looking word still reaches the low road,
         * which is the half $FF02 does say. */
        reset(-1, 0);
        counter_answer[0x0B] = 0xFF02;
        sis_boot_init();
        assert(sis_coinmode == 2);
        assert(sis_snd_timer == 0);
    }

    /* ---- H: the option counter and its high bit --------------------- */
    {
        /* H0: bit 15 clear leaves the word alone and makes neither
         * staged call. */
        reset(-1, 0);
        counter_answer[0x0C] = 0x6002;
        sis_boot_init();
        assert(sis_ram_3dc == 0x6002u);
        assert(n_wrote == 0u);
        assert(n_insert == 0u);

        /* H1: bit 15 set strips that bit, writes the counter back and
         * inserts a blank record at rank 0. */
        reset(-1, 0);
        counter_answer[0x0C] = 0x8123;
        sis_boot_init();
        assert(sis_ram_3dc == 0x0123u);
        assert(n_wrote == 1u);
        assert(wrote_counter[0] == 0x0C);
        assert(wrote_counter[1] == 0x0123);
        assert(n_insert == 1u);
        assert(insert_rank == 0);
        /* THE RECORD ADDRESS IS DELIBERATELY NOT ASSERTED. It is the
         * frame's own, and SIS_OFF of a stack pointer on a host is one
         * unrelated pointer minus another, so any value it could be
         * compared against would be made up. The call COUNT and the
         * rank are what this group can say; diff_1464a reads the
         * pointer on the board, where it means something. */
    }

    /* ---- I: the two high-score checks are EXCLUSIVE ----------------- */
    {
        /* I0: a blank rank 0 is defaulted and rank 4 is never asked
         * about, which is $14900's BRA. */
        reset(-1, 0);
        sis_boot_init();
        assert(n_scores == 1u);
        assert(scores_rank[0] == 0);

        /* I1: an occupied rank 0 leads to the rank-4 look, and a blank
         * rank 4 is defaulted. This is also what says the second check
         * re-unpacks rather than re-reading the first answer: the
         * buffer held a non-zero score and now reads blank. */
        reset(-1, 0);
        stage_score(0, 0x111111u);
        sis_boot_init();
        assert(n_scores == 1u);
        assert(scores_rank[0] == 4);
        assert(sis_bios_hirec.score == 0u);

        /* I2: both occupied, so nothing is defaulted at all. */
        reset(-1, 0);
        stage_score(0, 0x111111u);
        stage_score(4, 0x222222u);
        sis_boot_init();
        assert(n_scores == 0u);
        assert(sis_bios_hirec.score == 0x222222u);
        assert(cue_arg == 0x61);
    }

    printf("test_boot: ok\n");
    return 0;
}
