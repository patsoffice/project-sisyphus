/* The bonus countdown: $28C38 ticks one timer.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * THREE STAGES IN SIX BYTES, and the two prescalers are a byte apart
 * from nothing: +$2 and +$4 with a byte between them, the same "one
 * byte every two addresses" shape sis_dbnc has.
 *
 * TWO INSTANCES, AND THAT IS WHY THIS IS A TYPE RATHER THAN THREE
 * FIELDS. $28A96 calls $28C38 with the global timer at $40039E and,
 * once per slot, with the player record's own at +$6A. The six bytes
 * at $40039E are an unmapped hole exactly this size, ending where
 * sis_ram_3a4 begins, and $28A96 writes $4003A2 - this record's +$4 -
 * with $FF when the clock expires, which is this type's own stop
 * value. The layout is read off two independent uses, not one.
 *
 * +$3 BELONGS TO THE RECORD AROUND IT. $28C38 never touches it, so it
 * is reserved here; in the player record the byte at this offset is the
 * stop byte's one-deep history, which $137F2 loads from +$4 and which
 * $1365C is the only other writer of. Reserved to the TIMER is not the
 * same as unused, and the owner reaching it through this field is how
 * src/region.c writes it: a name here would claim it means something to
 * the clock, which it does not.
 */
#ifndef SISYPHUS_COUNTDOWN_H
#define SISYPHUS_COUNTDOWN_H

#include <stdint.h>

#include "romabi.h"

/* THE SECONDS ARE SIGNED AND THE PRESCALERS ARE TOO. Every test in
 * $28C38 is a signed one: $28C4E and $28C5E are `tst.b` with `bge`,
 * and $28C6A compares the word against -1. A byte of $FF in +$4 is
 * how the clock is STOPPED rather than a count of 255, which $28C3E
 * tests for before it decrements anything. */
struct sis_timer {
    int16_t secs SIS_BE;     /* +$0  counts down once a second */
    int8_t tenths;           /* +$2  reloads 9, so ten of these a second */
    /* +$3. WHERE THE STOP BYTE GOES WHILE A ROUND IS OVER, and
     * $16A20 is what makes it that rather than spare space: it saves
     * every slot's sixths here and writes $FF over the original, then
     * the one survivor's countdown copies it back. A player who does
     * not reach that countdown keeps a stopped clock, which is the
     * point. src/region.c's copy at $137F2 is the other writer. */
    uint8_t res_3;
    int8_t sixths;           /* +$4  reloads 5; $FF stops the clock */
    uint8_t res_5;           /* +$5  never touched */
} SIS_BE_STRUCT;

SIS_LAYOUT_ASSERT(sizeof(struct sis_timer) == 6);
SIS_LAYOUT_ASSERT(offsetof(struct sis_timer, secs) == 0x0);
SIS_LAYOUT_ASSERT(offsetof(struct sis_timer, tenths) == 0x2);
SIS_LAYOUT_ASSERT(offsetof(struct sis_timer, sixths) == 0x4);

/* $28C38. TICK ONE TIMER and say what happened, in the two bits the
 * ROM returns: 2 when the seconds word moved, 1 when it has reached
 * -1, so 3 on the tick that expires it and 0 on the five calls in six
 * that only step a prescaler. */
int32_t sis_timer_tick(struct sis_timer *t);

/* $28A96. No arguments: the slots, the count and the global clock are
 * all cells. One call site, $2881E in $28788's per-frame service. */
void sis_countdown_service(void);

#endif /* SISYPHUS_COUNTDOWN_H */
