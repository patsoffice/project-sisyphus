/* $259B4, on the host: the branches the board oracle cannot reach.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THIS TEST EXISTS FOR WHAT THE ORACLE ROW MISSES, which is the only
 * honest reason to write one beside a board check that compares every
 * write below the stack floor. oracle_effects reaches $259B4 once, at
 * frame 375, where sis_level is 0 and the single live slot has status
 * exactly 3. So three branches are invisible there: the level 3 arm
 * that picks a class, the arm that clears a status which is neither 3
 * nor 0, and anything involving a second slot. Those are what the groups
 * below are for. The parts the oracle DOES cover are checked here too,
 * because they cost nothing once the state is set up.
 *
 * IT ASSIGNS VARIABLES AND STAGES NO IMAGE. There is no `mem`, no
 * SIS_AT, no put16 and no memset: `sis_slots`, `sis_nslots`,
 * `sis_level` and `sis_lvlrec` are real objects, defined by
 * build/memmap.c on a host and placed at their hardware addresses by
 * build/memmap.ld on the board. A record is cleared by assigning a
 * static zero one, so the compiler decides the length rather than a
 * number somebody typed. The old test in old-ports/tests/test_setup.c
 * staged FOUR records at $100 when the cell holds two, so two of its
 * groups were asserting about sis_olist and nothing could tell.
 *
 * THE ROM CALLS ARE STUBBED, and that is the division the romcall.h
 * note argues for: what $1281C does is $1281C's behavior. What this can
 * check is that sis_setup called it, once per live slot, with the
 * record - and that it passed $18E6C the index and the 1, which the old
 * port got wrong by passing four arguments to a routine that takes two.
 */
#include <stdint.h>
#include <stdio.h>

/* heightfield.h for the prototype of the one callee that is now OURS
 * rather than the ROM's: the stub below has to match it, and without
 * the declaration -Wmissing-prototypes is what notices. */
#include "heightfield.h"
#include "level.h"
#include "players.h"
#include "recmap.h"   /* the typed cells the setup reads and writes */
#include "romcall.h"
#include "screenpos.h"
#include "setup.h"
#include "sight.h"

static int fails;

static void check(int ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    }
}

/* What $1CC62 answers, so the ground field can be told from zero. A
 * value no other field in this test carries. */
/* THE SENTINEL'S HIGH WORD IS A SCREEN INPUT NOW, which is why it is
 * $0010 and not the $5EED it used to be. $259B4 stores this whole long
 * into the record's `ground`, and since $1B9CC became a port rather
 * than a stub, its high word is the height that goes into the projected
 * row. At $5EED the row came out 24385, every record sat far below the
 * display, and the shadow gate's own assertions in group A would have
 * been asserting that a nonsense position is off screen. The low word
 * keeps the recognizable half, so "ground takes the answer" still pins
 * the long rather than a plausible-looking height. */
#define GROUND_ANSWER 0x0010BEEFu

/* The stubs, which record rather than act. */
static int n_1bab2, n_1cc62, n_1c014, n_1281c, n_18e6c;
/* THE RECORD ITSELF. This was `const struct sis_rec_head *`, and the
 * check at A compared it against `&r->h` to prove the caller passed the
 * prefix rather than the record. That distinction is gone with the
 * prefix type: there is one pointer now, and what A still catches is
 * the wrong slot or none. */
static const struct sis_player_rec *last_1bab2;
static struct sis_player_rec *last_1281c;
static int32_t last_18e6c_a, last_18e6c_b;
static int32_t last_264aa_notslot;
/* The cube the $1B12A stub fills the staged record with. A low box
 * sorts before the list, a high one sorts after it, which is how group
 * I steers the scan now that the comparison is real code. */
static int16_t staged_lo, staged_hi;

/* NOW PORTS RATHER THAN ROM CALLS, and still stubbed here for the same
 * reason the ROM calls are: what sis_query_point and sis_ground do is
 * checked in test_heightfield.c, and this test's business is that
 * $259B4 calls each once per live slot with the right argument. Linking
 * the real ones would drag in their callees and make a failure in any
 * of them read as a failure here. */
void sis_query_point(const struct sis_player_rec *rec)
{
    n_1bab2++;
    last_1bab2 = rec;
}

uint32_t sis_ground(int32_t rebuild)
{
    n_1cc62++;
    /* $25A50 is `clr.l -(SP)`, so the flag is zero and the slot setup
     * does NOT rebuild the grid: sis_query_point above has already done
     * it if the tile moved, and $259B4 forces that by poking $FFFF into
     * both tile cells first. A 1 here would be a second walk. */
    check(rebuild == 0, "1cc62 takes the ROM's 0");
    return GROUND_ANSWER;
}

void sis_rom_1c014(struct sis_player_rec *rec)
{
    n_1c014++;
    (void)rec;
}

/* $1281C IS OURS NOW, so what this stubs is the builder BEHIND it:
 * sis_gate runs for real and calls this. The flag is recorded because
 * it is the inverted one and worth asserting from the caller's side. */
void sis_rom_264aa(struct sis_player_rec *rec, int32_t notslot)
{
    n_1281c++;
    last_1281c = rec;
    last_264aa_notslot = notslot;
}

/* $18E6C IS OURS NOW, so these two stub what IT calls. Both are handed
 * the address of the caller's staged record, which is how the test can
 * see the pair at all: the values never reach either callee. */
static uint16_t i_staged;
void sis_rom_1b12a(struct sis_mob *staged)
{
    n_18e6c++;
    last_18e6c_a = staged->kind;
    last_18e6c_b = staged->index;
    /* WHAT THE REAL ONE DOES, which is the whole point of the type:
     * $1B12A fills the box past the pair, and $18E6C then hands it to
     * the comparison. Writing all six words keeps the other thing this
     * stub is for: a caller that staged a short local is caught here by
     * ASan instead of on the board as a smashed return address.
     *
     * A CUBE, from whatever the test asked for. The real routine
     * derives the box from the kind; the shape does not matter to
     * $18E6C, only to the comparison, so group I sets these two numbers
     * to put the staged record before or after the list. */
    for (i_staged = 0; i_staged < 3; i_staged++) {
        staged->lo[i_staged] = staged_lo;
        staged->hi[i_staged] = staged_hi;
    }
}


/* The level header this points sis_lvlrec at. A real object: $259E2
 * reads `start[s]` as one word and splits it into a high byte for x and
 * a low byte for y, which records.h declares as start[s][0] and [1]. */
static struct sis_level_header hdr;

static const struct sis_player_rec blank;

/* Clear the state by ASSIGNMENT. Nothing here knows a length. */
static void reset(uint16_t level, uint16_t nslots)
{
    uint16_t i;

    for (i = 0; i < (uint16_t)(sizeof sis_slots / sizeof sis_slots[0]); i++)
        sis_slots[i] = blank;

    hdr.start[0][0] = 1;
    hdr.start[0][1] = 2;
    hdr.start[1][0] = 3;
    hdr.start[1][1] = 4;
    sis_lvlrec = &hdr;

    sis_level = level;
    sis_nslots = nslots;
    sis_tile_x = 0;
    sis_tile_y = 0;
    /* CLEARED HERE SO NO GROUP INHERITS THEM. These three are
     * sis_query_point's outputs, the real one is stubbed above, and
     * group L drives them directly. Leaving them alone made group A's
     * projection depend on whichever vector had run last. */
    sis_pub_x = 0;
    sis_pub_y = 0;
    sis_h97e = 0;

    /* AN EMPTY LIST IS A TERMINATOR AT INDEX 0, not a zeroed list.
     * $18E9E reads $FF as the end, so a dlist of zeros would send the
     * scan through all 31 entries comparing against object 0 and then
     * give up, which is a full list rather than an empty one. The
     * object list is cleared because a zero kind is what marks an entry
     * free. */
    for (i = 0; i < (uint16_t)(sizeof sis_dlist / sizeof sis_dlist[0]); i++)
        sis_dlist[i] = 0xFF;
    for (i = 0; i < SIS_OLIST_COUNT; i++) {
        sis_olist[i].kind = 0;
        sis_olist[i].index = 0;
        sis_olist[i].lo[0] = sis_olist[i].lo[1] = sis_olist[i].lo[2] = 0;
        sis_olist[i].hi[0] = sis_olist[i].hi[1] = sis_olist[i].hi[2] = 0;
    }

    n_1bab2 = n_1cc62 = n_1c014 = n_1281c = n_18e6c = 0;
    /* A DEGENERATE CUBE AT THE ORIGIN, which against the cleared list
     * above takes the first comparison's equal case and answers 0. The
     * groups that care set these themselves. */
    staged_lo = 0;
    staged_hi = 0;
    last_1bab2 = NULL;
    last_1281c = NULL;
    last_18e6c_a = last_18e6c_b = -1;
    last_264aa_notslot = -1;
}

/* `(byte << 19) + 0x40000`: the pixel coordinate in the high word of a
 * 16.16 fixed point, plus half a tile. Spelled out rather than shared
 * with the port, so a wrong shift there is not a wrong shift here too. */
static uint32_t want_coord(int32_t tile)
{
    return (uint32_t)(tile * 0x80000) + 0x40000u;
}

static void group_a_one_live_slot(void)
{
    const struct sis_player_rec *r = &sis_slots[0];

    reset(0, 1);
    sis_slots[0].status = 3;
    sis_slots[0].index = 0;
    sis_setup();

    check(r->status == 1, "A status becomes 1");
    check(r->pos_x.all == want_coord(1), "A pos_x from start[0][0]");
    check(r->pos_y.all == want_coord(2), "A pos_y from start[0][1]");
    check(r->ground.all == GROUND_ANSWER, "A ground takes 1cc62's answer");

    /* The tile cache is invalidated so the move above is seen as one. */
    check(sis_tile_x == 0xFFFF, "A tile_x invalidated");
    check(sis_tile_y == 0xFFFF, "A tile_y invalidated");

    check(r->unk_6E == 0xFF, "A +$6E stored");
    check(r->unk_70 == 0xFF, "A +$70 stored");
    check(r->unk_71 == 0xFF, "A +$71 stored");
    /* +$6F is NOT written: the ROM stores at +$6E, +$70 and +$71 and
     * skips the byte between them, which is why those are three fields
     * here rather than one array of four. */
    check(r->res_6F[0] == 0, "A +$6F untouched");

    check(r->unk_6C == 9, "A unk_6C is 9");
    check(r->bonus_units == 0, "A bonus_units cleared below level 2");
    check(r->cls == 0, "A cls stays 0 off level 3");
    check(r->unk_59 == 0, "A unk_59 untouched off level 3");

    /* TWICE, AND IT WAS ONE WHILE $1B9CC WAS A STUB. $259B4 queries the
     * point itself at $25A46 and then calls $1B9CC at $25AB8, whose own
     * first act is to query it again at $1B9F2. The stub counted the
     * call and stopped there, so this read 1 and the second query was
     * invisible; the port makes it, as the ROM does. */
    check(n_1bab2 == 2 && last_1bab2 == r,
          "A query_point twice, the second from 1b9cc");
    check(n_1cc62 == 1, "A 1cc62 once");
    /* $25B40 RUNS FOR REAL HERE now, so what was a call count is the
     * effect instead. The numbers are written out rather than read back
     * from the table the port reads, which is what lets a wrong shift
     * or a swapped axis fail: 2 << 11 is 4096, and the y table's third
     * entry is -4, so -8192. */
    check(r->rose[0][0] == 4096, "A 25b40 seeds rose x");
    check(r->rose[1][2] == -8192, "A 25b40 seeds rose y");
    check(r->rose[2][7] == 0, "A 25b40 leaves rose z flat");
    check(r->rose_phase == 0, "A 25b40 clears the phase");
    /* $1B9CC RUNS FOR REAL NOW, so the counter it used to bump is gone
     * and what it did is asserted instead: it pushed this record's
     * projection onto the front of the history. reset() leaves the three
     * query outputs at zero, so the column is the bare $88 and the row
     * is the sentinel's high word plus $54. A port that never pushed
     * would leave both at zero. */
    check(r->trail[0].w.col == 0x88, "A 1b9cc pushed the column");
    check(r->trail[0].w.row == (int16_t)(0x10 + 0x54),
          "A 1b9cc pushed the row");
    check(r->trail[1].all == 0 && r->trail[2].all == 0,
          "A and the two older entries are still clear");
    check(n_1c014 == 1, "A 1c014 once");
    /* $1281C RUNS FOR REAL HERE TOO, so this is the gate's own effect
     * plus what it hands on. THE ROW IT GATES ON IS $1B9CC'S NOW, not
     * the zero reset() used to leave: the projection above puts it at
     * $64, which is inside the window, so the shadow is set and the
     * builder is reached. THE FLAG IS 0 BECAUSE THIS IS A PLAYER SLOT: r is
     * &sis_slots[0], and the argument is 1 only for a record that is
     * NEITHER slot. A port that read the `seq` the other way round
     * passes every other check in this file and fails this one. */
    check(r->shadow == 1, "A the gate set the shadow flag");
    check(n_1281c == 1 && last_1281c == r,
          "A the builder once with the record");
    check(last_264aa_notslot == 0, "A the flag is 0 for a player slot");
    /* THE ARITY CORRECTION, as an assertion: 1 first, then the index. */
    check(n_18e6c == 1 && last_18e6c_a == 1 && last_18e6c_b == 0,
          "A 18e6c takes (1, index)");
    /* WHAT THE CALL COUNT COULD NOT SEE. $18E6C is this port's now, so
     * the spawn is checked by its effect: the first free object list
     * entry carries the pair, and the display list carries that
     * entry's index with the terminator pushed up behind it. */
    check(sis_olist[0].kind == 1 && sis_olist[0].index == 0,
          "A the spawn landed in object 0");
    check(sis_dlist[0] == 0 && sis_dlist[1] == 0xFF,
          "A and its index went into the list");
    check(sis_olist[1].kind == 0, "A one entry taken, not two");
}

static void group_b_level_three_classes(void)
{
    reset(3, 2);
    sis_slots[0].status = 3;
    sis_slots[0].index = 0;
    sis_slots[1].status = 3;
    sis_slots[1].index = 1;
    sis_setup();

    /* $25B0A tests the index: zero takes $17, anything else $18. */
    check(sis_slots[0].cls == 0x17, "B index 0 takes class $17");
    check(sis_slots[1].cls == 0x18, "B index 1 takes class $18");
    check(sis_slots[0].unk_59 == 0xFF, "B unk_59 on slot 0");
    check(sis_slots[1].unk_59 == 0xFF, "B unk_59 on slot 1");

    /* Level 3 is not below 2, so this one is NOT cleared. The field is
     * zero from the reset, so give it a value the clear would remove. */
    check(n_18e6c == 2, "B both slots spawned");
    check(sis_slots[1].pos_x.all == want_coord(3), "B slot 1 reads start[1]");
    check(sis_slots[1].pos_y.all == want_coord(4), "B slot 1 pos_y");
}

static void group_c_bonus_units_survive_above_level_two(void)
{
    reset(2, 1);
    sis_slots[0].status = 3;
    sis_slots[0].bonus_units = 0x1234;
    sis_setup();

    /* $25AE4 compares 2 against the level with a signed `ble`, so at
     * level 2 the clear is SKIPPED. NAME THE EDIT THAT MAKES THIS FAIL:
     * turn the port's `< 2` into `<= 2`. */
    check(sis_slots[0].bonus_units == 0x1234,
          "C bonus_units survive at level 2");
}

static void group_d_status_two_is_cleared(void)
{
    reset(0, 1);
    sis_slots[0].status = 2;
    sis_slots[0].index = 7;
    sis_setup();

    /* Anything but 3 is cleared to 0 and then skipped, so the body
     * never runs: no calls, and the index is left alone. */
    check(sis_slots[0].status == 0, "D status 2 is cleared to 0");
    check(sis_slots[0].index == 7, "D index untouched");
    check(sis_slots[0].pos_x.all == 0, "D no position written");
    check(n_1bab2 == 0 && n_18e6c == 0, "D nothing called");
    check(sis_tile_x == 0, "D tile cache untouched");
}

static void group_e_status_zero_is_skipped(void)
{
    reset(0, 1);
    sis_slots[0].status = 0;
    sis_setup();

    check(sis_slots[0].status == 0, "E status 0 stays 0");
    check(n_1bab2 == 0, "E nothing called");
}

static void group_f_nslots_bounds_the_loop(void)
{
    reset(0, 1);
    sis_slots[0].status = 3;
    sis_slots[1].status = 3;
    sis_setup();

    /* nslots is 1, so slot 1 is not visited however live it looks.
     * $25B30 compares against sis_nslots, not the array's size. */
    check(sis_slots[0].status == 1, "F slot 0 ran");
    check(sis_slots[1].status == 3, "F slot 1 untouched by nslots 1");
    check(n_18e6c == 1, "F one spawn only");
}

/* THE SAME TWO VECTORS diff_25b40.rhai runs on the board, named to
 * match so a failure here and a failure there are the same case. The
 * board compares against Atari's own routine; this compares against
 * numbers written out by hand, so the two cannot agree by sharing a
 * mistake. */
static void group_g_rose_seed(void)
{
    static const int16_t want_x[8] = {4096, 4096, 0, -4096, -8192, -4096, 0, 8192};
    static const int16_t want_y[8] = {4096, -4096, -8192, -4096, 0, 4096, 8192, 0};
    struct sis_player_rec *r = &sis_slots[0];
    int i;

    reset(1, 1);

    /* Poison every word the routine must write, so a word it leaves
     * alone fails rather than reading as a zero somebody else wrote. */
    for (i = 0; i < 8; i++) {
        r->rose[0][i] = 0x5A5A;
        r->rose[1][i] = 0x5A5A;
        r->rose[2][i] = 0x5A5A;
    }
    r->rose_phase = 0x5A;

    sis_rose_seed(r);

    for (i = 0; i < 8; i++) {
        check(r->rose[0][i] == want_x[i], "j0 rose x word");
        check(r->rose[1][i] == want_y[i], "j0 rose y word");
        check(r->rose[2][i] == 0, "j0 rose z word");
    }
    check(r->rose_phase == 0, "j0 the phase clears");

    /* Every word is written every call, so a second call on a record it
     * has already filled changes nothing. */
    sis_rose_seed(r);
    for (i = 0; i < 8; i++)
        check(r->rose[2][i] == 0, "j1 rose z still flat");
    check(r->rose[0][4] == -8192, "j1 rose x unchanged");
}

/* THE FOUR WINDOW EDGES AND THE INVERTED FLAG, named for the vectors
 * diff_1281c.rhai runs on the board. Both ends are off by one from the
 * obvious reading, so a port with one `>=` too many is correct
 * everywhere except exactly here. */
static void group_h_shadow_gate(void)
{
    struct sis_player_rec *r = &sis_slots[0];

    /* RELABELED H, and they were J. This group is group_h and its
     * vectors said J1 to J5, which collided with group_j the moment
     * that group existed: a failing line reading "J1" named two
     * different vectors in two different groups. The row this group
     * tests did not change.
     *
     * H1/H2: the low edge. -$10 is OUT, -$F is IN. */
    reset(1, 1);
    r->trail[0].w.row = -0x10;
    r->shadow = 0x5A;
    n_1281c = 0;
    sis_gate(r);
    check(r->shadow == 0, "H1 -$10 fails the window");
    check(n_1281c == 0, "H1 the builder is not reached");

    r->trail[0].w.row = -0x0F;
    n_1281c = 0;
    sis_gate(r);
    check(r->shadow == 1, "H2 -$F passes");
    check(n_1281c == 1, "H2 the builder is reached");

    /* H3/H4: the high edge. $FF is IN, $100 is OUT. */
    r->trail[0].w.row = 0xFF;
    n_1281c = 0;
    sis_gate(r);
    check(r->shadow == 1, "H3 $FF passes");

    r->trail[0].w.row = 0x100;
    r->shadow = 0x5A;
    n_1281c = 0;
    sis_gate(r);
    check(r->shadow == 0, "H4 $100 fails, and the flag still clears");
    check(n_1281c == 0, "H4 the builder is not reached");

    /* H5: a player slot takes flag 0; H6: anything else takes 1. The
     * second slot is a player slot too, which is the arm a port that
     * compared against only $400018 would get wrong. */
    r = &sis_slots[1];
    r->trail[0].w.row = 0;
    n_1281c = 0;
    sis_gate(r);
    check(last_264aa_notslot == 0, "H5 slot 1 is a player slot too");

    {
        static struct sis_player_rec other;

        other.trail[0].w.row = 0;
        other.shadow = 0;
        n_1281c = 0;
        sis_gate(&other);
        check(n_1281c == 1, "H6 an ordinary record reaches the builder");
        check(last_264aa_notslot == 1, "H6 and takes flag 1");
        check(other.shadow == 1, "H6 with its shadow set");
    }
}

/* $18E6C's own branches, which $259B4 never reaches: it always enters
 * with an empty list and a free object, so the insert, both bounds and
 * both bail-outs are only reachable from here. The board row cannot
 * reach them either - attract makes ONE call to this routine. */
/* Put the records a list slot names far from the origin, so a staged
 * cube at the origin sorts in front of every one of them. Boxes rather
 * than a canned answer: the comparison is this port's own code now. */
static void stack_list_behind(void)
{
    uint16_t i;

    for (i = 0; i < SIS_OLIST_COUNT; i++) {
        sis_olist[i].lo[0] = sis_olist[i].lo[1] = sis_olist[i].lo[2] = 100;
        sis_olist[i].hi[0] = sis_olist[i].hi[1] = sis_olist[i].hi[2] = 110;
    }
}

static void group_i_spawn_queue(void)
{
    uint16_t i;

    /* I1: THE SHIFT. A staged box in front of the whole list stops the
     * scan at once, which puts the new entry at the front and moves the
     * three behind it up one while the terminator follows them. */
    reset(1, 1);
    stack_list_behind();
    staged_lo = 0;
    staged_hi = 1;
    sis_dlist[0] = 5;
    sis_dlist[1] = 6;
    sis_dlist[2] = 7;
    sis_dlist[3] = 0xFF;
    sis_mob_add(4, 9);
    check(sis_dlist[0] == 0, "I1 the new entry took the front");
    check(sis_dlist[1] == 5 && sis_dlist[2] == 6 && sis_dlist[3] == 7,
          "I1 the three behind it moved up");
    check(sis_dlist[4] == 0xFF, "I1 and the terminator followed");
    check(sis_olist[0].kind == 4 && sis_olist[0].index == 9,
          "I1 the pair reached the object");

    /* I2: THE COPY BOUND, which is base + $1E and NOT the scan's $1F.
     * With no terminator at all the shift starts past the end, and
     * $18F2A's test drops the copy that would write index 32: the last
     * entry keeps its own value and the one below it is what falls off.
     * Spelling both bounds $1F instead writes one byte past the list. */
    reset(1, 1);
    stack_list_behind();
    staged_lo = 0;
    staged_hi = 1;
    /* EVERY ENTRY A REAL OBJECT INDEX. The scan hands each one to the
     * comparison as &sis_olist[entry], and the ROM does the same with
     * its own table at $1F0E2, so an entry of 32 reads past the end in
     * both. The three at the top are distinct so a widened bound shows
     * up as the wrong value rather than a coincidence. */
    for (i = 0; i < 29; i++)
        sis_dlist[i] = (uint8_t)i;
    sis_dlist[29] = 10;
    sis_dlist[30] = 20;
    sis_dlist[31] = 30;
    sis_mob_add(4, 9);
    check(sis_dlist[31] == 30, "I2 the last entry was not written");
    check(sis_dlist[30] == 10, "I2 the one below it took its neighbor");
    check(sis_dlist[0] == 0, "I2 the new entry still went in");

    /* I3: A LIST WITH NOWHERE TO STOP. No terminator, and a staged box
     * BEHIND the whole list so the comparison never fires, walks the
     * scan to the bound; $18EDA then returns without touching either
     * list. The cleared records are at the origin and the staged cube
     * is far out, which is the reverse of I1 and I2. */
    reset(1, 1);
    staged_lo = 100;
    staged_hi = 110;
    for (i = 0; i < 32; i++)
        sis_dlist[i] = 3;
    sis_mob_add(4, 9);
    check(sis_dlist[0] == 3 && sis_dlist[31] == 3, "I3 the list is untouched");
    check(sis_olist[0].kind == 0, "I3 and no object was taken");

    /* I4: NO FREE OBJECT. Every kind set sends the search past the 31st
     * record, and $18EFC returns before anything is written. */
    reset(1, 1);
    for (i = 0; i < SIS_OLIST_COUNT; i++)
        sis_olist[i].kind = 2;
    sis_mob_add(4, 9);
    check(sis_dlist[0] == 0xFF, "I4 the list kept its terminator");
    for (i = 0; i < SIS_OLIST_COUNT; i++)
        if (sis_olist[i].kind != 2) {
            check(0, "I4 an occupied object was overwritten");
            break;
        }
}

/* $1A80A has EIGHT exits and group I reaches two of them. Each vector
 * below names the one it lands on, and the boxes are built so the tests
 * ahead of it all fall through: a vector that stopped early would be
 * checking a different branch and still passing. */
static void set_box(struct sis_mob *m, int16_t l0, int16_t l1, int16_t l2,
                    int16_t h0, int16_t h1, int16_t h2)
{
    m->lo[0] = l0;
    m->lo[1] = l1;
    m->lo[2] = l2;
    m->hi[0] = h0;
    m->hi[1] = h1;
    m->hi[2] = h2;
}

static void group_j_painter_order(void)
{
    static struct sis_mob ex, cand;

    /* EVERY VECTOR HERE IS BUILT SO THE FALL-THROUGH ANSWERS THE OTHER
     * WAY. That is not decoration: the first draft of J1 used boxes
     * one apart, and flipping $1A870's `<=` to `<` still answered 0
     * through the axis-1 test three branches later, so the vector held
     * for the wrong reason and the teeth test passed. Four of these
     * nine were vacuous that way. A vector for a branch that returns 1
     * is worthless unless skipping the branch returns 0, because five
     * of the eight exits answer 1.
     *
     * J1: the first sum test, on the equal case, which $1A870's `bgt`
     * leaves OUT. Two degenerate boxes at the origin: all four sums are
     * 0, so `<=` answers 0 here and `<` falls into the second sum test,
     * where 0 <= 0 answers 1. This is also the cleared state the list
     * starts in. */
    set_box(&ex, 0, 0, 0, 0, 0, 0);
    set_box(&cand, 0, 0, 0, 0, 0, 0);
    check(sis_mob_precedes(&ex, &cand) == 0, "J1 equal sums answer 0");

    /* J2: the second sum test, also on its equal case. cand_far and
     * ex_near are both 5 while ex_far is 15, so the first test falls
     * through and this one answers 1; dropping it reaches the axis-1
     * test, where cand->lo[1] and ex->hi[1] are both 5 and the answer
     * is 0. */
    set_box(&ex, 5, 0, 0, 5, 5, 5);
    set_box(&cand, 0, 5, 0, 0, 5, 0);
    check(sis_mob_precedes(&ex, &cand) == 1, "J2 equal sums answer 1");

    /* J3 to J8: the sums now OVERLAP, so each of these reaches the
     * per-axis chain. Axis 1 is tested first, then axis 0, then 2. */
    set_box(&ex, 0, 0, 0, 10, 10, 10);
    set_box(&cand, 0, 10, 0, 10, 20, 10);
    check(sis_mob_precedes(&ex, &cand) == 0, "J3 axis 1, candidate past");

    /* J4 and J6 answer 1, so each is arranged for the NEXT 0-answering
     * test to fire if its own is skipped: here axis 0 would separate
     * the other way, at cand->lo[0] 5 against ex->hi[0] 5. */
    set_box(&ex, 0, 10, 0, 5, 20, 10);
    set_box(&cand, 5, 0, 0, 10, 10, 10);
    check(sis_mob_precedes(&ex, &cand) == 1, "J4 axis 1, existing past");

    set_box(&ex, 0, 0, 0, 10, 10, 10);
    set_box(&cand, 10, 0, 0, 20, 10, 10);
    check(sis_mob_precedes(&ex, &cand) == 0, "J5 axis 0, candidate past");

    /* J6, with axis 2 left ready to separate the other way if the
     * axis-0 test is skipped: cand->lo[2] 5 against ex->hi[2] 5. */
    set_box(&ex, 10, 0, 0, 20, 10, 5);
    set_box(&cand, 0, 0, 5, 10, 10, 10);
    check(sis_mob_precedes(&ex, &cand) == 1, "J6 axis 0, existing past");

    set_box(&ex, 0, 0, 0, 10, 10, 10);
    set_box(&cand, 0, 0, 10, 10, 10, 20);
    check(sis_mob_precedes(&ex, &cand) == 0, "J7 axis 2, candidate past");

    /* J8: every axis overlaps, so the chain runs out and $1A8C6
     * answers 1. Two boxes at the same place is the plainest case of
     * it and the one a sort hits whenever two objects coincide. */
    set_box(&ex, 0, 0, 0, 10, 10, 10);
    set_box(&cand, 0, 0, 0, 10, 10, 10);
    check(sis_mob_precedes(&ex, &cand) == 1, "J8 full overlap answers 1");

    /* J9: THE SUMS MUST BE 32-BIT. Three words summing to 40000 are a
     * NEGATIVE word, so a 16-bit ex_far of -25536 is <= a cand_near of
     * 1000 and the first test answers 0, where the real sums fall
     * through every test and answer 1. Narrowing these four sums to
     * int16_t is the edit this vector exists to fail. */
    set_box(&ex, 0, 0, 0, 13334, 13333, 13333);
    set_box(&cand, 334, 333, 333, 400, 400, 400);
    check(sis_mob_precedes(&ex, &cand) == 1, "J9 the sums do not wrap");
}

/* A degenerate cube at `d` on all three axes, so the record's sort key
 * is 3*d and two records order by `d` alone. That reduces $1A80A to its
 * two sum tests, which is what a sort vector wants: the per-axis chain
 * is group J's subject and would only obscure which pair swapped. With
 * equal depths the first sum test's equal case answers 0, so a record
 * never precedes one at its own depth and the pass leaves the pair. */
static void set_depth(uint8_t which, int16_t d)
{
    set_box(&sis_olist[which], d, d, d, d, d, d);
}

/* $1A7A8, one gapped exchange pass. THE BOARD CANNOT SEE MOST OF THIS:
 * attract's list is short and nearly sorted, so the pass does little and
 * the terminator and bound cases never arise there.
 *
 * WHICH WAY THE SORT RUNS, since every assertion below depends on it:
 * with degenerate cubes, sis_mob_precedes(existing, cand) answers 1 when
 * cand's depth is STRICTLY LESS than existing's, so a pass carries
 * smaller depths toward the front. */
static void group_k_sort_pass(void)
{
    uint16_t i;

    /* K1: THE SWAP, and the argument order with it. Entry 0's object is
     * deeper than entry 1's, so the pair is out of order and the pass
     * exchanges the two bytes. Handing $1A80A its two records the other
     * way round answers 0 here and leaves the list alone, which is the
     * edit this vector is for. */
    reset(1, 1);
    set_depth(0, 10);
    set_depth(1, 5);
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_mob_sortpass(1);
    check(sis_dlist[0] == 1 && sis_dlist[1] == 0, "K1 the pair swapped");

    /* K2: AND NOT OTHERWISE. The same list already in order. An
     * unconditional swap passes K1 and fails here. */
    reset(1, 1);
    set_depth(0, 5);
    set_depth(1, 10);
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_mob_sortpass(1);
    check(sis_dlist[0] == 0 && sis_dlist[1] == 1, "K2 the ordered pair is left");

    /* K3: THE GAP IS USED. With a gap of 2 the pass compares entries 0
     * and 2 and never looks at entry 1, which is between them and would
     * swap with entry 0 if the gap were ignored. */
    reset(1, 1);
    set_depth(0, 10);
    set_depth(1, 1);
    set_depth(2, 5);
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_dlist[2] = 2;
    sis_mob_sortpass(2);
    check(sis_dlist[0] == 2 && sis_dlist[2] == 0, "K3 the gapped pair swapped");
    check(sis_dlist[1] == 1, "K3 the entry between them was skipped");

    /* K4 and K5: THE TWO TERMINATOR TESTS, one apiece. Removing either
     * one does not merely sort too much: $FF is not an object index, so
     * the pass would read record 255 of a 31-record array. That is what
     * these two fail with, and it is why the tests are there.
     *
     * K4, the near cursor's: a terminator at index 0 stops the pass
     * before anything, leaving a disordered pair behind it. */
    reset(1, 1);
    set_depth(0, 10);
    set_depth(1, 1);
    sis_dlist[0] = 0xFF;
    sis_dlist[1] = 0;
    sis_dlist[2] = 1;
    sis_mob_sortpass(1);
    check(sis_dlist[1] == 0 && sis_dlist[2] == 1,
          "K4 the near terminator stopped the pass");

    /* K5, the far cursor's: an ordered pair first, so the pass does one
     * comparison and then meets the terminator at index 2 with a
     * disordered pair sitting past it. */
    reset(1, 1);
    set_depth(0, 5);
    set_depth(1, 10);
    set_depth(2, 10);
    set_depth(3, 1);
    sis_dlist[0] = 0;
    sis_dlist[1] = 1;
    sis_dlist[2] = 0xFF;
    sis_dlist[3] = 2;
    sis_dlist[4] = 3;
    sis_mob_sortpass(1);
    check(sis_dlist[0] == 0 && sis_dlist[1] == 1, "K5 the first pair is ordered");
    check(sis_dlist[3] == 2 && sis_dlist[4] == 3,
          "K5 the far terminator stopped the pass");

    /* K6: THE BOUND, with no terminator anywhere. Every entry is a real
     * object index and the list is full, so only the cursor bound ends
     * the pass. The last pair is the one out of order, which proves the
     * pass reaches index 31 rather than stopping short.
     *
     * TWO EDITS FAIL IT, in different places. Moving the bound one short
     * fails this assertion, because the last pair is then never
     * compared. Moving it one long does not reach the assertion at all:
     * the port walks `end` as a pointer into a known array, so GCC
     * rejects the build with an array-bounds error before the test runs.
     * Both are the check failing; only the first is the check running. */
    reset(1, 1);
    for (i = 0; i < SIS_OLIST_COUNT; i++)
        set_depth((uint8_t)i, 7);
    set_depth(0, 10);
    set_depth(1, 1);
    for (i = 0; i < SIS_DLIST_LEN; i++)
        sis_dlist[i] = 5;
    sis_dlist[30] = 0;
    sis_dlist[31] = 1;
    sis_mob_sortpass(1);
    check(sis_dlist[30] == 1 && sis_dlist[31] == 0, "K6 the last pair swapped");
    check(sis_dlist[29] == 5, "K6 and the pair before it did not");
}

/* $1B9CC, the screen projection and its history. THE BOARD SEES THE
 * PROJECTION AND LITTLE ELSE: the nudge wants three conditions at once
 * and the dedup wants a record that has stopped moving, so the arms
 * below are what the host is for.
 *
 * THE STUBBED QUERY IS WHY THESE WORK. sis_query_point above counts and
 * returns, leaving sis_pub_x and sis_pub_y exactly as a vector set them,
 * so the projection is driven directly rather than through the terrain.
 * The real one is test_heightfield.c's business.
 *
 * ELEVEN BREAKS, EACH WATCHED TO FAIL, and the list is here because two
 * of them found gaps rather than confirming cover. Negating the nudge
 * took all three of L4 and L8; comparing the signed velocity instead of
 * its magnitude took L8 alone; `/ 2` for the shift took L12 alone;
 * dropping the trail[1] comparison took L11; shifting forward took L9,
 * L10, L11 and one of group A's; gating the invalidate on the whole long
 * took L3; reversing the column's difference took L1; swapping the two
 * halves of the packed long took ten; inverting the odd-x test took L4
 * and L6 and L8; `>=` for the velocity bound took L7; and invalidating
 * only one tile cell took L2.
 *
 * THE FIRST DRAFT HAD NO L12 AND ONE CLASS VECTOR. Every sum in it was
 * positive, where `asr` and `/ 2` agree, so the rounding was uncovered
 * however many vectors passed; and a single vector at $30 let the $2F
 * and $31 comparisons be deleted in silence. Both were found by asking
 * what edit each check could survive, not by a failure.
 *
 * WHAT IS STILL NOT COVERED, written down rather than papered over: the
 * ORDER of the two tile writes, since both take the same value, and
 * reading `ground` before the query rather than after, since the stub
 * takes a const pointer and cannot change it. Neither has a vector and
 * neither is claimed to. */
static void group_l_screen_track(void)
{
    struct sis_player_rec *r = &sis_slots[0];
    int16_t want_col, want_row;
    unsigned k;

    /* L1: THE PROJECTION, with the nudge switched off by the class. The
     * column is pub_y - pub_x + $88 and the row is h97e + ground + $54
     * less half the sum, so these two numbers are the arithmetic spelled
     * out a second way; getting them from the port instead would be the
     * fixture agreeing with the code. */
    reset(1, 1);
    sis_pub_x = 100;
    sis_pub_y = 300;
    sis_h97e = 7;
    r->cls = 0;
    r->ground.w.whole = 9;
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    sis_screen_track(r, 0);
    want_col = (int16_t)(300 - 100 + 0x88);
    want_row = (int16_t)(7 + 9 + 0x54 - (100 + 300) / 2);
    check(r->trail[0].w.col == want_col, "L1 the column is the difference");
    check(r->trail[0].w.row == want_row, "L1 the row is less half the sum");
    check(n_1bab2 == 1, "L1 the ground was queried once");

    /* L2: THE TILE CACHE IS LEFT ALONE on a zero flag, and invalidated
     * on a nonzero one. reset() leaves both cells at $FFFF, so the
     * no-invalidate case has to start from something else to be
     * visible. */
    reset(1, 1);
    sis_pub_x = 0;
    sis_pub_y = 0;
    sis_h97e = 0;
    r->cls = 0;
    r->ground.w.whole = 0;
    sis_tile_x = 0x1234;
    sis_tile_y = 0x5678;
    sis_screen_track(r, 0);
    check(sis_tile_x == 0x1234 && sis_tile_y == 0x5678,
          "L2 a zero flag leaves the tile cache");

    sis_tile_x = 0x1234;
    sis_tile_y = 0x5678;
    sis_screen_track(r, 1);
    check(sis_tile_x == 0xFFFF && sis_tile_y == 0xFFFF,
          "L2 a nonzero flag invalidates it");

    /* L3: ONLY THE LOW BYTE OF THE FLAG. $1B9D4 reads ($1F,SP), so a
     * long whose low byte is zero does NOT invalidate however large the
     * rest of it is. Reading the whole long instead passes L2 and fails
     * here. */
    reset(1, 1);
    sis_pub_x = 0;
    sis_pub_y = 0;
    sis_h97e = 0;
    r->cls = 0;
    r->ground.w.whole = 0;
    sis_tile_x = 0x1234;
    sis_tile_y = 0x5678;
    sis_screen_track(r, 0x100);
    check(sis_tile_x == 0x1234, "L3 only the flag's low byte counts");

    /* L4 to L7: THE NUDGE, which needs all three conditions. Each vector
     * drops exactly one of them and the row must come out two LOWER than
     * L4's, since the nudge adds to the row. */
    /* EVERY ONE OF THE THREE, not just a representative. $1BA02, $1BA0C
     * and $1BA14 each name their own value and dropping any one of them
     * has to fail something; a single vector at $30 would let two of the
     * three comparisons be deleted in silence. */
    want_row = (int16_t)(0x54 - (101 + 301) / 2 + 2);
    for (k = 0; k < 3; k++) {
        static const uint8_t in[3] = { 0x2F, 0x30, 0x31 };

        reset(1, 1);
        sis_pub_x = 101;          /* odd */
        sis_pub_y = 301;
        r->cls = in[k];
        r->vel_x.all = 0x4001;    /* magnitude just past $4000 */
        sis_screen_track(r, 0);
        check(r->trail[0].w.row == want_row, "L4 each of the three nudges");
    }

    /* BOTH SIDES OF THE RANGE. $2E is below it and $32 above, and the
     * nudge has to be absent for each: a port that accepted everything
     * from $2F upward passes at $2E and fails here. */
    for (k = 0; k < 2; k++) {
        static const uint8_t out[2] = { 0x2E, 0x32 };

        reset(1, 1);
        sis_pub_x = 101;
        sis_pub_y = 301;
        r->cls = out[k];
        r->vel_x.all = 0x4001;
        sis_screen_track(r, 0);
        check(r->trail[0].w.row == (int16_t)(want_row - 2),
              "L5 a class outside the three drops it");
    }

    reset(1, 1);
    sis_pub_x = 100;              /* EVEN */
    sis_pub_y = 302;              /* same sum, so the row is comparable */
    sis_h97e = 0;
    r->cls = 0x30;
    r->ground.w.whole = 0;
    r->vel_x.all = 0x4001;
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    sis_screen_track(r, 0);
    check(r->trail[0].w.row == (int16_t)(want_row - 2),
          "L6 an even published x drops it");

    reset(1, 1);
    sis_pub_x = 101;
    sis_pub_y = 301;
    sis_h97e = 0;
    r->cls = 0x30;
    r->ground.w.whole = 0;
    r->vel_x.all = 0x4000;        /* EQUAL, and $1BA2A takes `ble` out */
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    sis_screen_track(r, 0);
    check(r->trail[0].w.row == (int16_t)(want_row - 2),
          "L7 a magnitude of exactly $4000 drops it");

    /* L8: THE MAGNITUDE IS ABSOLUTE, so a velocity past -$4000 nudges
     * just as one past $4000 does. `neg.l` is what makes this work and
     * a port that compared the signed value would fail only here. */
    reset(1, 1);
    sis_pub_x = 101;
    sis_pub_y = 301;
    sis_h97e = 0;
    r->cls = 0x30;
    r->ground.w.whole = 0;
    r->vel_x.all = (uint32_t)(-0x4001);
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    sis_screen_track(r, 0);
    check(r->trail[0].w.row == want_row, "L8 a negative velocity nudges too");

    /* L12: THE SHIFT IS ARITHMETIC AND THE SUM IS NEGATIVE AND ODD,
     * which is the only arrangement that tells `asr.l #1` from `/ 2`.
     * Every other vector here has a positive sum, where the two agree,
     * so without this one the rounding is uncovered however many of
     * them pass. -7 halves to -4 under the instruction and -3 under C's
     * division, and the row carries the difference because it is
     * SUBTRACTED. */
    reset(1, 1);
    sis_pub_x = -7;
    sis_pub_y = 0;
    r->cls = 0;
    sis_screen_track(r, 0);
    check(r->trail[0].w.row == (int16_t)(0x54 + 4),
          "L12 a negative odd sum rounds down, not toward zero");

    /* L9: THE SHIFT, and that it runs from the back. Two distinct
     * positions in a row put the first into trail[1] and leave trail[2]
     * as it was; a loop running forward would copy the new front into
     * all three. */
    reset(1, 1);
    sis_h97e = 0;
    r->cls = 0;
    r->ground.w.whole = 0;
    r->trail[0].all = 0;
    r->trail[1].all = 0;
    r->trail[2].all = 0;
    sis_pub_x = 0;
    sis_pub_y = 2;
    sis_screen_track(r, 0);
    {
        uint32_t first = r->trail[0].all;

        sis_pub_x = 0;
        sis_pub_y = 8;
        sis_screen_track(r, 0);
        check(r->trail[1].all == first, "L9 the front moved back one");
        check(r->trail[0].all != first, "L9 and the new one took the front");
        check(r->trail[2].all == 0, "L9 while the oldest was still empty");

        /* L10: A REPEAT IS DROPPED, against trail[0]. Asking for the
         * same position again must leave all three entries alone. */
        {
            uint32_t front = r->trail[0].all;

            sis_screen_track(r, 0);
            check(r->trail[0].all == front && r->trail[1].all == first,
                  "L10 a repeat of the front changes nothing");

            /* L11: AND AGAINST trail[1], which is the half a port that
             * compared only the front would miss. Going back to the
             * earlier position must also change nothing. */
            sis_pub_x = 0;
            sis_pub_y = 2;
            sis_screen_track(r, 0);
            check(r->trail[0].all == front && r->trail[1].all == first,
                  "L11 a repeat of the second changes nothing");
        }
    }
}

int main(void)
{
    group_a_one_live_slot();
    group_b_level_three_classes();
    group_c_bonus_units_survive_above_level_two();
    group_d_status_two_is_cleared();
    group_e_status_zero_is_skipped();
    group_f_nslots_bounds_the_loop();
    group_g_rose_seed();
    group_h_shadow_gate();
    group_i_spawn_queue();
    group_j_painter_order();
    group_k_sort_pass();
    group_l_screen_track();

    if (fails != 0) {
        printf("test_setup: %d failure(s)\n", fails);
        return 1;
    }
    printf("test_setup: ok\n");
    return 0;
}
