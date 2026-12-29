/* $1BC88, on the host: the pairing rules and the push.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WHAT NO BOARD ORACLE CAN SEE HERE. The cue goes to $FE0000, a hardware
 * latch the effects oracle does not compare, so WHICH of the two cues a
 * pair earns is invisible to every gate in the suite. These cases count
 * the requests and read back the ids.
 *
 * AND WHAT THE DIFFERENTIAL CANNOT REACH. diff_1bc88 compares the port
 * against Atari's routine, so it can only assert where both agree; it
 * cannot assert what the ROM itself never does. The push table's last
 * entry is the case: a velocity whose integer part is 7 reads
 * sis_bump_push[7], and the only board input that would ask for an index
 * past the table is one the speed cap bars. These cases drive the whole
 * table from the host, where reading past it is a fault rather than a
 * neighboring word.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bump.h"

#include "marble.h"
#include "setup.h"
#include "speed.h"   /* for the stub's prototype: $160D4 is ours */

#include "membus.h"
#include "mobrec.h"
#include "players.h"
#include "recmap.h"
#include "romcall.h" /* for the stubs' prototypes */
#include "romdata.h"
#include "sndcue.h"

static int fails;

static int cues;
static int32_t last_cue;
static int stuns;
static int despawns;
static int rspawns;
static int silences;

/* $158AC ANSWERS NOW, for $117B2's coin path. Nothing here
 * reads it, so the stub gives the suppressed path's 0. */
int32_t sis_sound_request(int32_t id)
{
    cues++;
    last_cue = id;
    return 0;
}

void sis_retarget(struct sis_marble_rec *rec)
{
    (void)rec;
    stuns++;
}

void sis_marble_despawn(struct sis_marble_rec *rec, int32_t players,
                        int32_t kill)
{
    (void)rec;
    (void)players;
    (void)kill;
    despawns++;
}

void sis_rspawn(struct sis_player_rec *rec, int32_t subop)
{
    (void)rec;
    (void)subop;
    rspawns++;
}

void sis_15884(void)
{
    silences++;
}

static void check(const char *what, int32_t want, int32_t got)
{
    if (want != got) {
        printf("FAIL %s: want %ld got %ld\n", what, (long)want, (long)got);
        fails++;
    }
}

/* Clear the four records and the published triple, then plant one pair.
 * `who` is the record the call is made on and `foe` the one it meets. */
static void stage(uint8_t level, struct sis_player_rec *who,
                  struct sis_player_rec *foe, int16_t fx, int16_t fy,
                  int16_t fg, uint8_t foe_mode)
{
    memset(sis_slots, 0, sizeof(sis_slots));
    memset(sis_marbrec, 0, sizeof(sis_marbrec));
    cues = 0;
    last_cue = -1;
    stuns = 0;
    despawns = 0;
    rspawns = 0;
    silences = 0;

    sis_level = level;
    sis_pub_x = 0x20;
    sis_pub_y = 0x20;
    sis_norm = 0x10;
    sis_save_x = 0x00200000u;
    sis_save_y = 0x00200000u;
    sis_save_gnd = 0x00100000u;

    who->status = 1u;
    who->vel_x.all = 0x00030000u;
    who->vel_y.all = 0x00020000u;
    who->pos_x.all = 0x00990000u;
    who->pos_y.all = 0x00990000u;
    who->ground.all = 0x00990000u;

    foe->status = 1u;
    foe->mode = foe_mode;
    foe->vel_x.all = 0x00010000u;
    foe->vel_y.all = 0x00040000u;
    foe->pos_x.all = (uint32_t)((int32_t)fx << 16);
    foe->pos_y.all = (uint32_t)((int32_t)fy << 16);
    foe->ground.all = (uint32_t)((int32_t)fg << 16);
}

static struct sis_player_rec *marb(int i)
{
    return (struct sis_player_rec *)(void *)&sis_marbrec[i];
}

/* A: THE TWO CUES, which no board gate can tell apart. Both players is
 * $37 and anything else is $32, and the second test is why a port that
 * asked only whether the pair was mixed would pass: two MARBLE records
 * are not mixed and still earn $32. */
static void group_a(void)
{
    stage(0, &sis_slots[0], &sis_slots[1], 0x1F, 0x1F, 0x10, 0);
    check("A1 answer", 1, sis_marble_bump(&sis_slots[0]));
    check("A1 cues", 1, cues);
    check("A1 cue id", 0x37, last_cue);
    check("A1 stuns", 0, stuns);

    stage(1, &sis_slots[0], marb(0), 0x1F, 0x1F, 0x10, 0);
    check("A2 answer", 1, sis_marble_bump(&sis_slots[0]));
    check("A2 cue id", 0x32, last_cue);
    check("A2 stuns", 1, stuns);

    stage(1, marb(0), marb(1), 0x1F, 0x1F, 0x10, 0);
    check("A3 answer", 1, sis_marble_bump(marb(0)));
    check("A3 cue id", 0x32, last_cue);
    check("A3 stuns", 2, stuns);
}

/* B: THE WHOLE PUSH TABLE, driven by the velocity the pair trades. The
 * swap happens first, so the push this record takes is read with the
 * velocity it RECEIVED: parking the foe's velocity at each integer in
 * turn walks the table's eight entries.
 *
 * THE LAST ENTRY IS WHY THIS IS A HOST CASE. Index 7 is the final byte,
 * and nothing on the board asks for it: the speed cap holds a velocity
 * to 5. Reading one past it here is a fault under ASan rather than the
 * ascending word $24ADE happens to hold. */
static void group_b(void)
{
    int i;

    for (i = 0; i < SIS_BUMP_PUSH_COUNT; i++) {
        char what[32];
        int32_t want = (int32_t)sis_bump_push[i] << SIS_BUMP_PUSH_SHIFT;

        stage(0, &sis_slots[0], &sis_slots[1], 0x1F, 0x20, 0x10, 0);
        sis_slots[1].vel_x.all = (uint32_t)((int32_t)i << 16);
        sis_slots[1].vel_y.all = 0;
        (void)sis_marble_bump(&sis_slots[0]);
        /* The foe is at a LOWER x, so this record is pushed the
         * negative way and the subtraction adds. */
        (void)snprintf(what, sizeof(what), "B%d push", i);
        check(what, (int32_t)((uint32_t)((int32_t)i << 16) + (uint32_t)want),
              (int32_t)sis_slots[0].vel_x.all);
    }

    /* AND THE SAME INDEX NEGATED, which the table has to read through an
     * absolute value: -5 and 5 earn the same push. */
    stage(0, &sis_slots[0], &sis_slots[1], 0x1F, 0x20, 0x10, 0);
    /* A velocity of -5, written as the long rather than as a shift:
     * shifting a negative value left is undefined and cppcheck says so,
     * and the board holds the bytes either way. */
    sis_slots[1].vel_x.all = 0xFFFB0000u;
    sis_slots[1].vel_y.all = 0;
    (void)sis_marble_bump(&sis_slots[0]);
    check("B neg push",
          (int32_t)(0xFFFB0000u
                    + (uint32_t)((int32_t)sis_bump_push[5]
                                 << SIS_BUMP_PUSH_SHIFT)),
          (int32_t)sis_slots[0].vel_x.all);
}

/* C: THE MIXED SHIFT, which is four times the alike one. A player and a
 * marble record take fourteen places and two players take twelve, and
 * BOTH records of a mixed pair take the larger. */
static void group_c(void)
{
    int32_t alike;
    int32_t mixed;

    stage(0, &sis_slots[0], &sis_slots[1], 0x1F, 0x20, 0x10, 0);
    sis_slots[1].vel_x.all = 0x00040000u;
    sis_slots[1].vel_y.all = 0;
    (void)sis_marble_bump(&sis_slots[0]);
    alike = (int32_t)sis_slots[0].vel_x.all - 0x00040000;

    stage(1, &sis_slots[0], marb(0), 0x1F, 0x20, 0x10, 0);
    sis_marbrec[0].vel_x.all = 0x00040000u;
    sis_marbrec[0].vel_y.all = 0;
    (void)sis_marble_bump(&sis_slots[0]);
    mixed = (int32_t)sis_slots[0].vel_x.all - 0x00040000;

    check("C1 alike push", (int32_t)sis_bump_push[4] << SIS_BUMP_PUSH_SHIFT,
          alike);
    check("C2 mixed push",
          (int32_t)sis_bump_push[4] << SIS_BUMP_PUSH_SHIFT_MIXED, mixed);
    check("C3 four times", alike * 4, mixed);
}

/* D: THE SQUASH, whose two conditions are both on THIS record and whose
 * effects are all on the other one. A player squashing a marble record
 * despawns it and respawns; a player squashing a PLAYER silences
 * instead and still respawns. */
static void group_d(void)
{
    stage(1, &sis_slots[0], marb(0), 0x1F, 0x1F, 0x10, 0);
    sis_slots[0].support_state = 1u;
    (void)sis_marble_bump(&sis_slots[0]);
    check("D1 despawns", 1, despawns);
    check("D1 silences", 0, silences);
    check("D1 rspawns", 1, rspawns);
    check("D1 foe status", 2, (int32_t)sis_marbrec[0].status);

    stage(0, &sis_slots[0], &sis_slots[1], 0x1F, 0x1F, 0x10, 0);
    sis_slots[0].support_state = 1u;
    (void)sis_marble_bump(&sis_slots[0]);
    check("D2 despawns", 0, despawns);
    check("D2 silences", 1, silences);
    check("D2 rspawns", 1, rspawns);
    check("D2 foe status", 1, (int32_t)sis_slots[1].status);

    /* NO SUPPORT, NO SQUASH, and the collision still happens. */
    stage(1, &sis_slots[0], marb(0), 0x1F, 0x1F, 0x10, 0);
    check("D3 answer", 1, sis_marble_bump(&sis_slots[0]));
    check("D3 despawns", 0, despawns);
    check("D3 rspawns", 0, rspawns);

    /* A FOE ABOVE US, which the ground test bars however supported this
     * record is. */
    stage(1, &sis_slots[0], marb(0), 0x1F, 0x1F, 0x11, 0);
    sis_slots[0].support_state = 1u;
    check("D4 answer", 1, sis_marble_bump(&sis_slots[0]));
    check("D4 despawns", 0, despawns);
    check("D4 rspawns", 0, rspawns);
}

/* E: THE STUN, which is marble-record-only and reads +$6C as a WORD. A
 * record already stunned keeps the count it had, and a slot's byte at
 * the same offset is never touched. */
static void group_e(void)
{
    stage(1, &sis_slots[0], marb(0), 0x1F, 0x1F, 0x10, 0);
    sis_marbrec[0].unk_6c = -1;
    (void)sis_marble_bump(&sis_slots[0]);
    check("E1 stun word", 0x96, sis_marbrec[0].unk_6c);
    check("E1 drag", 0x14, (int32_t)sis_marbrec[0].drag);

    /* ALREADY COUNTING, so the plant must not restart it. */
    stage(1, &sis_slots[0], marb(0), 0x1F, 0x1F, 0x10, 0);
    sis_marbrec[0].unk_6c = 0x11;
    (void)sis_marble_bump(&sis_slots[0]);
    check("E2 stun kept", 0x11, sis_marbrec[0].unk_6c);
    check("E2 drag still added", 0x14, (int32_t)sis_marbrec[0].drag);

    /* THE SAME GUARD ON THE ARGUMENT'S OWN ARM, which E1 and E2 cannot
     * reach: they call on a player, so only the foe's arm runs. Two
     * marble records put both arms in play at once, and this one is
     * already counting while the other is not. */
    stage(1, marb(0), marb(1), 0x1F, 0x1F, 0x10, 0);
    sis_marbrec[0].unk_6c = 0x22;
    sis_marbrec[1].unk_6c = -1;
    (void)sis_marble_bump(marb(0));
    check("E3 argument kept", 0x22, sis_marbrec[0].unk_6c);
    check("E3 foe planted", 0x96, sis_marbrec[1].unk_6c);
    check("E3 both stunned", 2, stuns);

    /* AND A PLAYER'S BYTE AT THE SAME OFFSET IS LEFT ALONE. */
    stage(0, &sis_slots[0], &sis_slots[1], 0x1F, 0x1F, 0x10, 0);
    sis_slots[0].timer.tenths = 0x5A;
    sis_slots[1].timer.tenths = 0x5B;
    (void)sis_marble_bump(&sis_slots[0]);
    check("E4 who untouched", 0x5A, (int32_t)sis_slots[0].timer.tenths);
    check("E4 foe untouched", 0x5B, (int32_t)sis_slots[1].timer.tenths);
    check("E4 no stun", 0, stuns);
}

/* F: THE POSITION ROLLBACK, which only happens on a hit. The staged
 * record sits at $99 on all three axes and the saved triple is the
 * published one, so a hit replaces one with the other and a miss does
 * not. */
static void group_f(void)
{
    stage(0, &sis_slots[0], &sis_slots[1], 0x1F, 0x1F, 0x10, 0);
    (void)sis_marble_bump(&sis_slots[0]);
    check("F1 pos_x rolled", 0x00200000, (int32_t)sis_slots[0].pos_x.all);
    check("F1 pos_y rolled", 0x00200000, (int32_t)sis_slots[0].pos_y.all);
    check("F1 ground rolled", 0x00100000, (int32_t)sis_slots[0].ground.all);
    /* THE FOE IS NOT MOVED, only this record. */
    check("F1 foe pos_x kept", 0x001F0000, (int32_t)sis_slots[1].pos_x.all);

    stage(0, &sis_slots[0], &sis_slots[1], 0x40, 0x40, 0x10, 0);
    check("F2 answer", 0, sis_marble_bump(&sis_slots[0]));
    check("F2 pos_x kept", 0x00990000, (int32_t)sis_slots[0].pos_x.all);
}

/* G: THE WALK ITSELF. More than one foe can be in range, and the answer
 * says only that at least one was: the loop does not stop on a hit, so
 * both get their velocity traded. */
static void group_g(void)
{
    stage(1, marb(0), &sis_slots[0], 0x1F, 0x1F, 0x10, 0);
    sis_slots[1].status = 1u;
    sis_slots[1].pos_x.all = 0x001F0000u;
    sis_slots[1].pos_y.all = 0x001F0000u;
    sis_slots[1].ground.all = 0x00100000u;
    sis_slots[1].vel_x.all = 0x00070000u;
    check("G1 answer", 1, sis_marble_bump(marb(0)));
    /* Both slots were in range, so both traded: the second one's
     * velocity came from the marble record, which by then held the
     * FIRST slot's. */
    check("G1 cues", 2, cues);
    check("G1 slot0 moved", 1,
          sis_slots[0].vel_x.all != 0u ? 1 : 0);
    check("G1 slot1 moved", 1,
          sis_slots[1].vel_x.all != 0x00070000u ? 1 : 0);
}

int main(void)
{
    group_a();
    group_b();
    group_c();
    group_d();
    group_e();
    group_f();
    group_g();
    if (fails != 0) {
        printf("test_bump: %d failure(s)\n", fails);
        return 1;
    }
    printf("test_bump: ok\n");
    return 0;
}
