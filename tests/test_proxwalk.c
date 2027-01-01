/* Host groups for $29CCE, the walk over the drive records.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT THE BOARD ORACLES CANNOT REACH, which is most of the forty arms.
 * The ab_sub row is a real oracle for the TAIL and nothing more: in a
 * whole attract pass exactly ONE call reaches an arm, and the nine
 * records live at frame 400 carry four edge flavors the demo marble
 * never comes within eight pixels of. The differential covers the
 * windows exhaustively against Atari's own leg, and the effects rows
 * cover the arms the playthrough enters.
 *
 * NONE OF THEM CAN SEE A SOUND CUE OR A CALLEE. The two membership
 * cues at $2B19C and $2B1EE go to the sound board, which ab_sub does
 * not witness and the differential's own header rules out; the goal
 * arm's two forks want two live slots and the entry table at $1EFF6;
 * and $2648C is a port this file does not link - it lives in
 * src/heightfield.c - so only a counted stub can say whether it was
 * entered. All four are this file's subject.
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "heightfield.h"
#include "marble.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "players.h"
#include "proximity.h"
#include "proxwalk.h"
#include "recmap.h"
#include "rng.h"
#include "romcall.h"
#include "script.h"
#include "scriptdata.h"
#include "setup.h"
#include "sndcue.h"

/* BIG ENOUGH TO HOLD $1EFF6, which is the one ROM address the routine
 * reads through SIS_AT: the goal arm indexes the two-entry slot table
 * there and dereferences what it finds. A blank image would answer zero
 * and the arm would walk a null pointer. */
#define IMAGE_LEN 0x20400u
#define OTHER_AT 0x20100u
/* A FRAME AND THE LIST THAT NAMES IT, in C. These were two spare image
 * addresses inside Atari's ROM window, which is where a list and a
 * frame lived when both were bytes at an address. */
static struct sis_frame proxframe;
static const struct sis_frame *proxlist[1];
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* The callee log, one letter each, so a group can assert the whole
 * sequence rather than a count per callee. */
static char log_buf[64];
static int n_log;

static void logc(char c)
{
    if (n_log < (int)sizeof(log_buf) - 1) {
        log_buf[n_log] = c;
    }
    n_log++;
}

static int32_t cues[16];
static int n_cue;
static int16_t rand_next;
static int32_t prox_answer;
static int32_t plane_answer;
static uint32_t ground_answer;
static int32_t last_plane_which;
static int32_t last_despawn_players;
static int32_t last_impact;
static int32_t last_subop;
static const struct sis_drive_rec *last_script;

int16_t sis_rand(int32_t bound)
{
    logc('r');
    (void)bound;
    return rand_next;
}

int32_t sis_sound_request(int32_t cue)
{
    logc('q');
    if (n_cue < (int)(sizeof(cues) / sizeof(cues[0]))) {
        cues[n_cue] = cue;
    }
    n_cue++;
    return 0;
}

void sis_15884(void)
{
    logc('5');
}

/* cppcheck-suppress constParameterPointer */
void sis_script_run(struct sis_drive_rec *rec)
{
    logc('s');
    last_script = rec;
}

/* cppcheck-suppress constParameterPointer */
int32_t sis_plane_hit(struct sis_player_rec *rec,
                      const struct sis_mob_head *at, int32_t which)
{
    logc('h');
    (void)rec;
    (void)at;
    last_plane_which = which;
    return plane_answer;
}

int32_t sis_prox(const struct sis_player_rec *self, int32_t x, int32_t y,
                 int32_t radius)
{
    logc('p');
    (void)self;
    (void)x;
    (void)y;
    (void)radius;
    return prox_answer;
}

void sis_query_point(const struct sis_player_rec *rec)
{
    logc('Q');
    (void)rec;
}

uint32_t sis_ground(int32_t rebuild)
{
    logc('g');
    (void)rebuild;
    return ground_answer;
}

/* cppcheck-suppress constParameterPointer */
void sis_marble_despawn(struct sis_marble_rec *rec, int32_t players,
                        int32_t kill)
{
    logc('d');
    (void)rec;
    (void)kill;
    last_despawn_players = players;
}

/* cppcheck-suppress constParameterPointer */
void sis_impact(struct sis_player_rec *rec, int32_t amount)
{
    logc('i');
    (void)rec;
    last_impact = amount;
}

/* cppcheck-suppress constParameterPointer */
void sis_rspawn(struct sis_player_rec *rec, int32_t subop)
{
    logc('w');
    (void)rec;
    last_subop = subop;
}

/* A COUNTED STUB AND NOT THE PORT, now that $2648C is one. What this
 * file asserts is that the goal arm ENTERS it, in order, which the real
 * sis_restore_point cannot report; what the copy itself does is
 * diff_collide_leaves' subject. Linking src/heightfield.c here to get
 * the real one would drag the whole grid in for three moves. */
void sis_restore_point(struct sis_player_rec *rec)
{
    logc('2');
    (void)rec;
}

/* Clear the whole world: both slots, all 25 drive records, the six
 * published words, the three save longs and the two flags.
 *
 * EVERY NAMED CELL IS CLEARED SEPARATELY and not by the memset above
 * it. On a host build build/memmap.c gives each named RAM cell storage
 * of its own, so SIS_AT(addr) and the C name reach DIFFERENT bytes
 * where the board has them at one address: wiping the image leaves
 * sis_driverec and sis_slots exactly as the last group left them. */
static void reset(void)
{
    memset(image, 0, sizeof(image));
    memset(sis_slots, 0, sizeof(sis_slots));
    memset(sis_driverec, 0, sizeof(sis_driverec));
    sis_pub_x = 0;
    sis_pub_y = 0;
    sis_norm = 0;
    sis_tile_x = 0;
    sis_tile_y = 0;
    sis_save_x = 0;
    sis_save_y = 0;
    sis_save_gnd = 0;
    sis_bounce_x[0] = 0;
    sis_bounce_y[0] = 0;
    sis_nslots = 1;
    n_log = 0;
    log_buf[0] = '\0';
    n_cue = 0;
    rand_next = 0;
    prox_answer = 0;
    plane_answer = 0;
    ground_answer = 0;
    last_plane_which = -1;
    last_despawn_players = -1;
    last_impact = -1;
    last_subop = -1;
    last_script = NULL;
    /* $1EFF6's two entries are sis_slots[0] and [1] and the table is
     * carried, so there is nothing to stage: the other player IS
     * sis_slots[1]. The group below used to point entry 1 at a record
     * in the image instead. */
    memset(sis_slots, 0, sizeof sis_slots);
}

static const char *logs(void)
{
    log_buf[n_log < (int)sizeof(log_buf) ? n_log : (int)sizeof(log_buf) - 1]
        = '\0';
    return log_buf;
}

/* Arm drive record `i` with a flavor and a whole-pixel position. */
static struct sis_drive_rec *arm(unsigned i, uint8_t flavor, int16_t x,
                                 int16_t y)
{
    struct sis_drive_rec *d = &sis_driverec[i];

    d->status = 1u;
    d->flavor = flavor;
    d->pos_x.w.whole = x;
    d->pos_y.w.whole = y;
    return d;
}

int main(void)
{
    sis_host_image = image;

    /* GROUP A: THE GOAL, BOTH FINISHED. Two slots, the other one
     * standing on a goal of its own, and the arm hands the pair to
     * Atari's $2648C and stops both velocities dead. */
    {
        struct sis_player_rec *other;
        struct sis_drive_rec *d;

        reset();
        sis_nslots = 2u;
        other = &sis_slots[1];
        other->status = 1u;
        other->cls = 0x0Au;
        d = arm(0, 0x0Au, 0, 0);
        d->anim = sis_anim_mode8;
        d->anim_a = sis_anim_mode8;
        d->delay = 0;
        sis_slots[0].vel_x.all = 0x11111111u;
        sis_slots[0].vel_y.all = 0x22222222u;
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "2") == 0);
        assert(sis_slots[0].vel_x.all == 0u);
        assert(sis_slots[0].vel_y.all == 0u);
        /* THE CLS IS NOT SET ON THIS FORK, which is what keeps the
         * walk going past the goal: $29E94's path writes neither +$58
         * nor +$59 and zero is in the continue set. */
        assert(sis_slots[0].cls == 0u);
        assert(sis_slots[0].unk_59 == 0u);
    }

    /* GROUP B: THE GOAL, LAUNCHED. One slot, so the other-player test
     * cannot pass, and the arm throws the marble off the goal on a
     * random pair instead. */
    {
        struct sis_drive_rec *d;

        reset();
        /* FOUR AND FIVE AND NOT $40 AND $50: the window is eight
         * pixels on each axis against the published point, which
         * reset() leaves at the origin, so a record out at $40 misses
         * the arm altogether and the group reads as a silent pass. */
        d = arm(0, 0x0Au, 4, 5);
        d->anim = sis_anim_mode8;
        d->anim_a = sis_anim_mode8;
        d->pos_x.all = 0x00040000u;
        d->pos_y.all = 0x00050000u;
        sis_slots[0].ground.all = 0x3FF00000u;
        rand_next = 0x0100;
        sis_proxwalk(&sis_slots[0]);
        /* Two rand calls, the sound, the script. */
        assert(strcmp(logs(), "rr5s") == 0);
        assert(sis_slots[0].pos_x.all == 0x00040000u);
        assert(sis_slots[0].pos_y.all == 0x00050000u);
        assert(sis_slots[0].ground.all == 0x3FF00000u - 0x30000u);
        assert(sis_slots[0].unk_08.all == 0xA0000u);
        assert(sis_slots[0].vel_x.all == (uint32_t)(0x0100 - 0x1000));
        assert(sis_slots[0].vel_y.all == (uint32_t)(-0x25000 - 0x0100));
        assert(sis_slots[0].support_state == 2u);
        assert(sis_slots[0].mode == 3u);
        assert(sis_slots[0].cls == 0x0Au);
        assert(sis_slots[0].unk_59 == 0x0Fu);
        assert(sis_driverec[0].script_pc == SIS_OFF(sis_script_goal));
        assert(last_script == &sis_driverec[0]);
    }

    /* GROUP C: THE NEGATIVE RAND IS MASKED TO A WORD. $13A98 leaves
     * D0's high half alone and $29EEA reads only the low word, so a
     * negative answer arrives as a large POSITIVE subtrahend. A port
     * that sign-extended would launch the marble the other way. */
    {
        struct sis_drive_rec *d;

        reset();
        d = arm(0, 0x0Au, 0, 0);
        d->anim = sis_anim_mode8;
        d->anim_a = sis_anim_mode8;
        rand_next = -2;
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].vel_x.all == (uint32_t)(-2 - 0x1000));
        assert(sis_slots[0].vel_y.all == (uint32_t)(-0x25000 - 0xFFFE));
    }

    /* GROUP D: THE GOAL THAT HAS NOT OPENED. A shown frame list that is
     * not the record's own leaves the marble where it was saved and
     * nothing else happens: no cue, no script, no class. */
    {
        struct sis_drive_rec *d;

        reset();
        d = arm(0, 0x0Au, 0, 0);
        /* THE CURSOR AND ITS START DIFFER, which is all 1 and 2 said. */
        d->anim = sis_anim_mode8;
        d->anim_a = sis_anim_mode8 + 1;
        sis_save_x = 0xAAAA0000u;
        sis_save_y = 0xBBBB0000u;
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "") == 0);
        assert(sis_slots[0].pos_x.all == 0xAAAA0000u);
        assert(sis_slots[0].pos_y.all == 0xBBBB0000u);
        assert(sis_slots[0].cls == 0u);

        /* AND THE DELAY IS THE OTHER HALF OF THAT TEST: the lists match
         * but the countdown has not run out. */
        reset();
        d = arm(0, 0x0Au, 0, 0);
        d->anim = sis_anim_mode8;
        d->anim_a = sis_anim_mode8;
        d->delay = 1;
        sis_save_x = 0xCCCC0000u;
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "") == 0);
        assert(sis_slots[0].pos_x.all == 0xCCCC0000u);
    }

    /* GROUP E: THE FOUR CUE EDGES. $43 on the way in to the nine-flavor
     * set, $44 on the way out, and silence when both ends are on the
     * same side of it. NOTHING ELSE IN THE SUITE SEES THESE. */
    {
        unsigned k;
        /* entry cls, the flavor to mark, the cue expected or 0 */
        static const struct {
            uint8_t entry;
            uint8_t flavor;
            int32_t cue;
        } rows[] = {
            { 0x00u, 0x17u, 0x43 },   /* out of the set into it */
            { 0x10u, 0x17u, 0 },      /* in the set and still in it */
            { 0x10u, 0x00u, 0x44 },   /* in the set and out of it */
            { 0x00u, 0x00u, 0 },      /* out of it both ends */
            /* $3B IS IN THE CONTINUE SET AND NOT IN THE CUE SET, which
             * is the whole reason the two are separate functions: a
             * port that reused one list cues $43 here. */
            { 0x00u, 0x3Bu, 0 },
            { 0x10u, 0x3Bu, 0x44 },
        };

        for (k = 0; k < sizeof(rows) / sizeof(rows[0]); k++) {
            reset();
            if (rows[k].flavor != 0u) {
                struct sis_drive_rec *d = arm(0, rows[k].flavor, 0, 0);

                d->ground.all = 0u;
            }
            sis_slots[0].cls = rows[k].entry;
            sis_proxwalk(&sis_slots[0]);
            if (rows[k].cue == 0) {
                assert(n_cue == 0);
            } else {
                assert(n_cue == 1);
                assert(cues[0] == rows[k].cue);
            }
        }
    }

    /* GROUP F: THE CONTINUE SET ENDS THE WALK. Record 0 marks with a
     * flavor outside it, so record 1 is never looked at; move the same
     * pair of flavors the other way round and record 1 marks. */
    {
        reset();
        arm(0, 0x05u, 0, 0);          /* $05 writes the flags, not cls */
        arm(1, 0x17u, 0, 0);
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].cls == 0x17u);

        reset();
        /* $12 marks $12, which is NOT in the continue set. */
        sis_norm = 0x3F50;
        arm(0, 0x12u, 0, 0);
        arm(1, 0x17u, 0, 0);
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].cls == 0x12u);
    }

    /* GROUP G: THE $12 ARM'S THREE HEIGHT FORKS AND ITS PLAYER TEST.
     * $3F78 and up hands the record to the plane walker and RETURNS on
     * a non-zero answer, which skips the cue pair and the flag
     * consumption both. */
    {
        reset();
        sis_norm = 0x3F80;
        plane_answer = 1;
        arm(0, 0x12u, 0, 0);
        sis_bounce_x[0] = 1u;
        sis_save_x = 0x77770000u;
        sis_slots[0].pos_x.all = 0x11110000u;
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "h") == 0);
        assert(last_plane_which == 0);
        /* THE EARLY RETURN SKIPS THE RESTORE, which is the one thing
         * that distinguishes it from a break: the flag stays raised and
         * the position is untouched. */
        assert(sis_slots[0].pos_x.all == 0x11110000u);
        assert(sis_bounce_x[0] == 1u);

        /* A zero answer falls through to the walk's own tail, and there
         * the raised flag IS consumed. */
        reset();
        sis_norm = 0x3F80;
        plane_answer = 0;
        arm(0, 0x12u, 0, 0);
        sis_bounce_x[0] = 1u;
        sis_save_x = 0x77770000u;
        sis_slots[0].pos_x.all = 0x11110000u;
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].pos_x.all == 0x77770000u);

        /* $3F60 to $3F77 stops the marble dead instead. */
        reset();
        sis_norm = 0x3F70;
        arm(0, 0x12u, 0, 0);
        sis_slots[0].vel_x.all = 0x1234u;
        sis_slots[0].vel_y.all = 0x5678u;
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "") == 0);
        assert(sis_slots[0].vel_x.all == 0u);
        assert(sis_slots[0].vel_y.all == 0u);

        /* Below $3F60 a PLAYER is launched: the column sis_prox picks
         * and the whole chain behind it. */
        reset();
        sis_norm = 0x3F50;
        prox_answer = 0;
        ground_answer = 0x4ABC0000u;
        arm(0, 0x12u, 0, 0);
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "pQg5q") == 0);
        assert(sis_slots[0].pos_x.all == 0x020C0000u);
        assert(sis_slots[0].pos_y.all == 0x02640000u);
        assert(sis_slots[0].ground.all == 0x4ABC0000u);
        assert(sis_slots[0].mode == 3u);
        assert(sis_slots[0].unk_59 == 0x12u);
        assert(cues[0] == 0x35);

        /* A NON-ZERO sis_prox TAKES THE OTHER COLUMN. */
        reset();
        sis_norm = 0x3F50;
        prox_answer = 1;
        arm(0, 0x12u, 0, 0);
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].pos_x.all == 0x02040000u);

        /* AND A RECORD THAT IS NOT A PLAYER SLOT IS SIMPLY TAKEN OUT.
         * No board oracle can reach this: attract and the playthrough
         * both call the routine with a slot. */
        reset();
        sis_norm = 0x3F50;
        arm(0, 0x12u, 0, 0);
        sis_proxwalk(SIS_AS(struct sis_player_rec, OTHER_AT));
        assert(strcmp(logs(), "d") == 0);
        assert(last_despawn_players == 1);
    }

    /* GROUP H: THE TWO STEERING WALLS' NEAR END, which takes the
     * record's INDEX as the class rather than its flavor: the only
     * place in the routine that does. */
    {
        struct sis_drive_rec *d;

        reset();
        d = arm(0, 0x0Bu, 4, -12);
        d->mode = 1u;
        d->index = 0x5Au;
        d->anim_a = sis_anim_22016;
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].mode == 0x0Au);
        assert(sis_slots[0].countdown == 0x20u);
        assert(sis_slots[0].cls == 0x5Au);

        reset();
        d = arm(0, 0x0Du, -12, 4);
        d->mode = 1u;
        d->index = 0x5Bu;
        d->anim_a = sis_anim_220a6;
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].cls == 0x5Bu);

        /* THE ANIMATION GATE IS THE WHOLE ARM. The same fixture with
         * any other frame list runs nothing at all. */
        reset();
        d = arm(0, 0x0Bu, 4, -12);
        d->mode = 1u;
        d->index = 0x5Au;
        /* ONE ENTRY IN, not four bytes in: the list has three. */
        d->anim_a = sis_anim_22016 + 1;
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].cls == 0u);
        assert(sis_slots[0].mode == 0u);

        /* And so is the mode: a record in mode 0 is not a wall yet. */
        reset();
        d = arm(0, 0x0Bu, 4, -12);
        d->mode = 0u;
        d->anim_a = sis_anim_22016;
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].mode == 0u);
    }

    /* GROUP I: THE WALL'S FAR END, both of its forks. A marble that was
     * already inside the window last frame is respawned; one that has
     * just crossed in bounces. */
    {
        struct sis_drive_rec *d;

        reset();
        sis_norm = 0x3F00;
        sis_save_gnd = 0x3F000000u;
        sis_save_x = 0x00000000u;
        sis_save_y = 0x00000000u;
        d = arm(0, 0x0Bu, 4, 4);
        d->mode = 1u;
        d->anim_a = sis_anim_22016;
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "w") == 0);
        assert(last_subop == 4);
        assert(sis_slots[0].countdown == 0x65u);

        /* THE SAVED GROUND IS READ AS A WORD, its whole part: a saved
         * ground at or past $3FC4 takes the bounce instead, and a port
         * reading the long would compare $3FC40000 against $3FC4. */
        reset();
        sis_norm = 0x3F00;
        sis_save_gnd = 0x3FC40000u;
        d = arm(0, 0x0Bu, 4, 4);
        d->mode = 1u;
        d->anim_a = sis_anim_22016;
        sis_slots[0].pos_x.all = 0x11110000u;
        sis_slots[0].pos_y.all = 0x22220000u;
        sis_slots[0].vel_x.all = 0x100u;
        sis_slots[0].vel_y.all = 0x200u;
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "") == 0);
        /* Both flags were raised, so both halves of the tail ran. */
        assert(sis_slots[0].pos_x.all == 0u);
        assert(sis_slots[0].pos_y.all == 0u);
        assert(sis_slots[0].vel_x.all == (uint32_t)-0x100);
        assert(sis_slots[0].vel_y.all == (uint32_t)-0x200);
    }

    /* GROUP J: THE EATER'S WINDOW COMES OUT OF THE SPRITE. Four extent
     * bytes, each widened SIGNED and negated, and the pull is a unit
     * vector on the opposite of the offset pair scaled by 64. */
    {
        struct sis_drive_rec *d;
        struct sis_frame *f;

        reset();
        f = &proxframe;
        f->off_x = 0;
        f->off_y = 0;
        f->ext_x = -3;
        f->ext_y = -3;
        proxlist[0] = &proxframe;
        d = arm(0, 0x0Cu, 1, 1);
        d->mode = 1u;
        d->anim = proxlist;
        sis_slots[0].mode = 0u;
        sis_proxwalk(&sis_slots[0]);
        /* The cue, then the impact. */
        assert(strcmp(logs(), "qi") == 0);
        assert(cues[0] == 0x39);
        assert(sis_slots[0].mode == 1u);
        assert(sis_slots[0].countdown == 0x3Cu);
        assert(sis_slots[0].drag == 0u);
        assert(sis_slots[0].anim_rate == 2u);
        assert(sis_slots[0].script_5A == sis_anim_caught);
        assert(last_impact == 0);

        /* A MARBLE ALREADY IN MODE 1 IS PULLED WITHOUT THE CUE, which
         * is what stops the sound repeating every frame it is held. */
        reset();
        f = &proxframe;
        f->ext_x = -3;
        f->ext_y = -3;
        proxlist[0] = &proxframe;
        d = arm(0, 0x0Cu, 1, 1);
        d->mode = 1u;
        d->anim = proxlist;
        sis_slots[0].mode = 1u;
        sis_slots[0].script_5A = sis_anim_mode8;
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "i") == 0);
        assert(sis_slots[0].script_5A == sis_anim_mode8);

        /* A ZERO METRIC ANSWERS $1000 AND 0, not a pair of zeros: a
         * marble exactly four pixels short of the anchor on both axes
         * is pushed along +x. This is the one divide arm in the
         * routine that does not fall back to zero. */
        reset();
        f = &proxframe;
        f->off_x = 4;
        f->off_y = 4;
        f->ext_x = 8;
        f->ext_y = 8;
        proxlist[0] = &proxframe;
        d = arm(0, 0x0Cu, -4, -4);
        d->mode = 1u;
        d->anim = proxlist;
        sis_slots[0].mode = 1u;
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].vel_x.all == (uint32_t)(0x1000 << 6));
        assert(sis_slots[0].vel_y.all == 0u);
    }

    /* GROUP K: THE $22 ARM'S COIN FLIP, both branches and both
     * sis_prox answers, which is four outcomes from two bits. It is
     * also the only arm that publishes the ground it computed. */
    {
        unsigned k;
        static const struct {
            int16_t flip;
            int32_t prox;
            uint32_t want_x;
        } rows[] = {
            { 1, 0, 0x02DC0000u },
            { 1, 1, 0x02AC0000u },
            { 0, 0, 0x02AC0000u },
            { 0, 1, 0x02DC0000u },
        };

        for (k = 0; k < sizeof(rows) / sizeof(rows[0]); k++) {
            reset();
            sis_norm = 0x3FA0;
            sis_tile_x = (uint16_t)-1;
            sis_tile_y = (uint16_t)-1;
            rand_next = rows[k].flip;
            prox_answer = rows[k].prox;
            ground_answer = 0x4CCC0000u;
            arm(0, 0x22u, 0, 0);
            sis_proxwalk(&sis_slots[0]);
            assert(sis_slots[0].pos_x.all == rows[k].want_x);
            assert(sis_slots[0].pos_y.all == 0x02B00000u);
            assert(sis_save_gnd == 0x4CCC0000u);
            assert(cues[n_cue - 1] == 0x36);
        }

        /* Below the ceiling it climbs instead, and $3F74 EXACTLY lifts
         * the arc by two on top of that. */
        reset();
        sis_norm = 0x3F90;
        sis_tile_x = (uint16_t)-1;
        sis_tile_y = (uint16_t)-1;
        arm(0, 0x22u, 0, 0);
        sis_slots[0].ground.all = 0x40000000u;
        sis_proxwalk(&sis_slots[0]);
        assert(strcmp(logs(), "") == 0);
        assert(sis_slots[0].ground.all == 0x40000000u);
        assert(sis_slots[0].unk_08.all == 0x9000u);
        assert(sis_slots[0].support_state == 2u);

        reset();
        sis_norm = 0x3F74;
        sis_tile_x = (uint16_t)-1;
        sis_tile_y = (uint16_t)-1;
        arm(0, 0x22u, 0, 0);
        sis_slots[0].ground.all = 0x40000000u;
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].ground.all == 0x40020000u);
    }

    /* GROUP L: A DEAD RECORD CANNOT END THE WALK. $29D48 jumps past
     * the break test rather than to it, so a record with status 0 sits
     * between two live ones and changes nothing. */
    {
        reset();
        sis_driverec[0].status = 0u;
        sis_driverec[0].flavor = 0x12u;
        arm(5, 0x17u, 0, 0);
        sis_slots[0].cls = 0x10u;
        sis_proxwalk(&sis_slots[0]);
        assert(sis_slots[0].cls == 0x17u);
        /* The entry cls was in the cue set and so is the final one, so
         * the edge did not fire. */
        assert(n_cue == 0);
    }

    printf("test_proxwalk: ok\n");
    return 0;
}
