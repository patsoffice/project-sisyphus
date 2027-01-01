/* test_gamestate.c - $1101E's seven arms, on the host.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "gamestate.h"
#include "initials.h"

/* THE HEADERS ARE HERE FOR THE STUBS, not for the port: each stub below
 * replaces a real function, and -Wmissing-prototypes wants the genuine
 * declaration in scope so a stub whose signature has drifted from the
 * routine it stands in for fails to build rather than silently taking
 * different arguments. */
#include "attractseq.h"
#include "biosabi.h"
#include "blank.h"
#include "coinage.h"
#include "credits.h"
#include "display_alpha.h"
#include "display_mob.h"
#include "display_tiles.h"
#include "membus.h"
#include "memmap.h"
#include "pace.h"
#include "palette.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "round.h"
#include "roundover.h"
#include "score.h"
#include "gameover.h" /* sis_final_tally, stubbed below */
#include "setup.h"
#include "sndcue.h"
#include "text.h"

#define IMAGE_LEN 0x402000
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* EVERY CALLEE IS COUNTED RATHER THAN RUN, because what this routine
 * owns is which ones it calls, in what order, with what arguments. The
 * board differential pins the same thing by stepping over each call;
 * this reaches the two arms attract never enters and the argument
 * arithmetic no board vector can stage. */
#define MAXLOG 32
static const char *log_name[MAXLOG];
static int32_t log_arg[MAXLOG];
static int n_log;

static void note(const char *name, int32_t arg)
{
    if (n_log < MAXLOG) {
        log_name[n_log] = name;
        log_arg[n_log] = arg;
    }
    ++n_log;
}

void sis_frame_drive(void) { note("drive", 0); }
int32_t sis_sound_request(int32_t cue)
{
    note("cue", cue);
    return 0;
}

void sis_screen_blank(void) { note("blank", 0); }
void sis_game_start(void) { note("start", 0); }
void sis_level_enter(void) { note("enter", 0); }
void sis_credits_page(void) { note("credits", 0); }
void sis_coin_line(void) { note("coin", 0); }
void sis_attract_step(void) { note("attract", 0); }
void sis_frame_wait(void) { note("wait", 0); }
void sis_lvlpal_load(int16_t level) { note("lvlpal", level); }
void sis_288f8(void) { note("cue3", 0); }
void sis_15884(void) { note("snd884", 0); }
void sis_bonus_show(void) { note("bonus", 0); }
/* $18A88 was an inline romcall.h thunk here and needed no symbol; it
 * is sis_final_tally in src/score.c now, so the link wants one. */
void sis_final_tally(void) { note("tally", 0); }
void sis_palette_clear(void) { note("palclr", 0); }
void sis_text_init(void) { note("text", 0); }
void sis_alpha_clear(int32_t row) { note("alpha", row); }
void sis_mob_reset(void) { note("mob", 0); }
void sis_tiles_clear(void) { note("tiles", 0); }
void sis_frame_hold(int32_t frames) { note("hold", frames); }
void sis_round_start(void) { note("r10504", 0); }
/* $16A20 was an inline thunk here too, and is sis_round_over in
 * src/roundover.c now. The stub stays a witness rather than becoming a
 * link stub: what state 4 is for is calling it. */
void sis_round_over(void) { note("roundover", 0); }
void sis_tiles_clear_cols(void) { note("tileclr", 0); }

/* $11B18's answer is what state 2 branches on, so the stub serves it
 * rather than only counting the call. */
static int32_t b18_answer[2];
static int n_b18;

/* NOT CONST, THOUGH THIS STUB ONLY READS. The initials entry screen
 * writes the three characters back into the slot at +$C0 before it
 * returns, so the pointer is a writable one and a stub that narrowed it
 * would stop matching the declaration.
 *
 * STILL A STUB NOW THAT $11B18 IS PORTED, because what this test is
 * about is which slot gets asked and in what order. Linking the real
 * sis_initials_enter would drag in nine callees and a frame loop to
 * witness two pointer comparisons. diff_11b18.rhai is what checks the
 * screen itself, on the board, against Atari's. */
/* cppcheck-suppress constParameterPointer */
int32_t sis_initials_enter(struct sis_player_rec *rec)
{
    const int32_t a = (n_b18 < 2) ? b18_answer[n_b18] : 0;

    note("initials", (int32_t)(rec == &sis_slots[1]));
    ++n_b18;
    return a;
}

/* THE AUDIT FOLD IS THE ONE BIOS CALL THE HOST SEES, and it is seen
 * through the model rather than stubbed: bios_stage_audit records the
 * seven longs into a struct the port owns, so this test reads the
 * witness instead of intercepting a call.
 *
 * THE OTHER THREE SERVICES ARE CARTRIDGE-ONLY. $2678's three descriptor
 * retires, $4686's two rank walks and $160's queue read sit behind
 * `#ifdef __m68k__` in the port, each with its reason: nothing in src/
 * models them and the value a stub would answer is the one that makes
 * the branch it feeds unfalsifiable. diff_1101e pins all three on both
 * images - the descriptor addresses at the $2678 breaks, the ranks by
 * forcing them equal in set 2b, the queue by setting D0 at $3F78 - so
 * what is missing here is a second reading, not a first. */
static struct bios_audit audit;
static int n_audit;

/* THE COUNT IS THIS TEST'S, NOT THE WITNESS'S. The port's struct is a
 * file static that accumulates for the life of the process, which is
 * what makes it a witness; a per-case count has to be kept here. */
void bios_stage_audit(struct bios_audit *stage,
                      const uint32_t args[BIOS_AUDIT_ARGS])
{
    unsigned int i;

    stage->entry = BIOS_AUDIT;
    for (i = 0; i < BIOS_AUDIT_ARGS; ++i) {
        stage->arg[i] = args[i];
    }
    ++stage->n;
    audit = *stage;
    ++n_audit;
}

static void reset(int16_t state)
{
    sis_host_image = image;
    memset(image, 0, sizeof image);
    n_log = 0;
    n_b18 = 0;
    b18_answer[0] = 0;
    b18_answer[1] = 0;
    memset(&audit, 0, sizeof audit);
    n_audit = 0;

    sis_master = state;
    sis_attract_page = 0x5A5A;
    sis_chasetimer = 0x5A5Au;
    sis_level = 0x5A5Au;
    sis_nslots = 0x5A5Au;
    sis_snd_state = 0x5Au;
    sis_snd_timer = 0x5A5A;
    sis_snd_delay = 0x5A5A;
    sis_frame_latch = 0x5Au;
    sis_palcyc_pre = 0x5A;
    sis_ram_3e4 = 0x5Au;
    sis_ram_3a4[0] = 0x5Au;
    sis_ram_3e8[0] = 0x5Au;
    sis_attract_count[0] = 0x5Au;
    sis_inputdbnc.edges = 0x5Au;
    sis_heartbeat[0] = 0x10u;
    sis_row_request[0] = 0x5Au;
    sis_scroll_armed[0] = 0x5Au;
    sis_scroll_step[0] = 0x5Au;
    memset(sis_slots, 0, sizeof(struct sis_player_rec) * SIS_SLOTS_COUNT);
    sis_slots[0].timer.sixths = 0x5A;
}

static int called(const char *name)
{
    int i;

    for (i = 0; i < n_log && i < MAXLOG; i++) {
        if (strcmp(log_name[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

static int32_t arg_of(const char *name, int nth)
{
    int i;
    int seen = 0;

    for (i = 0; i < n_log && i < MAXLOG; i++) {
        if (strcmp(log_name[i], name) == 0) {
            if (seen == nth) {
                return log_arg[i];
            }
            ++seen;
        }
    }
    assert(0 && "asked for a call that was never made");
    return -1;
}

int main(void)
{
    int16_t s;

    /* ---- A: out of range does nothing, on both ends and at the
       boundaries. $11422 is a bare return, not a default arm. ---- */
    {
        const int16_t OUT[] = { -1, -32768, 7, 8, 100, 32767 };
        size_t k;

        for (k = 0; k < sizeof OUT / sizeof OUT[0]; k++) {
            reset(OUT[k]);
            sis_game_step();
            assert(n_log == 0);
            assert(n_audit == 0);
            assert(sis_attract_page == 0x5A5A);
            assert(sis_heartbeat[0] == 0x10u);
            assert(sis_master == OUT[k]);
        }
    }

    /* ---- B: the seven in-range states each run their own arm. ---- */
    for (s = 0; s <= 6; s++) {
        reset(s);
        sis_nslots = 2u;
        sis_level = 1u;
        sis_game_step();
        assert(n_log > 0);
    }

    /* ---- C: state 3's level bound is INCLUSIVE at 5 AND IS READ
       AFTER THE INCREMENT. $1137A bumps the word and $113B6 then
       compares 5 against it with bge, so a level of 4 becomes 5 and
       still takes $10504 and state 0, while 5 becomes 6 and goes to
       state 6 instead. The board differential reaches this too, but
       only at the levels attract can be put in. ---- */
    {
        const uint16_t LVL[] = { 1u, 2u, 3u, 4u };
        size_t k;

        for (k = 0; k < sizeof LVL / sizeof LVL[0]; k++) {
            reset(3);
            sis_level = LVL[k];
            sis_game_step();
            assert(sis_level == (uint16_t)(LVL[k] + 1u));
            assert(called("r10504"));
            assert(sis_master == 0);
        }

        reset(3);
        sis_level = 5u;
        sis_game_step();
        assert(sis_level == 6u);
        assert(!called("r10504"));
        assert(sis_master == 6);

        reset(3);
        sis_level = 9u;
        sis_game_step();
        assert(sis_master == 6);
    }

    /* ---- D: state 3's cue fires on level 3 ALONE, read before the
       increment. ---- */
    {
        uint16_t lvl;

        for (lvl = 1u; lvl <= 5u; lvl++) {
            reset(3);
            sis_level = lvl;
            sis_game_step();
            assert(called("cue") == (lvl == 3u));
            if (lvl == 3u) {
                assert(arg_of("cue", 0) == 0x11);
            }
        }
    }

    /* ---- E: state 1's page wrap is at 2, not 3. ---- */
    {
        const int16_t PAGE[] = { 0, 1, 2, 3, 4 };
        const int16_t NEXT[] = { 1, 2, 0, 0, 0 };
        size_t k;

        for (k = 0; k < sizeof PAGE / sizeof PAGE[0]; k++) {
            reset(1);
            sis_snd_state = 9u;        /* neither window arms the timer */
            sis_attract_page = PAGE[k];
            sis_chasetimer = 1u;       /* so the countdown reaches zero */
            sis_game_step();
            assert(sis_attract_page == NEXT[k]);
            assert(called("attract"));
        }
    }

    /* ---- F: state 1's two sound windows. State 1 arms at a timer of
       $18 or more, state 0 at $0C or more, and no other state arms at
       all - the second test is an `else if`, so a state of 1 whose
       timer is below $18 does NOT fall through to the $0C test. ---- */
    {
        reset(1);
        sis_snd_state = 1u;
        sis_snd_timer = 0x17;
        sis_attract_page = 1;
        sis_chasetimer = 0u;
        sis_game_step();
        assert(!called("credits"));
        assert(sis_chasetimer == 0u);

        reset(1);
        sis_snd_state = 1u;
        sis_snd_timer = 0x18;
        sis_attract_page = 2;
        sis_chasetimer = 0u;
        sis_game_step();
        assert(called("credits"));
        assert(sis_chasetimer == 0u);   /* armed to -1, then spent */

        reset(1);
        sis_snd_state = 0u;
        sis_snd_timer = 0x0C;
        sis_attract_page = 1;
        sis_chasetimer = 0u;
        sis_game_step();
        assert(called("attract"));
        assert(sis_slots[0].timer.sixths == -1);
    }

    /* ---- G: state 2's audit arguments. One slot collapses both to
       zero; two slots mirror a count that is 2 when sis_ram_3a4 is 1
       and 1 otherwise, the other argument being 3 minus it. NO BOARD
       VECTOR CAN SEE THE PAIR AT ONCE, which is why this is here. ---- */
    {
        reset(2);
        sis_nslots = 1u;
        sis_ram_3a4[0] = 1u;
        sis_game_step();
        assert(n_audit == 1);
        assert(audit.entry == BIOS_AUDIT);
        assert(audit.arg[1] == 0u);
        assert(audit.arg[3] == 0u);

        reset(2);
        sis_nslots = 2u;
        sis_ram_3a4[0] = 1u;
        sis_game_step();
        assert(audit.arg[1] == 2u);
        assert(audit.arg[3] == 1u);

        reset(2);
        sis_nslots = 2u;
        sis_ram_3a4[0] = 0u;
        sis_game_step();
        assert(audit.arg[1] == 1u);
        assert(audit.arg[3] == 2u);
    }

    /* ---- H: state 2's three trailing bytes are SIGN-EXTENDED, which
       a positive-only fixture would not show. ---- */
    {
        reset(2);
        sis_nslots = 2u;
        sis_ram_654[0] = 0xFFu;
        sis_ram_654[2] = 0x80u;
        sis_ram_654[4] = 0x7Fu;
        sis_game_step();
        assert(audit.arg[4] == 0xFFFFFFFFu);
        assert(audit.arg[5] == 0xFFFFFF80u);
        assert(audit.arg[6] == 0x0000007Fu);
    }

    /* ---- I was the dead block, AND IT MOVED TO THE BOARD. Forcing
       the two rank answers equal needs $4686 to answer, and that
       service is cartridge-only in the port for the reason given
       there, so a host group here would be asserting that a call the
       host never makes changed nothing. diff_1101e's set 2b is the
       real test: it forces the answers equal at the breaks, on both
       images, and reads both scores back intact. ---- */

    /* ---- J: state 2 starts the attract sequence only when BOTH slot
       answers are zero, and hands $11B18 the two slots in order. ---- */
    {
        const int32_t A[] = { 0, 0, 1, 1 };
        const int32_t B[] = { 0, 1, 0, 1 };
        size_t k;

        for (k = 0; k < sizeof A / sizeof A[0]; k++) {
            reset(2);
            sis_nslots = 2u;
            b18_answer[0] = A[k];
            b18_answer[1] = B[k];
            sis_game_step();
            assert(arg_of("initials", 0) == 0);
            assert(arg_of("initials", 1) == 1);
            assert(called("attract") == (A[k] == 0 && B[k] == 0));
            assert(sis_level == 1u);
            assert(sis_master == 1);
            assert(sis_chasetimer == 0x96u);
        }
    }

    /* ---- K: state 2 re-reads the sound queue only when the timer is
       not already the -1 sentinel. ---- */
    {
        reset(2);
        sis_nslots = 2u;
        sis_snd_timer = -1;
        sis_game_step();
        assert(sis_snd_timer == -1);

        /* THE OTHER PATH IS THE BOARD'S. A host run leaves the timer
           alone, because the read inside the branch is cartridge-only,
           so asserting anything about 5 here would assert the guard
           rather than the routine. diff_1101e sets D0 at the $3F78
           break and reads the stored word. */
        reset(2);
        sis_nslots = 2u;
        sis_snd_timer = 5;
        sis_game_step();
        assert(sis_snd_timer == 5);
    }

    /* ---- L: state 4's saved byte comes back only on the path where
       the master word is still zero after $16A20. The stub leaves it
       alone, so that is the path taken here; the other is the board
       differential's, which can set D0 at the break. ---- */
    {
        reset(4);
        sis_master = 4;
        sis_scroll_armed[0] = 0x3Cu;
        sis_game_step();
        assert(sis_master == 2);
        assert(sis_scroll_armed[0] == 0u);
        assert(sis_palcyc_pre == (int8_t)0xFF);
        assert(called("roundover"));
    }

    /* ---- M: state 5's jingle follows the slot count, and the level
       comes from the ROM byte sign-extended. ---- */
    {
        reset(5);
        sis_nslots = 1u;
        /* NO POKE OF THE START BYTE: the note below retired its negative
         * twin for reaching nothing, and this one reached nothing either.
         * sis_level comes from sis_startlevel[0], which is 0. */
        sis_game_step();
        assert(arg_of("cue", 0) == 2);
        assert(arg_of("cue", 1) == 0);
        assert(arg_of("cue", 2) == 0x62);
        assert(sis_level == 0u);
        assert(sis_master == 0);
        assert(sis_slots[0].timer.sixths == -1);

        reset(5);
        sis_nslots = 2u;
        sis_game_step();
        assert(arg_of("cue", 2) == 0x63);

        /* RETIRED: A NEGATIVE START BYTE. This staged $FF at
           SIS_STARTLEVEL_ADDR and checked that $110CA's ext.w carried
           the sign, and its own note said the genuine ROM does not hold
           that value. sis_startlevel is now a declared const int8_t, so
           the poke reaches nothing and the sign extension is the type's:
           the width is pinned by the cell's ROMDATA row, which
           tools/romdata.py checks against the cartridge, and a port that
           read it unsigned would have to change the declaration to do
           so. There is no vector left for a test to hold. */
    }

    /* ---- N: state 6 clears down and hands back to state 2. ---- */
    {
        reset(6);
        sis_game_step();
        assert(sis_row_request[0] == 0u);
        assert(sis_scroll_armed[0] == 0u);
        assert(sis_scroll_step[0] == 0u);
        assert(called("tiles"));
        assert(arg_of("lvlpal", 0) == 0);
        assert(arg_of("cue", 0) == 0x1B);
        assert(called("tally"));
        assert(arg_of("hold", 0) == 0xB4);
        assert(sis_ram_3e8[0] == 0u);
        assert(sis_attract_count[0] == 0u);
        assert(sis_master == 2);
    }

    printf("test_gamestate: ok\n");
    return 0;
}
