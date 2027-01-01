/* Sisyphus switch input: the sample, the debounce and the edge latch.
 * Copyright (C) 2026.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * $F60001 is one 8-bit port on the low half of a 16-bit bus, so every
 * read of it is a byte read at an odd address. $2893C folds one sample
 * of it through three bytes of work RAM and leaves an edge mask behind
 * for whoever asks next.
 */
#ifndef SISYPHUS_INPUT_H
#define SISYPHUS_INPUT_H

#include <stdint.h>

#include "romabi.h"

/* $4003A8, the three bytes the fold runs through.
 *
 * ONE BYTE EVERY TWO ADDRESSES, which is the whole reason this is a
 * record and not three variables: $2893C reaches the previous sample
 * with `move.b (A1)` at $4003A8 and the state with `move.b (A0)` at
 * $4003AA, two pointers four bytes apart, and ORs the edge mask into
 * $4003AC with a long-form absolute. The odd halves are not read by
 * any of the three, so they are named here as what they are rather
 * than folded into a wider field that would claim them.
 */
struct sis_dbnc {
    uint8_t prev;        /* +$0  the previous sample */
    uint8_t odd_1;       /* +$1  not part of the fold */
    uint8_t state;       /* +$2  the debounced state */
    uint8_t odd_3;       /* +$3  not part of the fold */
    uint8_t edges;       /* +$4  the edge mask, OR-accumulated */
    uint8_t odd_5;       /* +$5  not part of the fold */
};

/* NO SIS_BE_STRUCT, and the absence is the point rather than an
 * omission: every field is one byte, so there is no byte order for an
 * attribute to fix. A wider field here would need one. */
SIS_LAYOUT_ASSERT(sizeof(struct sis_dbnc) == 6);
SIS_LAYOUT_ASSERT(offsetof(struct sis_dbnc, prev) == 0x00);
SIS_LAYOUT_ASSERT(offsetof(struct sis_dbnc, state) == 0x02);
SIS_LAYOUT_ASSERT(offsetof(struct sis_dbnc, edges) == 0x04);

/* $2893C: sample the switch port once and fold it in.
 *
 * NO ARGUMENTS AND NO ANSWER: the port is board-fixed and all three
 * cells are absolutes in the instruction stream, so nothing here was
 * ever a caller's to choose.
 */
void sis_switch_sample(void);

/* $28972. Samples the switches, answers a start press in state 1,
 * and serves the service switch: a reset into self test with both
 * starts released, or a watchdog-petting freeze with one held. */
void sis_service_poll(void);

#ifndef __m68k__
/* THE HOST SIDE OF THE PORT, and not a stub, for the reason sysctl.h
 * gives for its four: the board differential cannot see HOW MANY TIMES
 * a port was read, and for this routine that is the fact most worth
 * holding. $2894A loads $F60001 into D1 ONCE and every later use is a
 * register read; a port that read the hardware again per use would
 * agree with this one on a still machine and disagree the moment a
 * switch moves between two reads, which is exactly when it matters.
 *
 * sis_switch_in is the sample a vector stages; sis_switch_reads counts
 * what the routine took. */
extern uint8_t sis_switch_in;
extern unsigned sis_switch_reads;

/* THE HOST SIDE OF THE $1CC START CALL. sis_start_answer is what the
 * BIOS is made to answer, so a vector can take the acceptance arm and
 * the refusal arm; sis_start_asks counts the calls and sis_start_arg
 * holds the last argument, which is how a vector tells the one-player
 * arm from the two-player one. */
extern int32_t sis_start_answer;
extern unsigned sis_start_asks;
extern uint8_t sis_start_arg;
#endif

#endif /* SISYPHUS_INPUT_H */
