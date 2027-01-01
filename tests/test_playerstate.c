/* test_playerstate.c - $253EC's arms on the host, and above all the
 * FOUR THE BOARD CANNOT REACH.
 *
 * A breakpoint on $253EC enters it 855 times over attract's frames 200
 * to 3152 and 5745 times over the full playthrough's first 14026. Those
 * two runs between them reach modes 0 through 6 and 9. MODES 7, 8, $A
 * AND $B ARE REACHED BY NEITHER, so the effects rows that cover the
 * rest cannot cover these, and a staged board vector cannot reach arm
 * $A at all: its drive record arrives through the ROM table at $1F016,
 * which no vector can repoint. A host image can stage that table.
 *
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "playerstate.h"

/* THE HEADERS ARE HERE FOR THE STUBS, not for the port: each stub below
 * replaces a real function, and -Wmissing-prototypes wants the genuine
 * declaration in scope so a stub whose signature has drifted from the
 * routine it stands in for fails to build rather than silently taking
 * different arguments. */
#include "acid.h"
#include "anim.h"
#include "membus.h"
#include "memmap.h"
#include "mobrec.h"
#include "orient.h"
#include "players.h"
#include "proximity.h"
#include "recmap.h"
#include "roll.h"
#include "romcall.h"
#include "romdata.h"
#include "score.h"
#include "screenpos.h"
#include "script.h"
#include "scriptdata.h"
#include "setup.h"
#include "sight.h"
#include "sndcue.h"
#include "speed.h"

#define IMAGE_LEN 0x402000
static uint8_t image[IMAGE_LEN];
extern uint8_t *sis_host_image;

/* The slot lives in the image, at an address clear of every cell the
 * port names. The drive record does not: see drive() below. */
#define SLOT_ADDR 0x400800u

/* EVERY STUB BELOW TAKES A WRITABLE RECORD AND MOST OF THEM ONLY READ
 * IT, which cppcheck reports once per stub. The signature is not the
 * stub's to choose: it has to match the real declaration, because
 * -Wmissing-prototypes is what catches a stub that has drifted from the
 * routine it stands in for, and the routines do write. $176D2 stores
 * both position longs at $17746 and $1774E; $12896 advances the drive
 * record's script counter; $121B8, $17F66 and $25FC2 are the roll chain
 * and write the slot every call. Narrowing any of them here would trade
 * a real check for a quiet linter.
 * One suppression per stub below, because cppcheck 2.22's
 * inline reader does not honor the file-level form. */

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

/* WHAT THE UNPORTED CALLEE ANSWERS IS THE TEST'S TO CHOOSE, which is
 * the whole point of arms 4 and $B: each forks on it. ARM $A FORKS ON
 * THE REAL ROUTINE NOW - $13D38 is sis_trail_step - so the cases below
 * steer it with the count at +$57 rather than with an answer, which is
 * the same lever the board has. */
static int32_t ans_prox;

/* cppcheck-suppress constParameterPointer */
void sis_anim_step(struct sis_player_rec *rec) { note("anim", rec->mode); }
/* cppcheck-suppress constParameterPointer */
void sis_mark_footing(struct sis_player_rec *rec) { note("foot", rec->mode); }
/* cppcheck-suppress constParameterPointer */
void sis_roll_accel(struct sis_player_rec *rec) { note("accel", rec->mode); }
/* cppcheck-suppress constParameterPointer */
void sis_roll_frame(struct sis_player_rec *rec) { note("frame", rec->mode); }
/* cppcheck-suppress constParameterPointer */
void sis_roll_chase(struct sis_player_rec *rec) { note("chase", rec->mode); }
/* cppcheck-suppress constParameterPointer */
void sis_orient(struct sis_player_rec *rec) { note("orient", rec->mode); }
/* cppcheck-suppress constParameterPointer */
void sis_gate(struct sis_player_rec *rec) { note("gate", rec->mode); }
void sis_15884(void) { note("s15884", 0); }
void sis_award(struct sis_player_rec *rec, int32_t award)
{
    (void)rec;
    note("award", award);
}
void sis_rspawn(struct sis_player_rec *rec, int32_t subop)
{
    (void)rec;
    note("rspawn", subop);
}
void sis_screen_track(struct sis_player_rec *rec, int32_t refresh)
{
    (void)rec;
    note("track", refresh);
}
/* cppcheck-suppress constParameterPointer */
void sis_script_run(struct sis_drive_rec *rec)
{
    note("script", (int32_t)rec->flavor);
}
int32_t sis_sound_request(int32_t cue)
{
    note("cue", cue);
    return 0;
}
int32_t sis_prox(const struct sis_player_rec *self, int32_t x, int32_t y,
                 int32_t radius)
{
    (void)self;
    (void)x;
    (void)y;
    note("prox", radius);
    return ans_prox;
}
/* cppcheck-suppress constParameterPointer */
void sis_acid_pull(struct sis_player_rec *rec) { note("r176d2", rec->mode); }

static struct sis_player_rec *slot(void)
{
    return (struct sis_player_rec *)(void *)SIS_AT(SLOT_ADDR);
}

/* THE DRIVE RECORD IS THE TYPED ARRAY'S, not an address in the image.
 * sis_drivetab is our own .rodata, one &sis_driverec[i] per entry, so a
 * slot's class indexes memmap.c's array directly and no staged table
 * entry can redirect it: the `at_put32(SIS_DRIVETAB_ADDR + 3 * 4, ...)`
 * each vector below used to open with aimed the cartridge's copy at the
 * image, which the port no longer reads. The class still picks the
 * entry; three is the one every vector here picks. */
#define DRIVE_INDEX 3

static struct sis_drive_rec *drive(void)
{
    return &sis_driverec[DRIVE_INDEX];
}

static void reset(uint8_t mode)
{
    memset(&image[SLOT_ADDR], 0, 0x100);
    memset(sis_driverec, 0, sizeof sis_driverec);
    n_log = 0;
    ans_prox = 0;
    slot()->mode = mode;
}

static int called(const char *name)
{
    for (int i = 0; i < n_log && i < MAXLOG; ++i) {
        if (strcmp(log_name[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

static int32_t arg_of(const char *name)
{
    for (int i = 0; i < n_log && i < MAXLOG; ++i) {
        if (strcmp(log_name[i], name) == 0) {
            return log_arg[i];
        }
    }
    return -0x7FFFFFFF;
}

int main(void)
{
    sis_host_image = image;

    /* A: ARM 7, which neither run reaches. Two statements, and the
     * second is the one worth pinning: the shadow flag goes down
     * whatever it held. */
    reset(7);
    slot()->shadow = 1;
    sis_player_step(slot());
    assert(called("foot"));
    assert(slot()->shadow == 0);
    assert(!called("frame"));

    /* B: ARM 8's SLOW HALF. The drag counts down and only its reaching
     * zero reloads 9, steps the clock UP by one and spends a tick of
     * the countdown. */
    reset(8);
    slot()->drag = 2;
    slot()->countdown = 5;
    slot()->timer.secs = 100;
    sis_player_step(slot());
    assert(slot()->drag == 1);
    assert(slot()->countdown == 5);
    assert(slot()->timer.secs == 100);

    reset(8);
    slot()->drag = 1;
    slot()->countdown = 5;
    slot()->timer.secs = 100;
    sis_player_step(slot());
    assert(slot()->drag == 9);
    assert(slot()->countdown == 4);
    assert(slot()->timer.secs == 101);

    /* C: ARM 8's FRAME WALK. Every other call advances the animation
     * pointer by four, and the tick that does it resets to zero. */
    reset(8);
    slot()->drag = 5;
    slot()->countdown = 3;
    slot()->anim = sis_anim_mode8;
    slot()->res_D0[0] = 0;
    sis_player_step(slot());
    assert(slot()->res_D0[0] == 1);
    assert(slot()->anim == sis_anim_mode8);
    sis_player_step(slot());
    assert(slot()->res_D0[0] == 0);
    assert(slot()->anim == sis_anim_mode8 + 1);

    /* D: ARM 8's TEARDOWN. The countdown reaching zero is what ends
     * the animation, and it ends it with an award of $10. */
    reset(8);
    slot()->drag = 1;
    slot()->countdown = 1;
    slot()->unk_D1 = 1;
    sis_player_step(slot());
    assert(slot()->countdown == 0);
    assert(slot()->mode == 0);
    assert(slot()->unk_D1 == 0);
    assert(arg_of("award") == 0x10);
    /* The three display calls run on BOTH forks, after the fork. */
    assert(called("track") && called("orient") && called("gate"));

    /* E: ARM $B, the other reader of $13ADE. A zero answer leaves the
     * slot alone; a non-zero one arms the respawn.
     *
     * IT DRIVES THE REAL RING NOW. $13ADE used to be a stub here that
     * answered whatever the case set, and the arm was reached by
     * setting that answer. sis_ring_step is ours, so the answer comes
     * from the counter instead: the routine decrements +$57 whatever
     * it held and answers 1 only when that reaches zero. A count of 7
     * cannot arm the respawn and a count of 1 must.
     *
     * That also means the first case can no longer assert the counter
     * is UNTOUCHED - the stub left it alone and the real routine does
     * not. It steps down, which is the better witness of the two. */
    reset(0x0B);
    slot()->countdown = 7;
    sis_player_step(slot());
    assert(slot()->countdown == 6);
    assert(slot()->shadow == 1);
    assert(!called("rspawn"));

    reset(0x0B);
    slot()->countdown = 1;
    sis_player_step(slot());
    assert(slot()->countdown == 0x65);
    assert(arg_of("rspawn") == 4);

    /* F: ARM $A, WHICH NO BOARD VECTOR CAN REACH. The drive record
     * arrives through $1F016 indexed by the slot's class, so staging
     * that table is what makes the arm testable at all. */
    reset(0x0A);
    slot()->cls = DRIVE_INDEX;
    slot()->countdown = 2;
    sis_player_step(slot());
    /* THE TRAIL ITSELF IS THE WITNESS, there being no stub to log: it
     * sets +$1C on every call and steps the count down. */
    assert(slot()->shadow == 1);
    assert(slot()->countdown == 1);
    assert(slot()->mode == 0x0A);
    assert(!called("script"));

    /* G: the same arm with the eat confirmed, on the flavor that takes
     * the FIRST script. */
    reset(0x0A);
    slot()->cls = DRIVE_INDEX;
    slot()->losses = 2;
    slot()->countdown = 1;
    drive()->flavor = 0x0B;
    drive()->region = 0x1E;
    sis_player_step(slot());
    assert(drive()->script_pc == SIS_OFF(sis_script_kill0b));
    assert(called("script"));
    assert(slot()->mode == 4);
    assert(slot()->losses == 3);
    assert(slot()->countdown == 0x65);
    assert(slot()->script_5A == 0);

    /* H: and the other flavor takes the other script. src/region.c
     * plants the same two entries, and both files used to spell them
     * as cartridge addresses; what pins them against Atari's image now
     * is scriptgen's verify_port_entries, not a literal here. */
    reset(0x0A);
    slot()->cls = DRIVE_INDEX;
    slot()->countdown = 1;
    drive()->flavor = 0x0C;
    drive()->region = 0x1E;
    sis_player_step(slot());
    assert(drive()->script_pc == SIS_OFF(sis_script_kill0d));

    /* I: THE SIGNED CLASS, RETIRED WITH THE TABLE IT WATCHED. $25658 is
     * `move.b` then `ext.w` and `ext.l`, so a class of $FF indexes the
     * entry BEFORE the table rather than entry 255, and this vector
     * proved it by staging a record four bytes under the cartridge's
     * base and watching the port find it.
     *
     * NEITHER INDEX EXISTS ANY MORE. sis_drivetab is a 25-entry array of
     * our own now, so -1 and 255 are both outside it and reading either
     * is undefined rather than "whatever Atari linked next door" - every
     * value that told the signed read from the unsigned one is out of
     * bounds BOTH ways, so there is nothing left for a vector to see.
     * The port still casts to int8_t, so the arithmetic is unchanged;
     * what went away is any way to watch it from here.
     *
     * NAME THE EDIT THAT WOULD MAKE THIS FAIL: there is none, which is
     * why the vector is gone rather than weakened into one that passes
     * whatever the port does. An in-range class is covered by F to J
     * above, and tools/romdata.py is what pins the table's 25 entries
     * onto sis_driverec. */

    /* J: THE CUE COMES FROM THE DRIVE RECORD'S REGION, not the slot's,
     * and the bias is what encodes the ROM's `(region - $1E) * 4`. */
    reset(0x0A);
    slot()->cls = DRIVE_INDEX;
    slot()->region = 0x20;
    slot()->countdown = 1;
    drive()->flavor = 0x0B;
    drive()->region = 0x1F;
    sis_player_step(slot());
    assert(arg_of("cue") == (int32_t)sis_regioncue[0x1F - SIS_CUE_ORIGIN]);

    /* K: the arm ends on a second cue of $3C, after the script. */
    assert(n_log >= 3);
    assert(strcmp(log_name[n_log - 1], "cue") == 0);
    assert(log_arg[n_log - 1] == 0x3C);

    /* L: THE OSCILLATOR'S WRAP IS THE BEHAVIOR. $25440 is a byte add
     * with no widening, so a nudge of 1 on a step of $7F lands at -128
     * and the lower clamp catches it on the same call. */
    reset(1);
    slot()->flag_d8 = 1;
    slot()->col_bias = 0x7F;
    slot()->unk_69 = 1;
    sis_player_step(slot());
    assert(slot()->col_bias == -0x16);
    assert(slot()->unk_69 == 1);

    /* M: the gate turns ITSELF off. Past 40 the pulse cursor goes to
     * $FF, which is off, and +$D8 clears so none of this runs again. */
    reset(1);
    slot()->flag_d8 = 1;
    slot()->col_bias = 1;
    slot()->unk_69 = 0;
    slot()->pulse_slow = 0x28;
    sis_player_step(slot());
    assert(slot()->pulse_slow == 0xFFu);
    assert(slot()->flag_d8 == 0);

    /* N: AN ODD NUDGE IS THE CONDITION, not a positive one: $2546E is
     * `btst.b #0`. A nudge of -21 is odd and steps the cursor. */
    reset(1);
    slot()->flag_d8 = 1;
    slot()->col_bias = -21;
    slot()->unk_69 = 0;
    slot()->pulse_slow = 3;
    sis_player_step(slot());
    assert(slot()->pulse_slow == 4);

    reset(1);
    slot()->flag_d8 = 1;
    slot()->col_bias = -20;
    slot()->unk_69 = 0;
    slot()->pulse_slow = 3;
    sis_player_step(slot());
    assert(slot()->pulse_slow == 3);

    /* O: ARM 0's FORK, which the board differential also pins, here
     * for the field the two readings of Ghidra's pointer arithmetic
     * disagree about: the guard is +$36 and NOT the oscillator's
     * +$D8, and a live +$36 keeps arm 0 on the common path. */
    reset(0);
    slot()->unk_CB = 1;
    slot()->support_state = 1;
    slot()->cls = 0;
    sis_player_step(slot());
    assert(slot()->mode == 0);
    assert(called("foot") && called("accel") && called("frame"));

    reset(0);
    slot()->unk_CB = 1;
    slot()->support_state = 0;
    slot()->cls = 0x34;
    sis_player_step(slot());
    assert(slot()->mode == 8);
    assert(slot()->anim == sis_anim_mode8);
    assert(arg_of("cue") == 0x53);
    assert(slot()->unk_D1 == 1);
    assert(slot()->drag == 9 && slot()->countdown == 10);

    /* P: a class outside the three keeps arm 0 on the common path
     * however clear the other two guards are. */
    reset(0);
    slot()->unk_CB = 1;
    slot()->support_state = 0;
    slot()->cls = 0x36;
    sis_player_step(slot());
    assert(slot()->mode == 0);
    assert(called("frame"));

    /* Q: OUT OF RANGE RETURNS, touching nothing. $25492 and $2549E
     * bound the mode through an address register.
     *
     * THIS DOES NOT PIN THE CAST'S SIGN, and saying it did would be a
     * check that cannot fail: reading the mode as unsigned maps $FF to
     * 255 where signed maps it to -1, and a C switch sends both to
     * `default`. No mode value separates the two readings, so the
     * int8_t in the port is faithful transcription rather than
     * something a test here can condemn. What these two vectors do
     * catch is a missing bound: an arm that ran for $FF or $0C would
     * log a call. */
    reset(0xFF);
    slot()->shadow = 1;
    sis_player_step(slot());
    assert(n_log == 0);
    assert(slot()->shadow == 1);

    reset(0x0C);
    sis_player_step(slot());
    assert(n_log == 0);

    printf("test_playerstate: ok\n");
    return 0;
}
