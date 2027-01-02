/* $13966, on the host: the level gates, the flag bits and the walk.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT NO BOARD ORACLE CAN SEE HERE. The routine's main output is a
 * sound request, and a sound request ends at $FE0000, a hardware latch
 * that the effects oracle does not compare: it checks RAM below the
 * stack, cart RAM, the playfield, the motion objects, alpha and palette,
 * and the latch is none of those. So WHICH sound is asked for, and
 * whether one is asked for at all, is invisible to every gate in the
 * suite.
 *
 * THE FLAG BITS AND THE DELAY ARE IN RAM, so a row can see those. What it
 * cannot see is the pairing between a bit and the cue it guarded, and
 * that is the part these cases exist for: they count the requests and
 * read back the ids.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "enemy.h"
#include "region.h"
#include "drive.h"
#include "palette.h"
#include "score.h"

#include "membus.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romdata.h"
#include "romcall.h" /* for the stubs' prototypes */
#include "script.h"
#include "sndcue.h"
#include "scriptdata.h"

static int fails;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    }
}

/* THE THREE ROM CALLS, counted and recorded. $158AC's argument is the
 * whole long the routine pushed, which is the only place the table index
 * is observable: the sound id itself is just its low byte. */
static int n_158ac;
static int n_186ac;
static int n_12896;
static int32_t snd[8];
static struct sis_drive_rec *saw_12896;

/* $158AC ANSWERS NOW, for $117B2's coin path. Nothing here
 * reads it, so the stub gives the suppressed path's 0. */
int32_t sis_sound_request(int32_t sound)
{
    if (n_158ac < (int)(sizeof snd / sizeof snd[0])) {
        snd[n_158ac] = sound;
    }
    n_158ac++;
    return 0;
}

/* $186AC is substituted, so this stands in for OUR port rather than
 * the ROM's routine. What it does with the 36 records is enemy.c's
 * business and test_enemy's; what this file checks is that $13966
 * calls it, and when. */
void sis_enemy_arm(void)
{
    n_186ac++;
}

/* AND $12896 IS SUBSTITUTED TOO NOW, so this stands in for our own
 * interpreter. What it does with the cursor $13966 planted is script.c's
 * business and test_script's; what this file checks is that the walk
 * reaches it, with which record. */
void sis_script_run(struct sis_drive_rec *rec)
{
    n_12896++;
    saw_12896 = rec;
}

/* THE FOUR $1365C REACHES AND $13966 DOES NOT, each substituted and
 * each stubbed for the same reason as the two above: what they do with
 * what the detector hands them belongs to their own files and their own
 * groups. What the new group checks is that the finish arm calls all
 * four, in order, with the numbers the arm built. */
static int n_15884;
static int n_12f44;
static int n_26b66;
static int n_285b0;
static int16_t saw_set;
static int32_t saw_award;
static struct sis_drive_rec *saw_12f44;

void sis_15884(void)
{
    n_15884++;
}

void sis_drive_op(struct sis_drive_rec *rec, int32_t op, int32_t arg)
{
    (void)op;
    (void)arg;
    n_12f44++;
    saw_12f44 = rec;
}

void sis_palette_push(int16_t set)
{
    n_26b66++;
    saw_set = set;
}

void sis_award(struct sis_player_rec *rec, int32_t award)
{
    (void)rec;
    n_285b0++;
    saw_award = award;
}

/* Returns the record mutable and every caller holds it const: the cases
 * below set up through sis_driverec and sis_snd_once, never through the
 * marble, so a const cursor is what says the routine's one argument is
 * read-only to it. */
static struct sis_player_rec *reset(uint16_t level, uint8_t attr)
{
    struct sis_player_rec *r = &sis_slots[0];
    unsigned i;

    /* THESE ARE STRUCTS, so the fixture assigns them. A byte fill says
     * nothing about which field a case depends on, and it gives a field
     * added later a silent zero rather than a compile error at the one
     * place that should have named it. */
    for (i = 0; i < SIS_SLOTS_COUNT; i++) {
        sis_slots[i] = (struct sis_player_rec){0};
    }
    for (i = 0; i < SIS_DRIVEREC_COUNT; i++) {
        sis_driverec[i] = (struct sis_drive_rec){0};
    }
    *r = (struct sis_player_rec){.region = attr};
    sis_level = level;
    sis_snd_once = 0;
    sis_snd_delay = 0;
    n_158ac = 0;
    n_186ac = 0;
    n_12896 = 0;
    saw_12896 = NULL;
    for (i = 0; i < sizeof snd / sizeof snd[0]; i++) {
        snd[i] = 0;
    }
    return r;
}

/* A1: EVERY OTHER LEVEL DOES NOTHING. Both gates are equality tests
 * against 4 and then 3, so level 0, 1, 2 and 5 fall through the first
 * and return at the second without even reaching $186AC. A port that
 * spelled either gate as an inequality would fire here. */
static void group_a_other_levels(void)
{
    uint16_t lv;

    for (lv = 0; lv < 6u; lv++) {
        const struct sis_player_rec *r;

        if (lv == 3u || lv == 4u) {
            continue;
        }
        r = reset(lv, 0x05);
        sis_region_entered(r);
        check(n_158ac == 0 && n_186ac == 0 && n_12896 == 0,
              "A1 a level that is neither 3 nor 4 does nothing");
        check(sis_snd_once == 0, "A1 and sets no flag");
    }
}

/* B: LEVEL 4'S TWO CUES, and the bit each one claims. */
static void group_b_level_four(void)
{
    const struct sis_player_rec *r = reset(4, 0x05);

    sis_region_entered(r);
    check(n_158ac == 1 && snd[0] == 0x15, "B1 attr 5 asks for sound $15");
    check(sis_snd_once == 1u, "B1 and claims bit 0");
    check(n_186ac == 0, "B1 and does not reach the level-3 tail");

    r = reset(4, 0x06);
    sis_region_entered(r);
    check(n_158ac == 1 && snd[0] == 0x16, "B2 attr 6 asks for sound $16");
    check(sis_snd_once == 2u, "B2 and claims bit 1");

    /* B3: THE BIT IS A ONE-SHOT. The same call with the bit already set
     * asks for nothing. Dropping the btst makes this read 1. */
    r = reset(4, 0x05);
    sis_snd_once = 1u;
    sis_region_entered(r);
    check(n_158ac == 0, "B3 bit 0 already set asks for nothing");

    /* B4: AND IT IS THE RIGHT BIT. Bit 1 set does not suppress attr 5,
     * which is what says the two arms do not share a flag. */
    r = reset(4, 0x05);
    sis_snd_once = 2u;
    sis_region_entered(r);
    check(n_158ac == 1 && snd[0] == 0x15,
          "B4 the other bit does not suppress this cue");
    check(sis_snd_once == 3u, "B4 and the set bit is kept");

    /* B5: NO OTHER ATTRIBUTE FIRES. $13984 and $139A2 are equality
     * tests, so attr 4 and attr 7 reach neither arm on this level. */
    r = reset(4, 0x04);
    sis_region_entered(r);
    check(n_158ac == 0, "B5 attr 4 matches neither level-4 arm");
    r = reset(4, 0x07);
    sis_region_entered(r);
    check(n_158ac == 0, "B5 and neither does attr 7");
}

/* C: LEVEL 3'S TWO CUES. The same two bits, different sounds and
 * different attributes, which is the fact the cell's comment rests on. */
static void group_c_level_three(void)
{
    const struct sis_player_rec *r = reset(3, 0x14);

    sis_region_entered(r);
    check(snd[0] == 0x0F, "C1 attr $14 asks for sound $0F");
    check(sis_snd_once == 1u, "C1 and claims bit 0, the same bit as $15");
    check(sis_snd_delay == 0, "C1 and arms no delay");

    /* C2: ONLY THE SECOND ARM ARMS THE DELAY. $13A0C is inside it and
     * nowhere else, so attr 7 leaves $3C behind and attr $14 does not. */
    r = reset(3, 0x07);
    sis_region_entered(r);
    check(snd[0] == 0x12, "C2 attr 7 asks for sound $12");
    check(sis_snd_once == 2u, "C2 and claims bit 1");
    check(sis_snd_delay == 0x3C, "C2 and arms the delay with sixty frames");

    /* C3: ATTR 6 TAKES THE SAME ARM. $139E8 tests 7 and branches INTO
     * the arm; $139F2 tests 6 and falls into it. Two attributes, one
     * body, which a port that wrote `else if` on the wrong test would
     * get wrong in one direction only. */
    r = reset(3, 0x06);
    sis_region_entered(r);
    check(snd[0] == 0x12 && sis_snd_delay == 0x3C,
          "C3 attr 6 takes the same arm as attr 7");

    /* C4: EACH ARM READS ITS OWN BIT, which B4 says for level 4 and this
     * says for level 3. Entering with bit 0 set must not suppress the
     * attr-7 cue, and entering with bit 1 set must not suppress attr
     * $14. Without these two a port can test the WRONG bit and still
     * pass everything above, because every case before this starts with
     * the byte clear and both guards then let the arm through. */
    r = reset(3, 0x07);
    sis_snd_once = 1u;
    sis_region_entered(r);
    check(n_158ac == 1 && snd[0] == 0x12,
          "C4 bit 0 set does not suppress the attr-7 cue");
    check(sis_snd_once == 3u && sis_snd_delay == 0x3C,
          "C4 and it arms the delay and keeps bit 0");

    r = reset(3, 0x14);
    sis_snd_once = 2u;
    sis_region_entered(r);
    check(n_158ac == 1 && snd[0] == 0x0F,
          "C4 bit 1 set does not suppress the attr-$14 cue");

    /* C5: AND EACH ARM IS SUPPRESSED BY ITS OWN BIT. The other half of
     * the same fact: with its bit set, neither arm fires. */
    r = reset(3, 0x07);
    sis_snd_once = 2u;
    sis_region_entered(r);
    check(n_158ac == 0, "C5 bit 1 set suppresses the attr-7 cue");
    check(sis_snd_delay == 0, "C5 and leaves the delay unarmed");

    r = reset(3, 0x14);
    sis_snd_once = 1u;
    sis_region_entered(r);
    check(n_158ac == 0, "C5 bit 0 set suppresses the attr-$14 cue");

    /* C6: THE TAIL RUNS WHETHER OR NOT A CUE FIRED. Both arms converge
     * at $13A16 and an attribute matching neither still gets there. */
    r = reset(3, 0x02);
    sis_region_entered(r);
    check(n_158ac == 0, "C6 attr 2 asks for no cue");
    check(n_186ac == 1, "C6 and still calls $186AC");
}

/* D: THE WALK. Its three gates, and what it writes. */
static void group_d_walk(void)
{
    const struct sis_player_rec *r = reset(3, 0x0A);

    /* D1: ALL THREE GATES MUST HOLD. One record satisfying each pair but
     * not the third, so each gate is the only reason its record is
     * skipped: a port missing any one of them would call $12896 here. */
    sis_driverec[0].status = 0;             /* mode and attr right */
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x0A;
    sis_driverec[1].status = 1;             /* status and attr right */
    sis_driverec[1].mode = 3;
    sis_driverec[1].region = 0x0A;
    sis_driverec[2].status = 1;             /* status and mode right */
    sis_driverec[2].mode = 4;
    sis_driverec[2].region = 0x0B;
    sis_region_entered(r);
    check(n_12896 == 0, "D1 a record failing any one gate is skipped");

    /* D2: A MATCHING RECORD IS HANDED ON, and the pointer is the
     * record's own: $13A7C pushes the walk cursor. */
    r = reset(3, 0x0A);
    sis_driverec[7].status = 1;
    sis_driverec[7].mode = 4;
    sis_driverec[7].region = 0x0A;
    sis_region_entered(r);
    check(n_12896 == 1, "D2 a record passing all three is handed on");
    check(saw_12896 == &sis_driverec[7], "D2 and it is handed its own record");

    /* D3: THE WHOLE ARRAY IS WALKED, all twenty-five. The last index is
     * the one a bound of 24 would miss, and it is reached. */
    r = reset(3, 0x0A);
    sis_driverec[SIS_DRIVEREC_COUNT - 1].status = 1;
    sis_driverec[SIS_DRIVEREC_COUNT - 1].mode = 4;
    sis_driverec[SIS_DRIVEREC_COUNT - 1].region = 0x0A;
    sis_region_entered(r);
    check(n_12896 == 1, "D3 the last record is reached");

    /* D4: EVERY MATCH IS TAKEN, not just the first. */
    r = reset(3, 0x0A);
    sis_driverec[1].status = 1;
    sis_driverec[1].mode = 4;
    sis_driverec[1].region = 0x0A;
    sis_driverec[9].status = 1;
    sis_driverec[9].mode = 4;
    sis_driverec[9].region = 0x0A;
    sis_region_entered(r);
    check(n_12896 == 2, "D4 both matching records are handed on");
}

/* E: THE SCRIPT WRITES, by flavor. */
static void group_e_flavor(void)
{
    const struct sis_player_rec *r = reset(3, 0x0A);

    sis_driverec[0].status = 1;
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x0A;
    sis_driverec[0].flavor = 0x0B;
    sis_driverec[0].script_pc = 0xDEADu;
    sis_region_entered(r);
    check(sis_driverec[0].script_pc == SIS_OFF(sis_script_scr0b),
          "E1 flavor $0B plants the $1D766 script");

    r = reset(3, 0x0A);
    sis_driverec[0].status = 1;
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x0A;
    sis_driverec[0].flavor = 0x0D;
    sis_driverec[0].script_pc = 0xDEADu;
    sis_region_entered(r);
    check(sis_driverec[0].script_pc == SIS_OFF(sis_script_scr0d),
          "E2 flavor $0D plants the $1D7AC script");

    /* E3: ANY OTHER FLAVOR PLANTS NOTHING, and the record is still
     * handed on. $13A40 and $13A50 are the only two tests, so a flavor
     * of $0C leaves the cursor exactly as it was. */
    r = reset(3, 0x0A);
    sis_driverec[0].status = 1;
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x0A;
    sis_driverec[0].flavor = 0x0C;
    sis_driverec[0].script_pc = 0xDEADu;
    sis_region_entered(r);
    check(sis_driverec[0].script_pc == 0xDEADu,
          "E3 flavor $0C leaves the script cursor alone");
    check(n_12896 == 1, "E3 and the record is handed on anyway");
}

/* F: THE TABLE INDEX, which is the finding this routine turns on.
 *
 * THE INDEX IS THE DRIVE RECORD'S ATTRIBUTE, NOT THE MARBLE'S. $13A60
 * re-reads (0x1b,A3) rather than reusing the marble's byte, and the two
 * are equal by the gate above, so the distinction is invisible in the
 * answer and visible only in which byte a port reads. These cases set
 * both and check the long that came out.
 *
 * MOST VALUES HERE LAND BELOW THE TABLE, AND NO LONGER READ ANYTHING.
 * sis_classcue has the six entries $13966 indexes from $1E, so an attr
 * below that is outside it and src/region.c asks for no cue. These
 * cases used to assert the long Atari's bytes happen to hold there -
 * attr $0A yielded $2E9A0002, a module tag read as a long, and attr $14
 * yielded sis_respawntab's first pointer - which a 256-long array made
 * expressible. See F4 for what that array cost and what it proved. */
static void group_f_table(void)
{
    const struct sis_player_rec *r = reset(3, 0x0A);

    sis_driverec[0].status = 1;
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x0A;
    sis_region_entered(r);
    check(n_158ac == 0,
          "F1 attr $0A is below the table, so no cue is asked for");

    /* F2: ATTR $14 FIRES ITS OWN CUE AND THEN ASKS FOR NO TABLE ENTRY.
     * The $0F is an immediate at $139D8 and has nothing to do with the
     * table, so it survives; the second request was the table read, and
     * $14 is below $1E. THE ONE REQUEST IS THE ASSERTION: a port that
     * dropped the guard would ask twice. */
    r = reset(3, 0x14);
    sis_driverec[0].status = 1;
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x14;
    sis_region_entered(r);
    check(snd[0] == 0x0F, "F2 attr $14 still fires its cue first");
    check(n_158ac == 1, "F2 and that immediate is the only request");

    /* F3: ATTR $1E IS WHERE ATARI'S DATA STARTS, $47. Nothing on the
     * board reaches it, and it is here because it is the one index that
     * proves the bias lands on the real table rather than near it. */
    r = reset(3, 0x1E);
    sis_driverec[0].status = 1;
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x1E;
    sis_region_entered(r);
    check(snd[0] == 0x47, "F3 attr $1E reads Atari's first entry, $47");

    /* F4: AN ATTRIBUTE OUTSIDE THE TABLE ASKS FOR NOTHING. $13A64's
     * ext.w is signed, so attr $80 computes an index of -158 and attr
     * $00 one of -30; sis_classcue has six entries and neither is one of
     * them, so src/region.c asks for no cue at all.
     *
     * WHAT THIS USED TO ASSERT, AND WHY IT CANNOT. A 256-long array
     * stood here spanning the whole signed span, so attr $80 read its
     * first entry and attr $00 its middle one, and this case compared
     * those two to prove the port had not masked the sign away or
     * clamped. With a six-entry table that property is UNOBSERVABLE:
     * signed and unsigned both land outside it for every attr where the
     * two differ, so no value of the cue can tell them apart. The array
     * was what made the ROM's bug testable, at the price of carrying
     * eighteen other cells' bytes a second time.
     *
     * NAME THE EDIT THAT MAKES THIS FAIL: drop either bound from the
     * guard in region_cue, or widen sis_classcue past six entries. */
    r = reset(3, 0x80);
    sis_driverec[0].status = 1;
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x80;
    n_158ac = 0;
    sis_region_entered(r);
    check(n_158ac == 0, "F4 attr $80 is outside the table and asks for nothing");

    r = reset(3, 0x00);
    sis_driverec[0].status = 1;
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x00;
    n_158ac = 0;
    sis_region_entered(r);
    check(n_158ac == 0, "F4 attr $00 is outside it too, the origin being $1E");

    /* AND THE LAST ENTRY IS REACHED, which is what pins the count at six
     * now that the out-of-range cases cannot. */
    r = reset(3, 0x23);
    sis_driverec[0].status = 1;
    sis_driverec[0].mode = 4;
    sis_driverec[0].region = 0x23;
    sis_region_entered(r);
    check(snd[0] == 0x51, "F4 attr $23 reads the sixth entry, $51");
}

/* G: $1365C'S FINISH ARM, which diff_1365c cannot see. That script
 * asserts the region byte and nothing else, so the palette push, the
 * award, the two position longs, the countdown and the cue are all
 * outside it, and oracle_effects only reaches them for the twenty
 * probes its window allows. These run the real tables on the host.
 *
 * LEVEL 0'S SEVENTH RECORD IS THE ONE THAT CARRIES $FF: $239DC is
 * x = -72, y = 63, limit 79, below 3, above $FF. Its line runs along x
 * at a fixed y of 63, so a previous tile of (72, 63) sits on it and a
 * current tile of (72, 10) does not. The direction test then reads
 * sis_tile_y against 63, and 10 is at or below, so the walk takes
 * `below`, which is 3 and NOT the finish. Taking `above` needs a
 * current y past 63. */
static void group_g_finish(void)
{
    struct sis_player_rec *r;

    /* G1: the side that is not the finish, so the arm does not fire. */
    r = reset(0, 0x00);
    r->region = 0x5Au;
    sis_tile_x = 72u;
    sis_tile_y = 10u;
    sis_prev_tile_x = 72;
    sis_prev_tile_y = 63;
    n_15884 = 0;
    n_26b66 = 0;
    n_285b0 = 0;
    n_158ac = 0;
    sis_region_update(r);
    check(r->region == 3u, "G1 the near side of the finish line is region 3");
    check(n_15884 == 0 && n_26b66 == 0, "G1 and the finish arm did not fire");

    /* G2: the far side, which is $FF, and every effect the arm has. */
    r = reset(0, 0x00);
    r->region = 0x5Au;
    r->index = 1u;
    sis_ram_3a4[0] = 0xFFu;
    sis_tile_x = 72u;
    sis_tile_y = 100u;
    sis_prev_tile_x = 72;
    sis_prev_tile_y = 63;
    n_15884 = 0;
    n_26b66 = 0;
    n_285b0 = 0;
    n_158ac = 0;
    sis_region_update(r);
    check(r->region == 0xFFu, "G2 the far side is the finish");
    check(n_15884 == 1, "G2 and $15884 ran once");
    check(r->mode == 6u, "G2 and the mode is 6");
    check(r->countdown == 0x1Eu, "G2 and the countdown is $1E");
    check(r->timer.sixths == -1, "G2 and the clock was stopped");
    check(sis_ram_3a4[0] == 1u, "G2 and the latch took the player index");
    check(n_26b66 == 1 && saw_set == 5,
          "G2 and the set is the index plus four, level 0 adding nothing");
    check(n_285b0 == 1 && saw_award == 3,
          "G2 and the award is twice the level plus three");
    /* LEVEL 0 FROM A REGION THAT IS NEITHER 3 NOR 4 TAKES THE TABLE, and
     * level 0's entry is x = 2, y = 0. The saved region here is $5A. */
    check(r->vel_x.all == 0x00020000u, "G2 and the respawn x came from the table");
    check(r->vel_y.all == 0u, "G2 and its y is zero");
    check(n_158ac == 1 && snd[0] == (int32_t)sis_playercue[1],
          "G2 and the cue came from sis_playercue");

    /* G3: the same crossing out of region 3, which takes the ORIGIN
     * instead of the table. Nothing else about the arm changes, so this
     * isolates the one branch the saved region decides. */
    r = reset(0, 0x00);
    r->region = 3u;
    sis_ram_3a4[0] = 0xFFu;
    sis_tile_x = 72u;
    sis_tile_y = 100u;
    sis_prev_tile_x = 72;
    sis_prev_tile_y = 63;
    sis_region_update(r);
    check(r->region == 0xFFu, "G3 still reaches the finish");
    check(r->vel_x.all == 0u && r->vel_y.all == 0u,
          "G3 and region 3 on level 0 respawns at the origin");

    /* G5: A LEVEL PAST THE FIRST, which G2 and G3 cannot distinguish:
     * at level 0 the set's "plus two if later" term is zero and the
     * award's "twice the level" term is zero, so dropping either passed
     * both. MEASURED. Level 1's own finish record is at $23A54,
     * x = -110, y = 108, limit 113, below $0C, above $FF, so a previous
     * tile of (110, 108) is on it and a current tile of (110, 200) is
     * past it on the `above` side.
     *
     * IT ALSO SETTLES THE ORIGIN ARM'S LEVEL TEST. The saved region
     * here is 3, which on level 0 would take the origin; on level 1 it
     * must take the table, whose entries are x = 0 and y = 2. */
    r = reset(1, 0x00);
    r->region = 3u;
    r->index = 1u;
    sis_ram_3a4[0] = 0xFFu;
    sis_tile_x = 110u;
    sis_tile_y = 200u;
    sis_prev_tile_x = 110;
    sis_prev_tile_y = 108;
    n_26b66 = 0;
    n_285b0 = 0;
    sis_region_update(r);
    check(r->region == 0xFFu, "G5 level 1 reaches its own finish");
    check(n_26b66 == 1 && saw_set == 7,
          "G5 and a later level adds two to the set");
    check(n_285b0 == 1 && saw_award == 5,
          "G5 and the award carries twice the level");
    check(r->vel_x.all == 0u && r->vel_y.all == 0x00020000u,
          "G5 and region 3 off level 0 still takes the table");

    /* G6: THE LATCH ALREADY TAKEN. G2 clears it, so dropping the test
     * on it passed. A latch holding another index must bar the set and
     * the award while leaving the rest of the arm alone. */
    r = reset(0, 0x00);
    r->region = 0x5Au;
    r->index = 1u;
    sis_ram_3a4[0] = 0u;
    sis_tile_x = 72u;
    sis_tile_y = 100u;
    sis_prev_tile_x = 72;
    sis_prev_tile_y = 63;
    n_15884 = 0;
    n_26b66 = 0;
    n_285b0 = 0;
    sis_region_update(r);
    check(r->region == 0xFFu, "G6 the crossing still happens");
    check(n_26b66 == 0 && n_285b0 == 0, "G6 but a taken latch bars both");
    check(sis_ram_3a4[0] == 0u, "G6 and the latch keeps its holder");
    check(n_15884 == 1 && r->mode == 6u, "G6 and the rest of the arm ran");

    /* G7: AND A STATUS OF 2, which is barred whatever the latch holds.
     * reset() leaves the status zero, so dropping this test passed too. */
    r = reset(0, 0x00);
    r->region = 0x5Au;
    r->status = 2u;
    sis_ram_3a4[0] = 0xFFu;
    sis_tile_x = 72u;
    sis_tile_y = 100u;
    sis_prev_tile_x = 72;
    sis_prev_tile_y = 63;
    n_26b66 = 0;
    n_285b0 = 0;
    sis_region_update(r);
    check(r->region == 0xFFu, "G7 the crossing still happens");
    check(n_26b66 == 0 && n_285b0 == 0, "G7 but a status of 2 bars both");
    check(sis_ram_3a4[0] == 0xFFu, "G7 and the latch is left clear");

    /* G8: A SAVED REGION OF 5 ON LEVEL 0, which must take the TABLE and
     * not the origin: the arm names 3 and 4 and nothing else. Widening
     * it to 5 passed every vector above. MEASURED. */
    r = reset(0, 0x00);
    r->region = 5u;
    sis_tile_x = 72u;
    sis_tile_y = 100u;
    sis_prev_tile_x = 72;
    sis_prev_tile_y = 63;
    sis_region_update(r);
    check(r->region == 0xFFu, "G8 the crossing still happens");
    check(r->vel_x.all == 0x00020000u,
          "G8 and region 5 on level 0 takes the table");

    /* G4: AND THE STANDING-STILL RETURN, which the board differential
     * covers and which costs one line here: equal tiles leave the
     * region alone whatever the tables say. */
    r = reset(0, 0x00);
    r->region = 0x5Au;
    sis_tile_x = 72u;
    sis_tile_y = 63u;
    sis_prev_tile_x = 72;
    sis_prev_tile_y = 63;
    sis_region_update(r);
    check(r->region == 0x5Au, "G4 an unchanged tile changes no region");
}

int main(void)
{
    group_a_other_levels();
    group_b_level_four();
    group_c_level_three();
    group_d_walk();
    group_e_flavor();
    group_f_table();
    group_g_finish();

    if (fails != 0) {
        printf("test_region: %d failure(s)\n", fails);
        return 1;
    }
    printf("test_region: ok\n");
    return 0;
}
