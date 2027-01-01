/* Host groups for $14966, the type $04 actor tick, and $1493C, the
 * walk over all four records.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "actor.h"
#include "heightfield.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h"
#include "sequence.h"
/* For struct sis_actor_spawn, which group T stages one of. */
#include "romdata.h"
#include "setup.h"
#include "sight.h"
#include "sndcue.h"

/* THE NUMBERS IN GROUP J ARE THE BOARD'S, not this file's: they are
 * diff_14966.rhai's J11 through J18, which planted the ROM's own
 * routine on a stock machine and read the velocity longs back. A host
 * group computing its own expectations would agree with a port that got
 * the score formula, the truncation and the divide's overflow all wrong
 * in the same way. These do not. */

#define IMAGE_LEN 0x24000
/* A SEQUENCE OF OUR OWN, in C. This used to be a spare address with
 * made-up frame addresses written into the image, because that is
 * where a list lived. A list is an array of frame pointers now, so the
 * fixture is one: the frames are real objects, and ending it takes
 * SIS_FRAME_END rather than a poked long. */
static struct sis_frame seq_frames[8];
static const struct sis_frame *seq_list[8];
#define TGT_AT 0x22000   /* the record the actor chases */
/* WHAT +$56 READS BEFORE $15670 WRITES IT, which is the zero the image
 * memset leaves. NOT A POISON, and the first attempt at one is why:
 * $5A5A there makes the chase scale it by four and index sis_extab_t1
 * a quarter of a megabyte past the host image, which ASan stopped on.
 * Zero against the 7 the staged player carries is still a witness. */
#define TGT_POISON 0

/* A PATH OF OUR OWN, AS A REAL ARRAY. The record's +$4A and +$4E are
 * `struct sis_waypoint *` now, so a staged address cannot be stored in
 * them and the chain is a C array the cases fill. Element arithmetic
 * replaces the byte arithmetic that went with the address: a stop that
 * was PATH + 1 is PATH + 1.
 *
 * ROOM FOR THE WIDEST CASE, the O1 sweep, which stages its stops and a
 * terminator after them. */
#define PATH_STOPS 16

/* SLACK IN FRONT OF STOP 0, because N5 reads a negative step. $15204
 * computes base + next and the byte is signed, so a `next` of -1 lands
 * one entry BEFORE the chain's base: an address the 68010 computes
 * without complaint and a C array has to own for the same expression to
 * be defined. Two entries, so the case can assert where it landed. */
#define PATH_SLACK 2
static struct sis_waypoint path_stops[PATH_SLACK + PATH_STOPS];
static const struct sis_waypoint *const PATH = &path_stops[PATH_SLACK];

/* WHAT A FIELD LEFT ALONE LOOKS LIKE, where the old $5A5A5A5A was: a
 * pointer the routine cannot have written, which is any address but a
 * stop's. The cases that read it are saying the store did not happen. */
static const struct sis_waypoint path_untouched[1];
#define PATH_POISON (&path_untouched[0])

static void tstop(unsigned k, int x, int y, int next)
{
    struct sis_waypoint *w = &path_stops[PATH_SLACK + k];

    w->cell_x = (int8_t)x;
    w->cell_y = (int8_t)y;
    w->next = (int8_t)next;
    w->res_03 = 0;
}
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* THE FOUR ROUTINES THE STATE MACHINE STILL REACHES. $15460 is the one
 * every arm but the rewind ends with, which makes it the witness the J
 * groups below use for "the machine ran": the machine itself is ours
 * now, so there is no call to it left to count.
 *
 * MODE 7 IS OUTSIDE THE MACHINE'S TABLE and several J groups use it for
 * exactly that, so a group needing the machine to do nothing stages a 7
 * and one needing it to run stages a 4, whose whole arm is a mode write
 * and this call. */
static int n_15460;
static uint32_t seen_15460[8];

/* $15460 IS sis_actor_sequence NOW, and this stays a stub for a reason
 * worth naming: the real one RESETS the cursor and the tick on its way
 * out, which is exactly what the groups below read to see what the
 * walker did. Linking it would leave them nothing to observe, so the
 * port lives in src/sequence.c, which this binary does not link, and is
 * checked against the ROM by diff_15460.rhai over 258 vectors. What
 * these groups read is WHICH records the machine hands it. */
/* cppcheck-suppress constParameterPointer */
void sis_actor_sequence(struct sis_actor_rec *rec)
{
    if (n_15460 < 8) {
        seen_15460[n_15460] = SIS_OFF(rec);
    }
    n_15460++;
}

/* $14C46's TWO REMAINING CALLEES, both display_mob.c's, which is not
 * linked here.
 *
 * ITS TWO LEAVES WERE FIXTURES HERE and are now sis_actor_free and
 * sis_actor_held. The record a spawn lands in is whichever the real
 * allocator answers, which is "the LAST free record", and an entry is
 * already out when a live record carries its path at +$4E. Both are
 * staged through the records themselves now, so group R exercises the
 * real chain.
 *
 * THE CALL COUNTERS WENT WITH THEM, AND WITH THEM THE ONLY READING OF
 * THE CALL ORDER. $14C46 asks the allocator BEFORE testing the entry and
 * breaks on -1; the stubs counted the calls, so a full table showed up
 * as $14C0C not being called at all. NOTHING IN THE RECORDS CAN SEE IT:
 * with the table full, asking first and testing first both place
 * nothing, and breaking and continuing both place nothing. The order and
 * the break cost cycles and change no state, which is why R7 below
 * asserts what it can see and claims nothing more. */
static int n_mob_add;
static int n_mob_remove;
static int32_t mob_add_type;
static int32_t mob_add_index;
static int32_t mob_remove_index;

void sis_mob_add(int32_t type, int32_t index)
{
    mob_add_type = type;
    mob_add_index = index;
    n_mob_add++;
}

void sis_mob_remove(int32_t type, int32_t index)
{
    (void)type;
    mob_remove_index = index;
    n_mob_remove++;
}

/* AND THE THREE PORTS MODE 5 HANDS THE MARBLE TO. sndcue.c and setup.c
 * are not linked here, so these stand in for them and record what they
 * were given: the group about the collect wants the handoff rather than
 * what the three do with it, each of which has its own groups. */
static int n_cue;
static int32_t cue[4];
static int n_15884;
static int n_rspawn;
static uint32_t rspawn_rec;
static int32_t rspawn_op;

/* $158AC ANSWERS NOW, and the answer is what $117B2's coin
 * path branches on. Nothing in this file reads it, so the
 * stub gives the suppressed path's 0. */
int32_t sis_sound_request(int32_t id)
{
    if (n_cue < (int)(sizeof cue / sizeof cue[0])) {
        cue[n_cue] = id;
    }
    n_cue++;
    return 0;
}

void sis_15884(void)
{
    n_15884++;
}

/* cppcheck-suppress constParameterPointer */
void sis_rspawn(struct sis_player_rec *rec, int32_t subop)
{
    rspawn_rec = SIS_OFF(rec);
    rspawn_op = subop;
    n_rspawn++;
}

static int n_sight;

void sis_actor_sight(struct sis_actor_rec *rec)
{
    (void)rec;
    n_sight++;
}

static int n_publish;
static uint32_t pub_x[8];

/* cppcheck-suppress constParameterPointer */
void sis_publish_point(const struct sis_player_rec *rec)
{
    const struct sis_actor_rec *a =
        (const struct sis_actor_rec *)(const void *)rec;

    if (n_publish < 8) {
        pub_x[n_publish] = a->pos_x.all;
    }
    n_publish++;
}

/* The arc the routine measures. The second call can be made to answer
 * something else, which is the whole of the revert test. */
static int n_ground;
static uint32_t ground_first;
static uint32_t ground_second;
/* BOTH ARGUMENTS, NOT THE LAST ONE. A single slot reads whatever the
 * second call passed, so changing the first call's argument was
 * invisible: the break was written and passed. */
static int32_t ground_arg[4];

uint32_t sis_ground(int32_t rebuild)
{
    if (n_ground < 4) {
        ground_arg[n_ground] = rebuild;
    }
    n_ground++;
    return n_ground == 1 ? ground_first : ground_second;
}

static struct sis_actor_rec *actor(void)
{
    return (struct sis_actor_rec *)(void *)&image[0x20000];
}

/* THE RECORD THE ACTOR CHASES, which is entry 0 of type $01's table.
 * That table is carried now and names sis_slots, so the target is
 * sis_slots[0] rather than a record staged in the image: pointing the
 * table at image[TGT_AT] is no longer something a test can do. */
static struct sis_player_rec *target(void)
{
    return sis_extab_t1[0];
}

/* diff_14966.rhai's stage_foe: a live actor with the pacing block
 * disarmed, the counter well under its limit. */
static void stage(uint8_t mode)
{
    struct sis_actor_rec *a;
    int k;

    memset(image, 0, sizeof image);
    /* AND THE FOUR RECORDS, WHICH THE IMAGE MEMSET DOES NOT REACH.
     * sis_actorrec is a real C array in memmap.c, not a window into
     * image, so every group that touched it left its records live for
     * the next one. That went unnoticed while $14BCE was a stub handing
     * back a slot of this file's choosing; with sis_actor_free linked,
     * R1 read a full table and placed nothing. */
    memset(sis_actorrec, 0, sizeof sis_actorrec);
    sis_host_image = image;
    a = actor();
    a->status = 1;
    a->mode = mode;
    a->tick = 0;
    a->rate = 10;
    a->step = 1;
    a->phase = 0;
    a->anim = seq_list;
    a->anim_home = seq_list;
    for (k = 0; k < 8; k++) {
        seq_list[k] = &seq_frames[k];
    }
    /* sis_extab_t1[0] names our target. */
    /* AND A PATH WHOSE FIRST STOP IS NOWHERE NEAR. With the image zero
     * the path pointer was zero too, which pointed the state machine's
     * walk at a stop in cell (0, 0) - the cell an actor at the staged
     * position is standing in - so every mode 0 group tripped the
     * rewind arm and read $20C18 back in the animation it had just set.
     * Cell $7F is outside anything these groups place. */
    a->path = PATH;
    a->path_at = PATH;
    tstop(0, 0x7F, 0x7F, 0x00);
    /* A SECOND STOP AND AN END, which $14DEC needs and the walk above
     * does not. The search reads stops until EITHER byte is -1, so the
     * zeroed image used to leave it walking cell (0, 0) forever; with
     * the real routine linked that is a read off the end of the image
     * rather than a stub returning. Stop 1 is near whatever cell the
     * mode 5 and 6 groups snap the actor to and stop 0 is not, so the
     * search has a visible answer: PATH + 1.
     *
     * $7F stays at stop 0 because the state machine's own walk compares
     * THAT stop against the actor's cell, and every mode 0 group needs
     * it to miss. */
    tstop(1, 0x02, 0x02, 0x00);
    tstop(2, 0xFF, 0xFF, -1);
    /* AND ONE PLAYER FOR THE TARGET SEARCH, OUT OF BAND ON PURPOSE. With
     * the real $15670 linked the zeroed image left it nothing to do:
     * sis_nslots was 0, so the walk never ran and the only observable
     * the routine has, +$56, was never written. One candidate makes the
     * call visible; placing it $400 away rather than inside $180 to $280
     * keeps the routine from also writing mode 1 and calling $15460,
     * which the groups below count. Index 7 against the poisoned +$56 is
     * the witness. */
    sis_nslots = 1;
    sis_slots[0].status = 1;
    sis_slots[0].index = 7;
    sis_slots[0].mode = 0;
    sis_slots[0].region = 0;
    sis_slots[0].support_state = 0;
    sis_slots[0].vel_x.all = 0x8000;
    sis_slots[0].vel_y.all = 0x8000;
    sis_slots[0].pos_x.all = 0x400000;
    sis_slots[0].pos_y.all = 0;
    n_15460 = 0;
    n_mob_add = 0;
    n_mob_remove = 0;
    mob_add_type = -1;
    mob_add_index = -1;
    mob_remove_index = -1;
    n_cue = 0;
    n_15884 = 0;
    n_rspawn = 0;
    n_sight = 0;
    n_publish = 0;
    n_ground = 0;
    ground_first = 0x30000;
    ground_second = 0x30000;
    ground_arg[0] = -1;
    ground_arg[1] = -1;
    sis_save_x = 0;
    sis_save_y = 0;
}

/* diff_14966.rhai's stage_target, with the arc the fixture answers. */
static void stage_target(uint32_t dx, uint32_t dy)
{
    struct sis_player_rec *t = target();

    t->status = 1;
    t->mode = 0;
    t->region = 0;
    t->support_state = 0;
    t->ground.all = ground_first;
    t->pos_x.all = dx;
    t->pos_y.all = dy;
}

static void stage_chase(uint8_t mode)
{
    stage(mode);
    actor()->phase = 6;
    actor()->target = 0;
}

int main(void)
{
    struct sis_actor_rec *a;

    /* ---- J0: a dead record returns before the counter is bumped ----- */
    {
        stage(1);
        a = actor();
        a->status = 0;
        a->tick = 3;
        sis_actor_tick(a);
        assert(a->tick == 3);
        assert(n_15460 == 0);
        /* AND THE SIGHT CALL IS INSIDE THE GATE, which is the one thing
         * a reader of the decompile would put outside it. */
        assert(n_sight == 0);
    }

    /* ---- J1: under the limit, a mode that is not 2 ------------------ */
    {
        stage(7);
        a = actor();
        a->tick = 3;
        a->rate = 10;
        sis_actor_tick(a);
        assert(a->tick == 4);
        assert(a->anim == seq_list);
        assert(n_15460 == 0);
        /* BUT THE SIGHT CALL STILL RUNS: it is outside every block. */
        assert(n_sight == 1);
    }

    /* ---- J1a: THE HOLD TEST IS SIGNED -------------------------------- */
    {
        /* A rate of $FF is -1, which no tick is below, so the sequence
         * steps at once. Reading the pair unsigned holds the frame for
         * 255 calls, and every other group here uses small rates, so
         * that break passed until this case existed. */
        stage(7);
        a = actor();
        a->tick = 0;
        a->rate = 0xFF;
        a->step = 1;
        sis_actor_tick(a);
        assert(a->tick == 0);
        assert(a->anim == seq_list + 1);
    }

    /* ---- J1b: under the limit with mode 2 DOES step the machine ----- */
    {
        stage(2);
        a = actor();
        a->tick = 3;
        /* THE VELOCITY IS THE WITNESS that the mode 2 arm ran, now that
         * the drag it calls is ours rather than a counting stub. A zero
         * pair would not be one: $25E7C scales zero to zero, so the
         * record has to arrive moving. The answers are the board's, from
         * the same plant diff_25e7c.rhai uses. */
        a->vel_x.all = 0x10000;
        a->vel_y.all = 0x20000;
        sis_actor_tick(a);
        assert(a->tick == 4);
        assert(a->anim == seq_list);
        assert(a->vel_x.all == 0xD0D4u);
        assert(a->vel_y.all == 0x1A1A8u);
        assert(n_15460 == 1);
        assert(seen_15460[0] == SIS_OFF(a));
    }

    /* ---- J2: the limit clears the counter and advances the pointer -- */
    {
        stage(7);
        a = actor();
        a->tick = 9;
        a->rate = 10;
        a->step = 1;
        sis_actor_tick(a);
        assert(a->tick == 0);
        assert(a->anim == seq_list + 1);
        /* ENTRY 1 IS NEITHER A TERMINATOR NOR HOME, so no rewind and no
         * call: this is the arm that does nothing but advance. */
        assert(n_15460 == 0);
    }

    /* ---- J3: a terminator rewinds ------------------------------------ */
    {
        /* MODE 4 RATHER THAN 7, which is what the machine being ours
         * costs this group: a 7 is outside its table and would run
         * nothing to count. Mode 4's whole arm is a mode write and the
         * tail, so it witnesses the entry without reaching anything
         * else, and it is not 0 or 3, so $14966's velocity fold below
         * still does not fire. That fold is J5's. */
        stage(4);
        a = actor();
        a->tick = 9;
        a->step = 2;
        seq_list[2] = SIS_FRAME_END;
        sis_actor_tick(a);
        assert(a->anim == seq_list);
        assert(n_15460 == 1);
        assert(a->mode == 1);
    }

    /* ---- J4: a step of 0 lands on home, the other rewind ------------- */
    {
        stage(4);
        a = actor();
        a->tick = 9;
        a->step = 0;
        sis_actor_tick(a);
        assert(a->anim == seq_list);
        assert(n_15460 == 1);
    }

    /* ---- J5: a positive step that rewound folds the velocity --------- */
    {
        stage(0);
        a = actor();
        a->tick = 9;
        a->step = 2;
        seq_list[2] = SIS_FRAME_END;
        a->vel_x.all = 0x10000;
        a->pos_x.all = 0x40000;
        sis_actor_tick(a);
        assert(a->pos_x.all == 0x50000);

        /* J5b: THE STEP OF ZERO IN J4 IS NOT POSITIVE, so that rewind
         * must not fold. */
        stage(0);
        a = actor();
        a->tick = 9;
        a->step = 0;
        a->vel_x.all = 0x10000;
        a->pos_x.all = 0x40000;
        sis_actor_tick(a);
        assert(a->pos_x.all == 0x40000);

        /* J5c: A NEGATIVE STEP DOES NOT FOLD EITHER, and it is a
         * negative step that proves +$26 is signed: as an unsigned byte
         * $FE would be positive and advance the pointer 1016 bytes. */
        stage(0);
        a = actor();
        a->tick = 9;
        a->step = -2;
        a->anim = seq_list + 2;
        seq_list[0] = SIS_FRAME_END;
        a->vel_x.all = 0x10000;
        a->pos_x.all = 0x40000;
        sis_actor_tick(a);
        assert(a->anim == seq_list);
        assert(a->pos_x.all == 0x40000);

        /* J5d: AND MODE 3 FOLDS WHERE MODE 7 DOES NOT. */
        stage(3);
        a = actor();
        a->tick = 9;
        a->step = 2;
        seq_list[2] = SIS_FRAME_END;
        a->vel_y.all = 0x10000;
        a->pos_y.all = 0x40000;
        sis_actor_tick(a);
        assert(a->pos_y.all == 0x50000);

        stage(7);
        a = actor();
        a->tick = 9;
        a->step = 2;
        seq_list[2] = SIS_FRAME_END;
        a->vel_y.all = 0x10000;
        a->pos_y.all = 0x40000;
        sis_actor_tick(a);
        assert(a->pos_y.all == 0x40000);

        /* J5e: AND MODE 1 DOES NOT FOLD EITHER, which needs saying
         * separately because mode 1 is a chaser: with the phase at 0 the
         * chase window is shut, so the position this checks is not one
         * the chase could have written. Widening the fold's gate to
         * include mode 1 passed every other group here. */
        stage(1);
        a = actor();
        a->tick = 9;
        a->step = 2;
        a->phase = 0;
        seq_list[2] = SIS_FRAME_END;
        a->vel_y.all = 0x10000;
        a->pos_y.all = 0x40000;
        sis_actor_tick(a);
        assert(a->pos_y.all == 0x40000);
    }

    /* ---- J6, J7: the chase's window ---------------------------------- */
    {
        /* J6: a phase of 5 is rejected from below, and the velocity is
         * LEFT rather than cleared. */
        stage(1);
        a = actor();
        a->phase = 5;
        a->vel_x.all = 0x1234;
        sis_actor_tick(a);
        assert(a->vel_x.all == 0x1234);
        /* AND THE PHASE STILL COUNTS UP: the bump is outside the
         * window's gate but inside the mode's. */
        assert(a->phase == 6);

        /* J7: a phase of $26 is rejected from above. */
        stage(1);
        a = actor();
        a->phase = 0x26;
        a->vel_x.all = 0x1234;
        sis_actor_tick(a);
        assert(a->vel_x.all == 0x1234);
        assert(a->phase == 0x27);

        /* J7b: $25 is the last one inside. */
        stage(1);
        a = actor();
        a->phase = 0x25;
        a->target = 0;
        a->vel_x.all = 0x1234;
        sis_actor_tick(a);
        assert(a->vel_x.all == 0);
    }

    /* ---- J8, J9, J10: which modes chase ------------------------------ */
    {
        static const uint8_t chasers[] = {1, 5, 6};
        /* MODE 2 IS NOT IN THE IDLE LIST ANY MORE, and finding out why
         * is what substituting $15148 bought. A mode 2 record reaches
         * the state machine from the pacing block ABOVE the chase, and
         * that arm's own ground test rewrites the mode to 1 or 4; at 1
         * the chase below then runs in the SAME tick. The group it used
         * to pass as part of is J10b. */
        static const uint8_t idle[] = {0, 3, 4, 7};
        unsigned k;

        /* J8/J9: a failed match CLEARS the velocity, which is what makes
         * a rejected chase different from a skipped one. */
        for (k = 0; k < 3; k++) {
            stage_chase(chasers[k]);
            a = actor();
            a->vel_x.all = 0x1234;
            target()->status = 0;
            sis_actor_tick(a);
            assert(a->vel_x.all == 0);
            assert(a->phase == 7);
        }

        /* J10: any other mode skips the chase AND the phase bump. */
        for (k = 0; k < sizeof idle / sizeof idle[0]; k++) {
            stage_chase(idle[k]);
            a = actor();
            a->vel_x.all = 0x1234;
            sis_actor_tick(a);
            assert(a->vel_x.all == 0x1234);
            assert(a->phase == 6);
        }

        /* J10b: AND MODE 2 CHASES AFTER ALL, one arm later. The machine
         * runs first and its ground test moves the record to mode 1, so
         * the chase below sees a chaser and the failed match clears the
         * velocity exactly as J8 does. Two things have to hold for that
         * reading to be the right one rather than a coincidence: the
         * mode must come back as 1, and the machine's own first call
         * must have happened. */
        stage_chase(2);
        a = actor();
        a->vel_x.all = 0x1234;
        sis_actor_tick(a);
        /* AND THE DRAG LEAVES NO MARK HERE. It runs first and scales
         * $1234 to $933, and then the failed match clears the pair, so
         * the only reading left is the clear itself. J1b is where the
         * mode 2 arm's call is witnessed. */
        assert(a->mode == 1);
        assert(a->vel_x.all == 0);
        assert(a->phase == 7);
    }

    /* ---- J11 to J14: the arithmetic, against the board's numbers ----- */
    {
        /* J11: dx $10000 and dy $8000. Magnitudes $10 and 8, and $10
         * beats 8 UNSIGNED, so the score is $10 + 3*(8>>3) = 19. The
         * wrong arm answers 8 + 3*($10>>3) = 14, so this one vector
         * decides the formula. */
        stage_chase(1);
        stage_target(0x10000, 0x8000);
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 17764);
        assert(actor()->vel_y.all == 8880);

        /* J12: the other arm, deliberately at a different score (27) so
         * the two cases cannot agree by symmetry. */
        stage_chase(1);
        stage_target(0x8000, 0x18000);
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 6836);
        assert(actor()->vel_y.all == 20512);

        /* J13: A SCORE OF ZERO STILL BLENDS. The quotients are cleared
         * and the code falls into the blend, so each long becomes seed
         * plus ((0 - seed) >> 5) rather than zero. A port that returned
         * early here passes J8 and plays wrong. */
        stage_chase(1);
        stage_target(0x800, 0x400);
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 124);
        assert(actor()->vel_y.all == 62);

        /* J14: THE DIVIDE OVERFLOWS AND THE 68010 KEEPS ITS DESTINATION.
         * A dx of $10000000 truncates to a magnitude of ZERO on the word
         * cut, so the y delta sets the score by itself at 5, and
         * $10000000/5 needs 26 bits. The board answers $F80000, which is
         * the blend on a quotient read as the dividend's low word, zero.
         * A truncating divide lands on 16305356. */
        stage_chase(1);
        stage_target(0x10000000, 0x5000);
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 0xF80000);
        assert(actor()->vel_y.all == 17624);
    }

    /* ---- J14b: negative deltas, and the unsigned score ---------------- */
    {
        /* THE MAGNITUDES ARE ABSOLUTE. Every vector above chases a
         * target that is up and to the right, so dropping the negation
         * passed all of them. Mirroring J11 through both axes must give
         * J11's numbers negated: the score is built from magnitudes and
         * the quotients carry the sign.
         *
         * The actor sits at $20000 on both axes so the target can be
         * below it without the deltas wrapping. */
        stage_chase(1);
        stage_target(0x10000, 0x8000);
        actor()->pos_x.all = 0x20000;
        actor()->pos_y.all = 0x20000;
        target()->pos_x.all = 0x20000 - 0x10000;
        target()->pos_y.all = 0x20000 - 0x8000;

        sis_actor_tick(actor());

        assert((int32_t)actor()->vel_x.all == -17764);
        assert((int32_t)actor()->vel_y.all == -8880);

        /* AND THE SCORE'S COMPARE IS UNSIGNED WHILE THE DIVIDE IS NOT.
         * A dx of $8000000 shifts to a magnitude of exactly $8000.
         * Compared unsigned it beats the y magnitude of $10, giving a
         * score of $8000 + 3*($10>>3) = $8006; compared signed it is
         * -32768 and loses, giving $10 + 3*($8000>>3) = $3010.
         *
         * THEN $8006 GOES INTO divs.w AS A NEGATIVE DIVISOR, because
         * that instruction reads its word operand signed whatever the
         * score arithmetic did with it. $8000000 over -32762 is -4096,
         * so the actor is steered AWAY from a target it is chasing, and
         * the velocity comes out
         * $800000 + ((-524288 - $800000) >> 5) = 8110080. The signed
         * reading of the compare would land on 8170092 instead, by way
         * of a positive quotient.
         *
         * NEITHER DIVIDE OVERFLOWS, so the two readings differ in the
         * answer and not in a fault: this vector is about the compare,
         * and J14 above is about the overflow. */
        stage_chase(1);
        stage_target(0x8000000, 0x10000);
        sis_actor_tick(actor());
        assert((int32_t)actor()->vel_x.all == 8110080);
    }

    /* ---- J15 to J18: the other four ways to fail the match ----------- */
    {
        /* J8 fails it on the status alone, so a port that dropped any of
         * the rest would still pass it. */
        stage_chase(1);
        stage_target(0x10000, 0x8000);
        target()->region = 1;       /* the actor's is 0 */
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 0);

        stage_chase(1);
        stage_target(0x10000, 0x8000);
        target()->support_state = 1;
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 0);

        stage_chase(1);
        stage_target(0x10000, 0x8000);
        target()->ground.all = ground_first + 1u;
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 0);

        stage_chase(1);
        stage_target(0x10000, 0x8000);
        target()->mode = 2;         /* 0, 1, 5 and 7 pass */
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 0);

        /* THE STATUS IS THE FIFTH, and it needs a FULL target to say
         * anything: J8 kills the status of a target whose other fields
         * are all zero, so the ground gate fails too and dropping the
         * status test outright still cleared the velocity. */
        stage_chase(1);
        stage_target(0x10000, 0x8000);
        target()->status = 0;
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 0);

        /* AND ALL FOUR PASSING MODES DO PASS. */
        {
            static const uint8_t ok[] = {0, 1, 5, 7};
            unsigned k;

            for (k = 0; k < 4; k++) {
                stage_chase(1);
                stage_target(0x10000, 0x8000);
                target()->mode = ok[k];
                sis_actor_tick(actor());
                assert(actor()->vel_x.all == 17764);
            }
        }
    }

    /* ---- K: the ground, the hop table and the target index ----------- */
    {
        /* THE ARC IS NOT STAGED ANY MORE. sis_acthop is carried, so a
         * write at SIS_ACTHOP_ADDR reaches nothing; these three read the
         * entries they mean to out of the array. That costs nothing here
         * and buys K2 a real value instead of a synthetic one.
         *
         * K1: the record's ground is the hop byte in the high word plus
         * the measured arc, and the arc is asked for with a 1. */
        stage_chase(1);
        stage_target(0x10000, 0x8000);
        ground_first = 0x30000;
        ground_second = 0x30000;
        target()->ground.all = 0x30000;
        sis_actor_tick(actor());
        assert(actor()->ground.all
               == (uint32_t)((int32_t)sis_acthop[0] << 16) + 0x30000u);
        assert(ground_arg[0] == 1);
        assert(ground_arg[1] == 1);

        /* K2: THE HOP BYTE IS SIGNED, so the entry that ends the arc
         * below the ground LOWERS the record instead of lifting it by
         * 250. Phase 35 reads entry 29, which is Atari's own negative
         * and the only one in the table. */
        assert(sis_acthop[29] < 0);
        stage_chase(1);
        actor()->phase = 35;
        stage_target(0x10000, 0x8000);
        sis_actor_tick(actor());
        assert(actor()->ground.all
               == (uint32_t)(((int32_t)sis_acthop[29] << 16) + 0x30000));

        /* K3: THE TABLE IS INDEXED BY THE PHASE LESS SIX. A phase of 8
         * reads entry 2, which differs from entry 0. */
        assert(sis_acthop[2] != sis_acthop[0]);
        stage_chase(1);
        actor()->phase = 8;
        stage_target(0x10000, 0x8000);
        sis_actor_tick(actor());
        assert(actor()->ground.all
               == (uint32_t)((int32_t)sis_acthop[2] << 16) + 0x30000u);

        /* K4: AND THE TARGET COMES THROUGH THE TYPE TABLE at the word
         * index in +$56. Entry 1 is sis_slots[1], which reset() leaves
         * dead, so the chase fails where entry 0's would have
         * succeeded. */
        stage_chase(1);
        stage_target(0x10000, 0x8000);
        actor()->target = 1;
        sis_actor_tick(actor());
        assert(actor()->vel_x.all == 0);

        /* K5 IS RETIRED: THE INDEX IS A WHOLE WORD. It set the index to
         * $100 so the read landed on entry 256, far past the table,
         * where nothing matches; read as a byte it would have been entry
         * 0 and the chase would have succeeded.
         *
         * THE INDEX CANNOT BE $100. Both writers of the field copy a
         * slot's own `index`, which sis_game_start sets to 0 and 1
         * (src/actor.c:613 and :1202), and the game has been played
         * through on ROM3 without another value. Entry 256 of a
         * two-element C array is out of bounds rather than a read of
         * whatever follows, so this vector is gone.
         *
         * WHAT STILL HOLDS THE WIDTH: the field is declared
         * `int16_t target SIS_BE` at +$56 under SIS_LAYOUT_ASSERT in
         * src/mobrec.h, so a port that read a byte would have to change
         * the declaration, and K4 above still distinguishes entry 0 from
         * entry 1. */
    }

    /* ---- L: the provisional move -------------------------------------- */
    {
        /* L1: THE MOVE STICKS when the arc does not change, and the two
         * saved cells hold where it came from. */
        stage_chase(1);
        stage_target(0x10000, 0x8000);
        actor()->pos_x.all = 0x40000;
        actor()->pos_y.all = 0x20000;
        /* The target's deltas are relative to these, so restage. */
        target()->pos_x.all = 0x40000 + 0x10000;
        target()->pos_y.all = 0x20000 + 0x8000;

        sis_actor_tick(actor());

        assert(sis_save_x == 0x40000);
        assert(sis_save_y == 0x20000);
        assert(actor()->pos_x.all == 0x40000u + 17764u);
        assert(actor()->pos_y.all == 0x20000u + 8880u);

        /* L2: AND IT IS TAKEN BACK when the second arc differs, which is
         * the only thing the saved cells are for. */
        stage_chase(1);
        stage_target(0x10000, 0x8000);
        actor()->pos_x.all = 0x40000;
        actor()->pos_y.all = 0x20000;
        target()->pos_x.all = 0x40000 + 0x10000;
        target()->pos_y.all = 0x20000 + 0x8000;
        ground_second = 0x30001;

        sis_actor_tick(actor());

        assert(actor()->pos_x.all == 0x40000);
        assert(actor()->pos_y.all == 0x20000);
        /* THE VELOCITY IS NOT TAKEN BACK: only the position is. */
        assert(actor()->vel_x.all == 17764);

        /* L3: THE POINT IS PUBLISHED TWICE, before each measurement, and
         * the second time with the moved position. */
        stage_chase(1);
        stage_target(0x10000, 0x8000);
        actor()->pos_x.all = 0x40000;
        target()->pos_x.all = 0x40000 + 0x10000;
        target()->pos_y.all = 0x8000;
        sis_actor_tick(actor());
        assert(n_publish == 2);
        assert(pub_x[0] == 0x40000);
        assert(pub_x[1] == 0x40000u + 17764u);

        /* L4: A FAILED MATCH STILL MOVES AND STILL MEASURES, with a
         * velocity of zero: the save, the add and the second arc are
         * outside the match, not inside it. */
        stage_chase(1);
        target()->status = 0;
        actor()->pos_x.all = 0x40000;
        sis_actor_tick(actor());
        assert(sis_save_x == 0x40000);
        assert(n_publish == 2);
        assert(n_ground == 2);
    }

    /* ---- M: $1493C, the walk over all four records ------------------ */
    {
        /* THE RECORDS ARE THE REAL ARRAY HERE, not the scratch record
         * every group above stages: $1493C loads $401302 as an immediate
         * and the stride with it, so the only thing a group at a chosen
         * address could check is that the port agrees with itself.
         *
         * Each record gets J1's arrangement, which bumps the counter and
         * nothing else, and a DISTINCT counter, so a walk that visits
         * one record four times reads four bumps on record 0 and none on
         * the rest. The edits that fail this: a bound of 3, a start at
         * 1, and handing the tick &sis_actorrec[0] every time. */
        int i;

        memset(image, 0, sizeof image);
        sis_host_image = image;
        memset(sis_actorrec, 0, sizeof sis_actorrec);
        n_sight = 0;
        n_15460 = 0;
        n_publish = 0;
        n_ground = 0;
        for (i = 0; i < SIS_ACTORREC_COUNT; i++) {
            sis_actorrec[i].status = 1;
            sis_actorrec[i].mode = 7;
            sis_actorrec[i].tick = (uint8_t)i;
            sis_actorrec[i].rate = 10;
        }

        sis_actor_tick_all();

        for (i = 0; i < SIS_ACTORREC_COUNT; i++) {
            assert(sis_actorrec[i].tick == (uint8_t)(i + 1));
        }
        /* AND EVERY VISIT REACHED THE BODY. Without this the four bumps
         * could come from anything that touched the counters. */
        assert(n_sight == SIS_ACTORREC_COUNT);
        assert(n_15460 == 0);

        /* A DEAD RECORD DOES NOT STOP THE WALK: the driver has no gate,
         * so record 3 is still visited with record 1 dead. */
        memset(sis_actorrec, 0, sizeof sis_actorrec);
        n_sight = 0;
        for (i = 0; i < SIS_ACTORREC_COUNT; i++) {
            sis_actorrec[i].status = (uint8_t)(i == 1 ? 0 : 1);
            sis_actorrec[i].mode = 7;
            sis_actorrec[i].tick = 0;
            sis_actorrec[i].rate = 10;
        }

        sis_actor_tick_all();

        assert(sis_actorrec[0].tick == 1);
        assert(sis_actorrec[1].tick == 0);
        assert(sis_actorrec[2].tick == 1);
        assert(sis_actorrec[3].tick == 1);
        assert(n_sight == SIS_ACTORREC_COUNT - 1);
    }

    /* ---- N: $15148, the state machine ------------------------------- */
    {
        struct sis_actor_rec *s;
        struct sis_player_rec *t;

        /* THE MACHINE IS CALLED DIRECTLY HERE, not through the tick:
         * every group above drives it as $14966's callee and so can
         * only reach the modes that caller lets through on the frame it
         * stages. Seven arms need seven entries. */

        /* N1: A MODE OUTSIDE 0 TO 6 DOES NOTHING AT ALL. $15160 and
         * $1516C bound the index before the jump, so not even the tail
         * every arm shares runs. Mode 7 is the one the chase's catch arm
         * writes into its target, so this is reached. */
        {
            static const uint8_t out[] = { 7u, 8u, 0x80u, 0xFFu };
            unsigned k;

            for (k = 0; k != sizeof out / sizeof out[0]; k++) {
                stage(out[k]);
                s = actor();
                s->vel_x.all = 0x10000;
                s->vel_y.all = 0x20000;
                sis_actor_state(s);
                assert(s->mode == out[k]);
                assert(n_15460 == 0);
                assert(s->target == TGT_POISON);
                /* AND THE SEARCH DID NOT RUN, read off the cursor: the
                 * staged chain puts a near stop at PATH + 1, so a
                 * search that ran would have moved the cursor there. */
                assert(s->path_at == PATH);
                /* AND NEITHER DID THE DRAG, read the same way: $15288's
                 * arm would have scaled this pair down to $D0D4 and
                 * $1A1A8, which is what J1b asserts it does. */
                assert(s->vel_x.all == 0x10000u);
                assert(s->vel_y.all == 0x20000u);
            }
        }

        /* N2: MODE 4 IS THE WHOLE OF ITS ARM: become a 1 and forward. */
        stage(4);
        s = actor();
        sis_actor_state(s);
        assert(s->mode == 1);
        assert(n_15460 == 1);
        assert(seen_15460[0] == SIS_OFF(s));
        assert(s->target == TGT_POISON);

        /* N3: THE WALK WITH NEITHER STOP MATCHED forwards and stops.
         * The staged path sits at cell $7F and the actor at cell 0. A
         * mode 3 STAYS a 3, which is what keeps $15670 out of it. */
        stage(3);
        s = actor();
        sis_actor_state(s);
        assert(s->mode == 3);
        assert(n_15460 == 1);
        assert(s->target == TGT_POISON);

        /* AND A MODE 0 WITH NEITHER STOP MATCHED reaches $15670,
         * because the tail tests the mode rather than the arm. */
        stage(0);
        s = actor();
        sis_actor_state(s);
        assert(n_15460 == 1);
        assert(s->target == 7);

        /* N4: REACHING THE CURRENT STOP STEPS THE CURSOR, by the stop's
         * own `next` times four from the path's BASE. Two stops here,
         * the cursor on the second, whose next is 0: the cursor goes
         * back to the first rather than forward, which is what makes
         * this a chain and not a list. */
        stage(3);
        s = actor();
        /* A CELL IS $80000 OF FIXED POINT, eight pixels of $10000, and
         * the half-cell the snap adds is $40000. */
        s->pos_x.all = 0x80000u * 3u;   /* cell 3 */
        s->pos_y.all = 0x80000u * 5u;   /* cell 5 */
        tstop(0, 0x7F, 0x7F, 0x00);     /* stop 0, nowhere near */
        tstop(1, 0x03, 0x05, 0x00);/* stop 1: cell 3,5 and next 0 */
        s->path_at = PATH + 1;
        sis_actor_state(s);
        assert(s->path_at == PATH);
        assert(s->mode == 0);           /* a 3 that matched becomes a 0 */
        assert(n_15460 == 1);
        assert(s->target == 7);         /* and the 0 reaches the tail */
        /* AND THE ANIMATION IS UNTOUCHED: only the first stop rewinds. */
        assert(s->anim == seq_list);
        assert(s->anim_home == seq_list);

        /* N5: A NEGATIVE `next` STEPS BACKWARDS, which is why the byte
         * is signed. As an unsigned byte $FF would be 255 stops forward
         * rather than one back. */
        stage(0);
        s = actor();
        s->pos_x.all = 0x80000u * 3u;
        s->pos_y.all = 0x80000u * 5u;
        tstop(0, 0x7F, 0x7F, 0x00);
        tstop(1, 0x03, 0x05, -1);/* cell 3,5 and next -1 */
        s->path_at = PATH + 1;
        sis_actor_state(s);
        assert(s->path_at == PATH - 1);

        /* N6: REACHING THE FIRST STOP REWINDS EVERYTHING, and this is
         * the only arm that touches the sequence. Seven writes, of
         * which the pacing pair and the step are the ones a port that
         * only wrote the animation would miss.
         *
         * IT DOES NOT FORWARD. The rewind arm is the one arm with no
         * $15460, and a mode 0 still reaches $15670 after it. */
        stage(0);
        s = actor();
        s->pos_x.all = 0x80000u * 3u;
        s->pos_y.all = 0x80000u * 5u;
        s->vel_x.all = 0x1234;
        s->vel_y.all = 0x5678;
        s->tick = 9;
        s->rate = 9;
        s->step = -3;
        tstop(0, 0x03, 0x05, 0x01);     /* cell 3,5 and next 1 */
        s->path_at = PATH;
        sis_actor_state(s);
        assert(s->anim_home == sis_anim_rest);
        assert(s->anim == sis_anim_rest);
        assert(s->vel_x.all == 0);
        assert(s->vel_y.all == 0);
        assert(s->step == 1);
        assert(s->tick == 0);
        assert(s->rate == 2);
        assert(s->path_at == PATH + 1);
        assert(n_15460 == 0);
        assert(s->target == 7);

        /* AND ONLY ONCE. A record already showing the rest sequence
         * falls to the second arm, which is what $151C6's compare is
         * for: without it the arm would clear the velocity on every
         * frame the actor stood on its first stop. */
        stage(0);
        s = actor();
        s->pos_x.all = 0x80000u * 3u;
        s->pos_y.all = 0x80000u * 5u;
        /* THE ARRAY AND NOT ATARI'S ADDRESS, because the arm compares
         * against our own: staged as a literal this case stops being
         * the one the comment describes and falls to the first arm. */
        s->anim_home = sis_anim_rest;
        s->vel_x.all = 0x1234;
        s->step = -3;
        tstop(0, 0x03, 0x05, 0x01);
        s->path_at = PATH;
        sis_actor_state(s);
        assert(s->vel_x.all == 0x1234);
        assert(s->step == -3);
        assert(n_15460 == 1);

        /* N7: MODE 2 UNDOES A STEP THAT CHANGED THE GROUND, and which
         * way it changed picks the mode. The stub answers a higher arc
         * the second time, so this is the mode 1 side. */
        stage(2);
        s = actor();
        s->pos_x.all = 0x40000;
        s->pos_y.all = 0x80000;
        s->vel_x.all = 0x10000;
        s->vel_y.all = 0x20000;
        s->ground.all = 0x20000;
        ground_first = 0x30000;
        sis_actor_state(s);
        assert(s->vel_x.all == 0xD0D4u);
        assert(s->vel_y.all == 0x1A1A8u);
        assert(s->mode == 1);
        assert(s->pos_x.all == 0x40000);
        assert(s->pos_y.all == 0x80000);
        assert(s->ground.all == 0x20000);
        assert(n_15460 == 1);

        /* AND A LOWER ARC IS A MODE 4, the other half of the same
         * test. A port comparing the other way round swaps these two. */
        stage(2);
        s = actor();
        s->vel_x.all = 0x10000;
        s->ground.all = 0x30000;
        ground_first = 0x20000;
        sis_actor_state(s);
        assert(s->mode == 4);

        /* AND AN UNCHANGED ARC KEEPS THE STEP. The position stays
         * moved, the mode stays 2, and the record goes on walking.
         *
         * THE STEP IS OF THE DRAGGED VELOCITY, not the staged one, and
         * this case read $50000 while the drag was a counting stub.
         * $25E7C runs first and scales $10000 to $E400, which is g1 of
         * diff_25e7c.rhai, so the position lands $1C00 short of where a
         * port that stepped before dragging would put it. */
        stage(2);
        s = actor();
        s->pos_x.all = 0x40000;
        s->vel_x.all = 0x10000;
        s->ground.all = 0x30000;
        ground_first = 0x30000;
        sis_actor_state(s);
        assert(s->mode == 2);
        assert(s->vel_x.all == 0xE400u);
        assert(s->pos_x.all == 0x4E400u);

        /* N8: A MODE 2 WITH NO VELOCITY NEVER STEPS. $15288 tests both
         * longs after $25E7C has had its say, so the call happens either
         * way and the move does not. */
        stage(2);
        s = actor();
        s->pos_x.all = 0x40000;
        sis_actor_state(s);
        /* THE CALL IS NOT OBSERVABLE HERE, deliberately: the whole point
         * of the case is a zero velocity pair, and $25E7C scales zero to
         * zero. N6 above is the same arm with a pair to scale. */
        assert(s->mode == 4);
        assert(s->pos_x.all == 0x40000);
        assert(n_publish == 0);
        assert(n_ground == 0);

        /* N9: THE CHASE CATCHES A TARGET INSIDE $70, and the catch
         * moves the MARBLE onto the actor rather than the other way
         * round. A metric that close needs both axes inside four
         * cells: $10000 of difference is a sixteenth of one. */
        stage(1);
        s = actor();
        s->target = 0;
        s->pos_x.all = 0x40000;
        s->pos_y.all = 0x80000;
        t = target();
        t->pos_x.all = 0x41000;
        t->pos_y.all = 0x81000;
        sis_actor_state(s);
        assert(s->mode == 5);
        assert(t->mode == 7);
        assert(t->pos_x.all == 0x40000);
        assert(t->pos_y.all == 0x80000);
        assert(n_cue == 1 && cue[0] == 0x33);
        assert(n_15460 == 1);

        /* N10: AND AN AXIS BEYOND $100 CELLS IS REJECTED BEFORE THE
         * METRIC, which is a separate test from the $C0 one: this arm
         * writes no velocity at all. $101000 shifts down to $101. */
        stage(1);
        s = actor();
        s->target = 0;
        t = target();
        t->pos_x.all = 0x101000;
        t->vel_x.all = 0x9999;
        sis_actor_state(s);
        assert(s->mode == 6);
        assert(t->vel_x.all == 0x9999);
        assert(n_cue == 0);
        assert(n_15460 == 1);

        /* N11: BETWEEN $70 AND $BF THE ACTOR STEERS THE MARBLE, and the
         * velocity goes on the TARGET. A difference of $64000 shifts
         * down to $64 on one axis and 0 on the other, whose metric is
         * $64 - too close - so both axes carry $50000: $50 and $50 give
         * $50 + ($50 >> 3) * 3 = $50 + $1E = $6E. Still too close.
         * $60000 each gives $60 + $24 = $84, which steers. */
        stage(1);
        s = actor();
        s->target = 0;
        t = target();
        t->pos_x.all = 0x60000;
        t->pos_y.all = 0x60000;
        sis_actor_state(s);
        assert(s->mode == 6);
        assert(n_cue == 0);
        /* $60000 over $84 is $BA2 truncated, and $400 times that shifted
         * down 4 is $BA2 * $40 = $2E880. BOTH AXES, the two being equal
         * here, which is also what says the port divides each by the
         * metric rather than one by the other. */
        assert(t->vel_x.all == 0x2E880);
        assert(t->vel_y.all == 0x2E880);

        /* AND AT $C0 IT GIVES UP. $80000 on each axis gives a metric of
         * $80 + ($80 >> 3) * 3 = $B0, which still steers; $90000 gives
         * $90 + $36 = $C6, which does not. The pair is what pins the
         * threshold rather than either row alone. */
        stage(1);
        s = actor();
        s->target = 0;
        t = target();
        t->pos_x.all = 0x90000;
        t->pos_y.all = 0x90000;
        t->vel_x.all = 0x9999;
        sis_actor_state(s);
        assert(s->mode == 6);
        assert(t->vel_x.all == 0x9999);

        /* N11b: BOTH THRESHOLDS AT THEIR EXACT EDGE, which the rows
         * above leave open: every one of them is well clear of a limit,
         * so a port testing `<=` where the ROM tests `<` passes all of
         * them. These four are the pairs either side of each bound.
         *
         * $52000 on both axes gives $52 + ($52 >> 3) * 3 = $70, and
         * $51000 gives $6F. $70 does NOT catch - $15386's `ble` jumps
         * away when the constant is less than or equal - so the first
         * steers and the second collects.
         *
         * $8D000 gives $8D + $33 = $C0 and $8C000 gives $BF. $C0 does
         * NOT steer, $153B6 being a `bge`, so the first writes no
         * velocity and the second does. */
        {
            static const struct {
                uint32_t pos;
                uint8_t mode;      /* 5 is a catch, 6 is anything else */
                int steered;
            } edge[] = {
                { 0x51000u, 5u, 0 },   /* $6F: inside the catch */
                { 0x52000u, 6u, 1 },   /* $70: not, and steers */
                { 0x8C000u, 6u, 1 },   /* $BF: the last that steers */
                { 0x8D000u, 6u, 0 },   /* $C0: the first that does not */
            };
            unsigned k;

            for (k = 0; k != sizeof edge / sizeof edge[0]; k++) {
                stage(1);
                s = actor();
                s->target = 0;
                t = target();
                t->pos_x.all = edge[k].pos;
                t->pos_y.all = edge[k].pos;
                t->vel_x.all = 0x9999;
                sis_actor_state(s);
                assert(s->mode == edge[k].mode);
                assert(n_cue == (edge[k].mode == 5u ? 1 : 0));
                if (edge[k].steered) {
                    assert(t->vel_x.all != 0x9999);
                } else if (edge[k].mode == 6u) {
                    assert(t->vel_x.all == 0x9999);
                }
            }
        }

        /* N12: MODES 5 AND 6 SNAP TO THE CELL CENTER. Anywhere in a
         * cell lands at its middle, which is what the mask and the add
         * together do: a port that only masked would land at the edge
         * and one that only added would drift. */
        {
            static const struct {
                uint32_t from;
                uint32_t want;
            } anywhere[] = {
                { 0u,        0x40000u },  /* the cell's own start */
                { 1u,        0x40000u },
                { 0x40000u,  0x40000u },  /* already at the middle */
                { 0x7FFFFu,  0x40000u },  /* the last unit in the cell */
                { 0x80000u,  0xC0000u },  /* and the next cell over */
            };
            unsigned k;

            for (k = 0; k != sizeof anywhere / sizeof anywhere[0]; k++) {
                stage(6);
                s = actor();
                s->pos_x.all = anywhere[k].from;
                s->pos_y.all = anywhere[k].from;
                sis_actor_state(s);
                assert(s->pos_x.all == anywhere[k].want);
                assert(s->pos_y.all == anywhere[k].want);
                assert(s->mode == 3);
                /* AND THE SEARCH RAN AND FOUND STOP 1. Stop 0 sits at
                 * cell $7F, which loses to the $400 threshold from
                 * anywhere on the grid, so the answer being PATH + 1
                 * says both that the search ran and that it preferred
                 * the near stop over the first one. */
                assert(s->path_at == PATH + 1);
                assert(n_15460 == 1);
                /* AND A MODE 6 COLLECTS NOTHING. */
                assert(n_rspawn == 0);
                assert(n_15884 == 0);
            }
        }

        /* N13: AND ONLY A MODE 5 COLLECTS. The same snap, plus the
         * three calls that hand the marble over, in a record the
         * machine reaches through the target index rather than through
         * its own pointer. */
        stage(5);
        s = actor();
        s->target = 0;
        s->pos_x.all = 0x40001u;
        t = target();
        sis_actor_state(s);
        assert(s->pos_x.all == 0x40000u);
        assert(s->mode == 3);
        assert(n_15884 == 1);
        assert(t->countdown == 0x65);
        assert(n_rspawn == 1);
        assert(rspawn_rec == SIS_OFF(t));
        assert(rspawn_op == 4);
        assert(s->path_at == PATH + 1);
        assert(n_15460 == 1);
    }

    /* ---- O: $14DEC, the nearest stop ------------------------------- */
    {
        struct sis_actor_rec *s;

        /* THE EXPECTED ANSWER IS WORKED OUT FROM THE CHAIN, not from the
         * routine: walk the stops, score each with the octagonal metric,
         * and keep the first strictly below the running best. Written
         * here as a loop over the same data the port reads, so a port
         * that scored the axes the other way round, or that let a tie
         * displace the leader, disagrees with it. */
        static const int8_t chain[][2] = {
            { 0x7F, 0x7F },   /* far: loses to the threshold */
            { 0x02, 0x02 },
            { 0x01, 0x05 },
            { 0x00, 0x00 },
            { 0x05, 0x01 },   /* the mirror of stop 2, same distance */
            { 0x03, 0x03 },
        };
        unsigned n_stops = sizeof chain / sizeof chain[0];

        /* O1: THE WHOLE CHAIN, FROM EVERY CELL ON THE GRID. The actor's
         * cell comes off the position shifted right nineteen, so each
         * case sets a position inside the cell it names. */
        {
            int col;
            int row;
            int seen_won = 0;
            int seen_none = 0;

            for (col = 0; col != 16; col++) {
                for (row = 0; row != 16; row++) {
                    uint32_t best = 0x400u;
                    const struct sis_waypoint *want = NULL;
                    int found = 0;
                    unsigned k;

                    stage(3);
                    s = actor();
                    s->pos_x.all = (uint32_t)col << 19;
                    s->pos_y.all = (uint32_t)row << 19;
                    for (k = 0; k != n_stops; k++) {
                        tstop(k, chain[k][0], chain[k][1], 0);
                    }
                    tstop(n_stops, -1, -1, -1);
                    s->path_at = PATH_POISON;

                    for (k = 0; k != n_stops; k++) {
                        uint16_t ax = (uint16_t)(
                            (uint16_t)abs(col - chain[k][0]) << 4);
                        uint16_t ay = (uint16_t)(
                            (uint16_t)abs(row - chain[k][1]) << 4);
                        uint32_t d = ax > ay
                            ? (uint16_t)((uint16_t)(ay >> 3) * 3u + ax)
                            : (uint16_t)((uint16_t)(ax >> 3) * 3u + ay);

                        if (d < best) {
                            best = d;
                            want = PATH + k;
                            found = 1;
                        }
                    }

                    sis_actor_nearstop(s);
                    if (found) {
                        assert(s->path_at == want);
                        seen_won++;
                    } else {
                        /* OUR CHOICE, NOT ATARI'S. $14E88 would store an
                         * uninitialized D6 here; actor.c says why no
                         * call reaches it with Atari's data and why the
                         * board differential cannot hold a vector for
                         * it. The $5A is what says the field was left. */
                        assert(s->path_at == PATH_POISON);
                        seen_none++;
                    }
                }
            }

            /* AND SOMETHING WAS FOUND SOMEWHERE. A chain whose every
             * stop lost would agree with a port that searched nothing. */
            assert(seen_won == 256);
            assert(seen_none == 0);
        }

        /* O2: A TIE DOES NOT DISPLACE THE LEADER. Stops 2 and 4 are
         * mirror images, so an actor on the diagonal is the same
         * distance from both; $14E7C keeps the first. A port using
         * `<=` passes O1 at every cell off the diagonal and fails here. */
        {
            stage(3);
            s = actor();
            s->pos_x.all = 3u << 19;
            s->pos_y.all = 3u << 19;
            tstop(0, 0x05, 0x01, 0x00);
            tstop(1, 0x01, 0x05, 0x00);
            tstop(2, 0xFF, 0xFF, -1);
            sis_actor_nearstop(s);
            assert(s->path_at == PATH);

            /* AND THE OTHER WAY ROUND, so the row is not passing on
             * which cell happens to come first in the chain. */
            stage(3);
            s = actor();
            s->pos_x.all = 3u << 19;
            s->pos_y.all = 3u << 19;
            tstop(0, 0x01, 0x05, 0x00);
            tstop(1, 0x05, 0x01, 0x00);
            tstop(2, 0xFF, 0xFF, -1);
            sis_actor_nearstop(s);
            assert(s->path_at == PATH);
        }

        /* O3: EITHER BYTE ENDS THE CHAIN, which is two `cmpi.b`s at
         * $14E12 and $14E1A and not one test of a word. A port testing
         * only the first byte walks into the stop past each of these. */
        {
            static const int8_t ends[][2] = {
                { -1, 0 },   /* x alone */
                { 0, -1 },   /* y alone */
                { -1, -1 },
            };
            unsigned k;

            for (k = 0; k != sizeof ends / sizeof ends[0]; k++) {
                stage(3);
                s = actor();
                s->pos_x.all = 0;
                s->pos_y.all = 0;
                tstop(0, 0x02, 0x02, 0x00);
                tstop(1, ends[k][0], ends[k][1], 0);
                /* A stop at the actor's own cell PAST the end, which a
                 * walk that ran on would pick over stop 0. */
                tstop(2, 0x00, 0x00, 0x00);
                tstop(3, 0xFF, 0xFF, -1);
                s->path_at = NULL;
                sis_actor_nearstop(s);
                assert(s->path_at == PATH);
            }
        }

        /* O4: A NEGATIVE CELL IS A CELL. The shift is arithmetic and the
         * stop bytes are signed, so a path may run through negative
         * cells; a port shifting logically puts the actor eight thousand
         * tiles out.
         *
         * THE STOP HAS TO BE AT A HIGHER CELL THAN THE ACTOR, which
         * cost this group a teeth test to learn. A logical shift reads
         * the cell as 8192 plus the true one, and the distance to a stop
         * BELOW it comes out 8192 larger: times sixteen that is 131072,
         * which is zero in the sixteen bits the score is kept in, so a
         * stop at the actor's own cell still scores 0 and still wins.
         * Only a stop ABOVE the actor turns the distance into 8192 minus
         * the true one, whose low sixteen bits are enormous. The first
         * version of this row put the stop at the actor's own cell and
         * passed with the shift broken. */
        {
            stage(3);
            s = actor();
            s->pos_x.all = (uint32_t)(-3 * (1 << 19));
            s->pos_y.all = (uint32_t)(-2 * (1 << 19));
            tstop(0, 0x7F, 0x7F, 0x00);
            tstop(1, 0xFD, 0xFE, 0x00);  /* cell (-3, -2), its own */
            tstop(2, 0xFF, 0xFF, -1);
            s->path_at = NULL;
            sis_actor_nearstop(s);
            assert(s->path_at == PATH + 1);

            /* AND THE ONE THAT ACTUALLY CATCHES THE SHIFT: the actor
             * at cell (-5, -5) and the stop three above it at (-2, -2).
             * Cell -1 cannot be used for either, $FF being the chain's
             * own terminator, which is the other thing this row learned
             * the hard way. */
            stage(3);
            s = actor();
            s->pos_x.all = (uint32_t)(-5 * (1 << 19));
            s->pos_y.all = (uint32_t)(-5 * (1 << 19));
            tstop(0, 0x7F, 0x7F, 0x00);
            tstop(1, 0xFE, 0xFE, 0x00);  /* cell (-2, -2) */
            tstop(2, 0xFF, 0xFF, -1);
            s->path_at = NULL;
            sis_actor_nearstop(s);
            assert(s->path_at == PATH + 1);
        }

        /* O5: AND THE THRESHOLD IS REACHABLE, from a cell far enough out
         * that every stop loses. This is the arm O1 reports it never
         * took, and the one place the divergence is visible. */
        {
            stage(3);
            s = actor();
            s->pos_x.all = 0;
            s->pos_y.all = 0;
            tstop(0, 0x7F, 0x7F, 0x00);
            tstop(1, 0xFF, 0xFF, -1);
            s->path_at = PATH_POISON;
            sis_actor_nearstop(s);
            assert(s->path_at == PATH_POISON);

            /* AND AN EMPTY CHAIN IS THE SAME ANSWER. */
            stage(3);
            s = actor();
            tstop(0, 0xFF, 0xFF, -1);
            s->path_at = PATH_POISON;
            sis_actor_nearstop(s);
            assert(s->path_at == PATH_POISON);
        }
    }

    /* ---- P: $25E7C's drag, against the board, row by row ----------- */
    {
        /* EVERY EXPECTED VALUE HERE WAS MEASURED ON ATARI'S BOARD, by
         * planting a call at $25E7C the way diff_25e7c.rhai does and
         * reading the pair back. None of them is recomputed from this
         * port's arithmetic, which is the only reason the table is
         * evidence rather than a restatement.
         *
         * WHAT IT COVERS THAT THE DIFFERENTIAL DOES NOT: the five mode
         * arms AT ONE INPUT, so they are compared to each other and not
         * only to themselves; every value of the three-bit interpolation
         * fraction at one band; the curve's flat tail, its last entry,
         * and the four-bit mask WRAPPING past it; and the axis
         * comparison, by handing it one pair and then the same pair
         * swapped.
         *
         * THE FLOOR AT $100 IS NOT IN HERE BECAUSE IT CANNOT BE. The
         * magnitude is at least the larger axis, so a magnitude under
         * $100 means both velocities are under $100, and $25FA6 shifts
         * each of them right eight before the multiply: the answer is
         * zero whatever the factor. The floor's whole job is keeping
         * $25F88's divisor off zero, and the only way to see it is to
         * remove it, which turns the two smallest rows below into a
         * divide by zero that UBSan stops the run on. */
        static const struct {
            uint32_t vx;
            uint32_t vy;
            int32_t mode;
            uint32_t want_x;
            uint32_t want_y;
            const char *what;
        } drag[] = {
    { 0x00010000u, 0x00008000u, 0, 0x0000F884u, 0x00007C42u,
      "the four arms at one input, mode 0" },
    { 0x00010000u, 0x00008000u, 2, 0x0000E218u, 0x0000710Cu,
      "mode 2" },
    { 0x00010000u, 0x00008000u, 3, 0x0000DAA0u, 0x00007C42u,
      "mode 3, the asymmetric one" },
    { 0x00010000u, 0x00008000u, 4, 0x000101DCu, 0x000080EEu,
      "mode 4, which adds" },
    { 0x00010000u, 0x00008000u, 7, 0x0000F884u, 0x00007C42u,
      "mode 7, which is the default arm" },
    { 0x00040000u, 0x00000000u, 0, 0x0003B000u, 0x00000000u,
      "band 8, the flat tail's first entry" },
    { 0x0007C000u, 0x00000000u, 0, 0x00076FF5u, 0x00000000u,
      "band 15, which reads the 17th word" },
    { 0x00080000u, 0x00000000u, 0, 0x0007FE00u, 0x00000000u,
      "band wraps to 0: the mask is four bits" },
    { 0x00088000u, 0x00000000u, 0, 0x00087BE2u, 0x00000000u,
      "and on to band 1, still wrapped" },
    { 0x00010000u, 0x00000000u, 0, 0x0000F900u, 0x00000000u,
      "fraction 0 at band 2" },
    { 0x00011000u, 0x00000000u, 0, 0x0001085Du, 0x00000000u,
      "fraction 1" },
    { 0x00012000u, 0x00000000u, 0, 0x000117BDu, 0x00000000u,
      "fraction 2" },
    { 0x00013000u, 0x00000000u, 0, 0x0001271Cu, 0x00000000u,
      "fraction 3" },
    { 0x00014000u, 0x00000000u, 0, 0x0001367Du, 0x00000000u,
      "fraction 4" },
    { 0x00015000u, 0x00000000u, 0, 0x000145DEu, 0x00000000u,
      "fraction 5" },
    { 0x00016000u, 0x00000000u, 0, 0x0001553Cu, 0x00000000u,
      "fraction 6" },
    { 0x00017000u, 0x00000000u, 0, 0x0001649Cu, 0x00000000u,
      "fraction 7, the last before band 3" },
    { 0xFFFF0000u, 0xFFFE0000u, 2, 0xFFFF2F2Cu, 0xFFFE5E58u,
      "both axes negative" },
    { 0xFFFF8000u, 0x00008000u, 3, 0xFFFF92A4u, 0x00007C44u,
      "mode 3 with the signs mixed" },
    { 0x00020000u, 0x00010000u, 0, 0x0001E868u, 0x0000F434u,
      "x the larger axis" },
    { 0x00010000u, 0x00020000u, 0, 0x0000F434u, 0x0001E868u,
      "y the larger, the same pair swapped" },
    { 0x000000FFu, 0x00000000u, 0, 0x00000000u, 0x00000000u,
      "just under the $100 floor" },
    { 0x00000100u, 0x00000000u, 0, 0x00000000u, 0x00000000u,
      "and exactly on it" },
            /* AND THE WORD TRUNCATION IN THE MAGNITUDE, which needs a
             * velocity whose smaller axis reaches $80000: $25EA6 keeps
             * only the word of the axis shifted right three, so $10000
             * becomes zero and the smaller axis stops counting
             * altogether. A long multiply moves the magnitude into curve
             * band 6 and answers $7DD00. It has to be this velocity: at
             * $400000 the same break passes, the band staying 0 either
             * way and the factor being a ratio. */
            { 0x00080000u, 0x00080000u, 0, 0x0007FE00u, 0x0007FE00u,
              "the word truncation zeroes the smaller axis" },
            { 0x00090000u, 0x00088000u, 0, 0x0008F748u, 0x000877C4u,
              "and an unequal pair just above it" },
            /* And the divu overflow, which is diff_25e7c.rhai's g3: the
             * quotient will not fit in sixteen bits, so the 68010 leaves
             * the dividend where the answer would have gone and the low
             * word of it becomes the factor. A C divide that answered
             * here reports something else entirely. */
            { 0x01010000u, 0x00000000u, 0, 0x00010000u, 0x00000000u,
              "the quotient overflows and the dividend stays" },
        };
        unsigned r;

        for (r = 0; r != sizeof drag / sizeof drag[0]; r++) {
            struct sis_actor_rec *d;

            stage(1);
            d = actor();
            d->vel_x.all = drag[r].vx;
            d->vel_y.all = drag[r].vy;
            sis_actor_drag(d, drag[r].mode);
            if (d->vel_x.all != drag[r].want_x
                || d->vel_y.all != drag[r].want_y) {
                printf("drag row %u (%s): got %08lX %08lX, want %08lX %08lX\n",
                       r, drag[r].what, (unsigned long)d->vel_x.all,
                       (unsigned long)d->vel_y.all,
                       (unsigned long)drag[r].want_x,
                       (unsigned long)drag[r].want_y);
            }
            assert(d->vel_x.all == drag[r].want_x);
            assert(d->vel_y.all == drag[r].want_y);
        }

        /* P2: AND THE DEFAULT ARM IS THE SAME ARITHMETIC AS MODE 0, read
         * off two rows of the table rather than asserted twice. Rows 0
         * and 4 are the same input under modes 0 and 7, so a port that
         * gave the default arm its own expression would have to make
         * them differ. */
        assert(drag[0].want_x == drag[4].want_x);
        assert(drag[0].want_y == drag[4].want_y);
        assert(drag[0].mode != drag[4].mode);

        /* P3: AND THE AXES ARE COMPARED, not added: the swapped pair's
         * answers are the first pair's, swapped. A magnitude that read
         * the x axis as the larger unconditionally would answer the same
         * way twice. */
        assert(drag[19].want_x == drag[20].want_y);
        assert(drag[19].want_y == drag[20].want_x);
        assert(drag[19].vx == drag[20].vy);
        assert(drag[19].vy == drag[20].vx);

        /* P4: AND THE CURVE'S TAIL IS FLAT WHERE THE WRAP LEAVES IT, so
         * the band mask being four bits is visible in the table and not
         * only in the comment: the $80000 row answers from band 0, which
         * takes LESS off than band 8 does, so its result is a larger
         * fraction of its input than the $40000 row's is of that one. */
        assert(drag[5].want_x == 0x0003B000u);
        assert(drag[7].want_x == 0x0007FE00u);

        /* P5: AND THE FLOOR'S OWN ROW. The pair just under $100 needs
         * $25F08 to have run, because without it $25F86 shifts a
         * magnitude of $FF right eight and divides by the zero that
         * leaves. The row at exactly $100 is its control: it answers the
         * same way and does not need the floor at all. */
        assert(drag[21].vx == 0x000000FFu);
        assert(drag[22].vx == 0x00000100u);
        assert(drag[21].want_x == 0 && drag[22].want_x == 0);
    }

    /* ---- Q: $15670's target search, filter by filter ---------------- */
    {
        /* stage() already leaves one valid candidate out of band, which
         * is what the groups above read. These cases break one thing at
         * a time and watch +$56 stay at zero.
         *
         * THE WITNESS IS THE SAME ONE EVERY CASE USES: the index 7 that
         * only the staged player carries. A case that passes because the
         * routine returned early and a case that passes because it never
         * ran look identical from +$56, so every case here pairs its
         * break with the unbroken call the group opens with. */
        struct sis_actor_rec *q;
        unsigned f;

        /* Q1: THE CONTROL. Unbroken, the search finds the player and
         * records it, and does NOT touch the mode or the tail: $400 is
         * outside the $180 to $280 band. */
        stage(0);
        q = actor();
        q->mode = 0;
        n_15460 = 0;
        sis_actor_target(q);
        assert(q->target == 7);
        assert(q->mode == 0);
        assert(n_15460 == 0);

        /* Q2: EACH OF THE FIVE FILTERS, one at a time. The velocity sum
         * is tested as a SIGNED long against $C000, so $C000 itself
         * fails and $C001 passes: the ROM's `ble` is inclusive. */
        for (f = 0; f != 6u; f++) {
            stage(0);
            q = actor();
            q->mode = 0;
            switch (f) {
            case 0:
                sis_slots[0].status = 0;            /* +$18 must be 1 */
                break;
            case 1:
                sis_slots[0].region = 1;            /* must match +$1B */
                break;
            case 2:
                sis_slots[0].vel_x.all = 0x6000;    /* sum exactly $C000 */
                sis_slots[0].vel_y.all = 0x6000;
                break;
            case 3:
                sis_slots[0].support_state = 2;     /* +$36 of 2 is out */
                break;
            case 4:
                sis_slots[0].mode = 3;              /* not 0, 1 or 5 */
                break;
            default:
                sis_nslots = 0;                     /* nothing to walk */
                break;
            }
            sis_actor_target(q);
            assert(q->target == TGT_POISON);
            assert(q->mode == 0);
        }

        /* Q3: AND THE SUM'S OTHER SIDE. One unit over $C000 passes, so
         * the pair above is a boundary and not a disabled candidate. */
        stage(0);
        q = actor();
        q->mode = 0;
        sis_slots[0].vel_x.all = 0x6000;
        sis_slots[0].vel_y.all = 0x6001;
        sis_actor_target(q);
        assert(q->target == 7);

        /* Q4: THE OTHER THREE MODES THAT PASS. 1 and 5 join 0, and 2
         * and 4 do not, which is the shape of $156E4's three compares
         * rather than a range. */
        {
            static const struct {
                uint8_t mode;
                int pass;
            } modes[] = { { 0, 1 }, { 1, 1 }, { 2, 0 }, { 3, 0 },
                          { 4, 0 }, { 5, 1 }, { 6, 0 } };
            unsigned i;

            for (i = 0; i != sizeof modes / sizeof modes[0]; i++) {
                stage(0);
                q = actor();
                q->mode = 0;
                sis_slots[0].mode = modes[i].mode;
                sis_actor_target(q);
                assert(q->target == (modes[i].pass ? 7 : TGT_POISON));
            }
        }

        /* Q5: A CLAIM BY ANY OTHER ACTOR DROPS THE CANDIDATE, and it
         * takes all three conditions: live, in mode 1, and holding this
         * player's own index. Each of the other three slots claims in
         * turn, so the loop is read over its whole range and not only at
         * its first entry. */
        {
            unsigned slot;

            for (slot = 1u; slot != SIS_ACTORREC_COUNT; slot++) {
                stage(0);
                q = actor();
                q->mode = 0;
                sis_actorrec[slot].status = 1;
                sis_actorrec[slot].mode = 1;
                sis_actorrec[slot].target = 7;
                sis_actor_target(q);
                assert(q->target == TGT_POISON);

                /* AND EACH CONDITION ON ITS OWN IS NOT ENOUGH. */
                stage(0);
                q = actor();
                q->mode = 0;
                sis_actorrec[slot].status = 0;
                sis_actorrec[slot].mode = 1;
                sis_actorrec[slot].target = 7;
                sis_actor_target(q);
                assert(q->target == 7);

                stage(0);
                q = actor();
                q->mode = 0;
                sis_actorrec[slot].status = 1;
                sis_actorrec[slot].mode = 2;
                sis_actorrec[slot].target = 7;
                sis_actor_target(q);
                assert(q->target == 7);

                stage(0);
                q = actor();
                q->mode = 0;
                sis_actorrec[slot].status = 1;
                sis_actorrec[slot].mode = 1;
                sis_actorrec[slot].target = 6;
                sis_actor_target(q);
                assert(q->target == 7);
            }
        }

        /* Q6: AND THE ACTOR DOES NOT CLAIM AGAINST ITSELF. $1570A skips
         * the subject by ADDRESS, so a subject that is itself live, in
         * mode 1 and already holding index 7 still finds the player.
         * Comparing by index instead would drop it. */
        stage(0);
        q = actor();
        q->mode = 1;
        q->target = 7;
        sis_actor_target(q);
        assert(q->target == 7);

        /* Q7: THE BAND, read at three distances from the one metric.
         * $400 is outside, $200 inside, and $100 below, and only the one
         * inside writes the mode and runs the tail. */
        {
            static const struct {
                uint32_t at;
                int inside;
            } band[] = { { 0x100000u, 0 }, { 0x200000u, 1 },
                         { 0x280000u, 0 }, { 0x400000u, 0 },
                         { 0x181000u, 1 }, { 0x27F000u, 1 } };
            unsigned i;

            for (i = 0; i != sizeof band / sizeof band[0]; i++) {
                stage(0);
                q = actor();
                q->mode = 0;
                n_15460 = 0;
                sis_slots[0].pos_x.all = band[i].at;
                sis_actor_target(q);
                /* The index lands either way: $1585A writes it before
                 * the band is tested at all. */
                assert(q->target == 7);
                assert(q->mode == (band[i].inside ? 1u : 0u));
                assert(n_15460 == (band[i].inside ? 1 : 0));
            }
        }

        /* Q8: A CLAIM ON ONE OF TWO LEAVES THE OTHER, and leaves the
         * tie-break out of it. Actor 1 holds index 0, so slot 0 is
         * claimed, one candidate survives and $15FE6 is not consulted.
         *
         * IT DOES NOT TEST "THE LAST CANDIDATE WINS", and nothing can:
         * two unclaimed candidates is the very condition that sends the
         * routine to the tie-break, which overwrites whichever one the
         * walk chose. actor.c records that where the code is. */
        stage(0);
        q = actor();
        q->mode = 0;
        sis_nslots = 2;
        sis_slots[1] = sis_slots[0];
        sis_slots[1].index = 9;
        sis_slots[0].index = 0;
        sis_actorrec[1].status = 1;
        sis_actorrec[1].mode = 1;
        sis_actorrec[1].target = 0;
        sis_actor_target(q);
        assert(q->target == 9);

        /* Q9: AND WITH NEITHER CLAIMED THE TIE-BREAK DOES RUN, which is
         * sis_player_ahead now rather than a stub answering zero. The
         * two slots are copies, so the pair ties, the answer is 0 and
         * $1578E reads that as slot 0.
         *
         * THE ACTOR CHASES THE TRAILING PLAYER. $15FE6 is asked as
         * (slot 1, slot 0), so a 1 means slot 0 is AHEAD and $15792
         * takes slot 1. The two halves below are the two directions,
         * which the stub could not reach: with only one answer coming
         * back, Q9 read the wiring and not the choice. */
        stage(0);
        q = actor();
        q->mode = 0;
        sis_nslots = 2;
        sis_slots[1] = sis_slots[0];
        sis_slots[1].index = 9;
        sis_slots[0].index = 3;
        sis_actor_target(q);
        assert(q->target == 3);

        /* SLOT 0 AHEAD ON THE CELL SUM, so the actor takes slot 1.
         *
         * THE SUM AND NOT THE REGION, because the region is one of the
         * five candidacy filters: moving either slot out of the actor's
         * region drops it from the walk entirely and the tie-break never
         * runs. The position feeds nothing but the distance, which
         * decides the mode and not the candidacy. */
        stage(0);
        q = actor();
        q->mode = 0;
        sis_nslots = 2;
        sis_slots[1] = sis_slots[0];
        sis_slots[1].index = 9;
        sis_slots[0].index = 3;
        sis_slots[0].pos_x.all = 0x00080000u;
        sis_slots[1].pos_x.all = 0x00400000u;
        sis_actor_target(q);
        assert(q->target == 9);

        /* AND SLOT 1 AHEAD, so it takes slot 0 instead. */
        stage(0);
        q = actor();
        q->mode = 0;
        sis_nslots = 2;
        sis_slots[1] = sis_slots[0];
        sis_slots[1].index = 9;
        sis_slots[0].index = 3;
        sis_slots[0].pos_x.all = 0x00400000u;
        sis_slots[1].pos_x.all = 0x00080000u;
        sis_actor_target(q);
        assert(q->target == 3);

        /* Q10: AND NOT WITH TWO PLAYERS AND ONLY ONE CANDIDATE. The
         * routine's own counter has to reach zero, which takes two
         * unclaimed slots; one leaves it at 1 and the walk's own winner
         * stands. */
        stage(0);
        q = actor();
        q->mode = 0;
        sis_nslots = 2;
        sis_slots[1] = sis_slots[0];
        sis_slots[1].index = 9;
        sis_slots[1].status = 0;
        sis_actor_target(q);
        assert(q->target == 7);
    }

    /* ---- R: $14C46's spawn and removal, band by band --------------- */
    {
        /* LEVEL 1 IS THE ONE WITH ENTRIES, and its three are what these
         * cases read: (5, $1E, $2260A, region 3), (5, $1F, $22642,
         * region 3) and (6, $22, $2267A, region 4). The transcription in
         * atari-assets/ is the ROM's and diff_14c46.rhai's r1 vector,
         * written against the board before this port existed, asserts
         * the third of them to the byte.
         *
         * THE RECORD A SPAWN LANDS IN IS sis_actor_free's ANSWER, which
         * stage() leaves as record 3: it memsets the four, so all four
         * are free and the last of them wins. A second entry firing in
         * the same call therefore lands in record 2, and these cases
         * read both. */
        struct sis_actor_rec *r;
        const struct sis_actor_rec *r2;

        /* R1: A BAND REACHING THE LOW EDGE FROM OUTSIDE SPAWNS. Band 5
         * is entry 0's low edge and entry 1's; coming from 0, both are
         * outside, so TWO entries fire and take two records, 3 then 2.
         * The stub this case used to run against had one slot and saw
         * the second entry overwrite the first. */
        stage(0);
        sis_level = 1;
        r2 = &sis_actorrec[2];
        r = &sis_actorrec[3];
        /* POISONED FIRST, or the sight assertion below proves nothing:
         * stage() memsets the image, so five zero words agree with a
         * spawn that cleared none of them. */
        {
            unsigned si;

            for (si = 0; si != 5u; si++) {
                r->sight[si].first = 0x3C3C;
            }
        }
        sis_actor_spawn(0, 5);
        assert(n_mob_add == 2);
        assert(mob_add_type == 4);
        /* ENTRY 0 TOOK RECORD 3 and entry 1 took record 2, in that
         * order, which is the allocator's rule read through the walk:
         * $2260A is the first list entry's chain and $22642 the
         * second's. A first-free allocator would reverse these. */
        /* THE CHAINS ARE CARRIED, so the claim is which ENTRY each record
         * took and not which address: the first entry's chain was
         * $2260A and the second's $22642, and tools/romdata.py is what
         * checks those two arrays still come from there. */
        assert(r->path == sis_actspawn[1][0].path);
        assert(r->path_at == sis_actspawn[1][0].path);
        assert(r->band_hi == 0x1E);
        assert(r2->path == sis_actspawn[1][1].path);
        assert(r2->path_at == sis_actspawn[1][1].path);
        assert(r2->region == 3u);
        assert(r2->band_lo == 5);
        assert(r2->band_hi == 0x1F);
        assert(r2->status == 1u);
        assert(r->region == 3u);
        assert(r->band_lo == 5);
        assert(r->status == 1u);
        assert(r->mode == 0u);
        assert(r->vel_x.all == 0 && r->vel_y.all == 0);
        assert(r->step == 1);
        assert(r->tick == 0u);
        assert(r->rate == 2u);
        assert(r->anim == sis_anim_rest);
        assert(r->anim_home == sis_anim_rest);
        assert(r->screen.all == 0);
        /* AND ALL FIVE SIGHT TRIPLES, not just the first: $14CB2 counts
         * to 5. Clearing one passed every gate until this line. */
        {
            unsigned si;

            for (si = 0; si != 5u; si++) {
                assert(r->sight[si].first == 0);
            }
        }

        /* R2: AND THE THIRD ENTRY ALONE, which is the one the board
         * vector pins. Band 6 is its low edge and no other entry's, and
         * the position is the chain's first stop a whole tile per cell
         * with half a tile added.
         *
         * THE CHAIN NEEDS NO STAGING NOW. It used to: the stops lived
         * in the cartridge at $2267A and the host image was blank
         * there, so this case wrote the ROM's own first stop back in
         * before calling. reset_chains opens the third chain on that
         * same $3D $33, so the staging went with the address.
         * tools/romdata.py checks the cartridge's copy. */
        stage(0);
        sis_level = 1;
        r = &sis_actorrec[3];
        sis_actor_spawn(0, 6);
        assert(n_mob_add == 1);
        assert(r->path == sis_actspawn[1][2].path);
        assert(r->region == 4u);
        assert(r->band_lo == 6);
        assert(r->band_hi == 0x22);
        assert(r->pos_x.all == 0x1EC0000u);
        assert(r->pos_y.all == 0x19C0000u);

        /* R3: THE HIGH EDGE FIRES TOO, which is what makes the pair two
         * thresholds rather than a span. Band $22 is entry 2's high edge
         * and coming from $30 is outside both of them. */
        stage(0);
        sis_level = 1;
        r = &sis_actorrec[3];
        sis_actor_spawn(0x30, 0x22);
        assert(n_mob_add == 1);
        assert(r->path == sis_actspawn[1][2].path);
        assert(r->pos_x.all == 0x1EC0000u);

        /* A NEGATIVE CELL IS AN ARM NOTHING REACHES, and this case used
         * to manufacture one. $14CAA and $14CB6 do sign-extend the
         * stop's bytes, but NO CHAIN IN THE CARTRIDGE HAS A NEGATIVE
         * CELL: all 54 live stops are positive, which tools/romdata.py
         * reads and this file cannot change now the chains are carried
         * const data rather than bytes staged in the image. A board
         * differential cannot reach it either, for the same reason. So
         * the arm is unreachable with Atari's data and the case went
         * with the staging rather than keeping a witness for an arm no
         * input can enter.
         */

        /* R4: AND A MOVE FROM INSIDE DOES NOT. Band $10 is between entry
         * 2's edges, so reaching $22 from there is a move the entry has
         * already seen: nothing spawns. */
        stage(0);
        sis_level = 1;
        r = &sis_actorrec[3];
        sis_actor_spawn(0x10, 0x22);
        assert(n_mob_add == 0);
        assert(r->status == 0u);

        /* R5: AND A BAND MATCHING NEITHER EDGE DOES NOT. */
        stage(0);
        sis_level = 1;
        r = &sis_actorrec[3];
        sis_actor_spawn(0, 7);
        assert(n_mob_add == 0);
        assert(r->status == 0u);

        /* R6: AN ENTRY ALREADY OUT IS SKIPPED, which is $14C0C's whole
         * job. Record 0 is live and carries entry 2's path at +$4E, so
         * the one entry band 6 would fire is the one already out and
         * nothing is placed. */
        stage(0);
        sis_level = 1;
        r = &sis_actorrec[3];
        sis_actorrec[0].status = 1;
        sis_actorrec[0].path = sis_actspawn[1][2].path;
        sis_actor_spawn(0, 6);
        assert(n_mob_add == 0);
        assert(r->status == 0u);

        /* AND THE SAME RECORD ON ANOTHER PATH DOES NOT SKIP IT, which is
         * what keeps R6 from passing on a port that answers 1 for any
         * live record at all. */
        stage(0);
        sis_level = 1;
        r = &sis_actorrec[3];
        sis_actorrec[0].status = 1;
        sis_actorrec[0].path = sis_actspawn[1][0].path;
        sis_actor_spawn(0, 6);
        assert(n_mob_add == 1);
        assert(r->path == sis_actspawn[1][2].path);

        /* R7: A FULL TABLE PLACES NOTHING. All four records live makes
         * sis_actor_free answer NULL and the walk stops.
         *
         * IT DOES NOT READ THE ORDER OF THE TWO CALLS, and said it did
         * while $14C0C was a stub with a counter. Asking the allocator
         * first and testing the entry first place nothing either way
         * once the table is full, and so do breaking and continuing: the
         * order is a cost and not a state. See actor.c. */
        stage(0);
        sis_level = 1;
        {
            unsigned f;

            for (f = 0; f != SIS_ACTORREC_COUNT; f++) {
                sis_actorrec[f].status = 1;
            }
        }
        sis_actor_spawn(0, 6);
        assert(n_mob_add == 0);

        /* R8: A LEVEL WITH NO ENTRIES PLACES NOTHING, and tests no
         * entry either: level 0's list opens with the terminator, which
         * the loop test reads before the body. That is diff_14c46.rhai's
         * r0 on this side of the fence. */
        stage(0);
        sis_level = 0;
        r = &sis_actorrec[3];
        sis_actor_spawn(0, 5);
        assert(n_mob_add == 0);
        assert(r->status == 0u);

        /* R9: AND EVERY LEVEL'S LIST TERMINATES. Six because the game
         * has six, which romdata.h spells and this file does not
         * include. Walking all six with a
         * band that matches nothing reaches the end of each: a list
         * whose terminator the transcription lost would run off the
         * array, which ASan stops on. */
        {
            uint16_t lv;

            for (lv = 0; lv != 6u; lv++) {
                stage(0);
                sis_level = lv;
                r = actor();
                r->status = 0;
                sis_actor_spawn(0x7E, 0x7F);
                assert(n_mob_add == 0);
            }
        }

        /* R10: THE REMOVAL SWEEP, and it reads the band the record came
         * in on. Leaving the low edge downward removes; leaving the high
         * edge upward removes; anything else does not.
         *
         * THE RECORD IS sis_actorrec[0] AND NOT actor(), which is the
         * trap this group fell into first: actor() hands back a scratch
         * address of this file's own choosing while the sweep walks the
         * real array at $401302, so a record staged through actor() is
         * invisible to it and every row reported "kept". The spawn cases
         * above are the other way round, the stubbed allocator naming
         * whatever address they like. */
        {
            static const struct {
                int32_t from;
                int32_t to;
                int gone;
                const char *what;
            } sweep[] = {
                { 5, 4, 1, "off the low edge downward" },
                { 5, 6, 0, "off the low edge upward is inside" },
                { 0x1F, 0x20, 1, "off the high edge upward" },
                { 0x1F, 0x1E, 0, "off the high edge downward is inside" },
                { 6, 4, 0, "neither edge" },
                { 4, 5, 0, "arriving at the low edge" },
            };
            unsigned i;

            for (i = 0; i != sizeof sweep / sizeof sweep[0]; i++) {
                stage(0);
                sis_level = 0;          /* no entries, so only the sweep */
                actor()->status = 0;
                r = &sis_actorrec[0];
                r->status = 1;
                r->index = 2;
                r->band_lo = 5;
                r->band_hi = 0x1F;
                sis_actor_spawn(sweep[i].from, sweep[i].to);
                if (r->status != (sweep[i].gone ? 0u : 1u)) {
                    printf("sweep row %u (%s): status %u\n", i,
                           sweep[i].what, r->status);
                }
                assert(r->status == (sweep[i].gone ? 0u : 1u));
                assert(n_mob_remove == (sweep[i].gone ? 1 : 0));
                if (sweep[i].gone) {
                    assert(mob_remove_index == 2);
                }
            }
        }

        /* R11a: A STATUS THAT IS NEITHER 0 NOR 1 IS STILL REMOVED, which
         * is the whole reason $14D80 tests against ZERO rather than
         * against 1. Nothing caught that distinction until this case:
         * every other row here stages a 1 or a 0, and both readings
         * agree on those two. */
        stage(0);
        sis_level = 0;
        actor()->status = 0;
        r = &sis_actorrec[0];
        r->status = 2;
        r->index = 5;
        r->band_lo = 5;
        r->band_hi = 0x1F;
        sis_actor_spawn(5, 4);
        assert(r->status == 0u);
        assert(n_mob_remove == 1);
        assert(mob_remove_index == 5);

        /* R11: AND A DEAD RECORD IS NOT REMOVED TWICE. The sweep tests
         * the status against ZERO, so a record already cleared is passed
         * over and the motion-object call does not run again. */
        stage(0);
        sis_level = 0;
        r = &sis_actorrec[0];
        r->status = 0;
        r->band_lo = 5;
        r->band_hi = 0x1F;
        sis_actor_spawn(5, 4);
        assert(n_mob_remove == 0);

        /* R12: AND THE SWEEP COVERS ALL FOUR SLOTS, not just the one
         * actor() names: each in turn is staged alone and removed. */
        {
            unsigned slot;

            for (slot = 0; slot != SIS_ACTORREC_COUNT; slot++) {
                stage(0);
                sis_level = 0;
                actor()->status = 0;
                sis_actorrec[slot].status = 1;
                sis_actorrec[slot].index = (uint8_t)slot;
                sis_actorrec[slot].band_lo = 5;
                sis_actorrec[slot].band_hi = 0x1F;
                sis_actor_spawn(5, 4);
                assert(sis_actorrec[slot].status == 0u);
                assert(n_mob_remove == 1);
                assert(mob_remove_index == (int32_t)slot);
            }
        }

        sis_level = 0;
    }

    /* ---- U: $15FE6, is player B ahead of player A ----------------- */
    {
        /* THE ANSWER IS ABOUT THE SECOND ARGUMENT, which is the ROM's
         * order. Each case names both so the direction is readable. */
        struct sis_player_rec *pa = &sis_slots[0];
        struct sis_player_rec *pb = &sis_slots[1];

        /* U1: EQUAL IN EVERY FIELD IS NOT AHEAD. A tie answers 0, so the
         * caller's "nobody leads" and "A leads" are one answer. */
        stage(0);
        pa->status = 1;
        pb->status = 1;
        pa->region = 2;
        pb->region = 2;
        pa->pos_x.all = 0x00100000u;
        pb->pos_x.all = 0x00100000u;
        assert(sis_player_ahead(pa, pb) == 0);

        /* U2: A SMALLER CELL SUM ON B LEADS, and a larger one does not.
         * Both halves, because an inverted compare passes the first. */
        pb->pos_x.all = 0x00080000u;
        assert(sis_player_ahead(pa, pb) == 1);
        pb->pos_x.all = 0x00180000u;
        assert(sis_player_ahead(pa, pb) == 0);

        /* U3: AND THE TWO AXES ARE ADDED, not compared separately. B is
         * further along x and further back on y by more, so an x-only
         * compare would call it ahead and the sum does not. */
        pa->pos_x.all = 0x00100000u;
        pa->pos_y.all = 0x00100000u;
        pb->pos_x.all = 0x00080000u;
        pb->pos_y.all = 0x00280000u;
        assert(sis_player_ahead(pa, pb) == 0);

        /* U4: THE REGION DECIDES BEFORE THE SUM. B is well behind on the
         * sum and still leads on a smaller region. */
        pb->region = 1;
        assert(sis_player_ahead(pa, pb) == 1);
        pb->region = 3;
        assert(sis_player_ahead(pa, pb) == 0);

        /* U5: AND IT IS A SIGNED BYTE. $FF is -1, which leads a 2;
         * reading it unsigned would make it 255 and lose. */
        pa->region = 2;
        pb->region = 0xFF;
        assert(sis_player_ahead(pa, pb) == 1);
        pa->region = 0xFF;
        pb->region = 2;
        assert(sis_player_ahead(pa, pb) == 0);

        /* U6: LIVE MEANS EXACTLY 1 ON BOTH. A 2 is not live, so a player
         * mid-respawn is neither ahead nor behind. */
        pa->region = 2;
        pb->region = 1;
        assert(sis_player_ahead(pa, pb) == 1);
        pa->status = 2;
        assert(sis_player_ahead(pa, pb) == 0);
        pa->status = 1;
        pb->status = 2;
        assert(sis_player_ahead(pa, pb) == 0);
        pb->status = 0;
        assert(sis_player_ahead(pa, pb) == 0);

        /* U7: AND THE SHIFT IS ARITHMETIC. A negative position gives a
         * negative term, so B at -16 cells leads A at the origin; a
         * logical shift would make it a huge positive and lose. */
        stage(0);
        pa->status = 1;
        pb->status = 1;
        pa->region = 0;
        pb->region = 0;
        pa->pos_x.all = 0;
        pb->pos_x.all = 0xFF800000u;
        assert(sis_player_ahead(pa, pb) == 1);
    }

    /* ---- T: $14C0C, the already-out test, on its own -------------- */
    {
        struct sis_actor_spawn e;
        unsigned f;

        e.band_lo = 5;
        e.band_hi = 0x1F;
        e.path = PATH;
        e.region = 0;
        e.res_07 = 0;

        /* T1: NOTHING LIVE ANSWERS 0, whatever the records carry. */
        stage(0);
        for (f = 0; f != SIS_ACTORREC_COUNT; f++) {
            sis_actorrec[f].path = PATH;
        }
        assert(sis_actor_held(&e) == 0);

        /* T2: AND EACH RECORD IN TURN CAN BE THE HOLDER, so the walk
         * does not stop at the first dead one. */
        for (f = 0; f != SIS_ACTORREC_COUNT; f++) {
            unsigned g;

            stage(0);
            for (g = 0; g != SIS_ACTORREC_COUNT; g++) {
                sis_actorrec[g].path = PATH;
            }
            sis_actorrec[f].status = 1;
            assert(sis_actor_held(&e) == 1);
        }

        /* T3: LIVE ON ANOTHER PATH ANSWERS 0. */
        stage(0);
        for (f = 0; f != SIS_ACTORREC_COUNT; f++) {
            sis_actorrec[f].status = 1;
            sis_actorrec[f].path = PATH + 1 + f;
        }
        assert(sis_actor_held(&e) == 0);

        /* T4: AND THE TWO TESTS SPLIT ACROSS RECORDS ANSWER 0, which is
         * the case a port reading them against two different records
         * would get wrong. Record 0 is live on another path and record 1
         * is dead on this one. */
        stage(0);
        sis_actorrec[0].status = 1;
        sis_actorrec[0].path = PATH_POISON;
        sis_actorrec[1].status = 0;
        sis_actorrec[1].path = PATH;
        assert(sis_actor_held(&e) == 0);

        /* T5: THE CURSOR IS NOT WHAT IS COMPARED. A record halfway along
         * its path has +$4A somewhere else and +$4E unchanged, and still
         * matches; a port reading +$4A would let the entry out twice. */
        stage(0);
        sis_actorrec[2].status = 1;
        sis_actorrec[2].path = PATH;
        sis_actorrec[2].path_at = PATH + 1;
        assert(sis_actor_held(&e) == 1);

        /* T6: AND ANY NON-ZERO STATUS COUNTS, as $14C1C's `tst.b` says. */
        stage(0);
        sis_actorrec[3].status = 0xFF;
        sis_actorrec[3].path = PATH;
        assert(sis_actor_held(&e) == 1);
    }

    /* ---- S: $14BCE, the free record, on its own ------------------- */
    {
        unsigned f;

        /* S1: ALL FOUR FREE ANSWERS THE LAST, which is the whole of what
         * separates this from the obvious loop. $14BE4 assigns and falls
         * through where a break would leave record 0. */
        stage(0);
        assert(sis_actor_free() == &sis_actorrec[SIS_ACTORREC_COUNT - 1u]);

        /* S2: AND WITH ONLY THE FIRST FREE IT IS STILL FOUND, so the
         * walk does not stop at the first live record it meets. */
        stage(0);
        for (f = 1; f != SIS_ACTORREC_COUNT; f++) {
            sis_actorrec[f].status = 1;
        }
        assert(sis_actor_free() == &sis_actorrec[0]);

        /* S3: NONE FREE ANSWERS NOTHING. */
        stage(0);
        for (f = 0; f != SIS_ACTORREC_COUNT; f++) {
            sis_actorrec[f].status = 1;
        }
        assert(sis_actor_free() == NULL);

        /* S4: TWO FREE IN THE MIDDLE, and the later of them wins. S1 and
         * S2 both end on an end of the array, which a first-wins reading
         * and a last-wins reading disagree about only there; this one
         * puts both candidates inside. */
        stage(0);
        for (f = 0; f != SIS_ACTORREC_COUNT; f++) {
            sis_actorrec[f].status = 1;
        }
        sis_actorrec[1].status = 0;
        sis_actorrec[2].status = 0;
        assert(sis_actor_free() == &sis_actorrec[2]);

        /* S5: ANY NON-ZERO STATUS IS LIVE, not just 1. $14BE6 is a
         * `tst.b`, so a record mid-removal at 2 is not free either. */
        stage(0);
        for (f = 0; f != SIS_ACTORREC_COUNT; f++) {
            sis_actorrec[f].status = (uint8_t)(0xFFu - f);
        }
        assert(sis_actor_free() == NULL);
        sis_actorrec[1].status = 0;
        assert(sis_actor_free() == &sis_actorrec[1]);
    }

    printf("test_actor: ok\n");
    return 0;
}
